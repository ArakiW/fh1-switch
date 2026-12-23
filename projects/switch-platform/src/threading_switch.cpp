// SPDX-License-Identifier: BSD-3-Clause
// threading_switch.cpp -- Signal-free Horizon OS implementation of rex::thread.
//
// Key Switch/Horizon OS adaptations:
//   - Zero POSIX RT signals (no SIGRTMIN, pthread_sigqueue, pthread_cancel).
//   - Event-driven multi-object & alertable waits via SwitchWaiter (mutex + CV).
//   - Cooperative suspend/resume via mutex + CV (matching XThread::SelfSuspend).
//   - Stack size bounded for Switch's 3.2 GiB RAM (256 KiB min, 1 MiB cap unless
//     explicitly smaller, preventing 4 MiB * N guest-thread RAM exhaustion).
//   - Horizon 3-core affinity mapping (cores 0..2, mask 0x7) & priority clamp
//     (HOS app range 0x1C..0x3B, lower = higher priority).

#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <rex/assert.h>
#include <rex/chrono/chrono_steady_cast.h>
#include <rex/logging.h>
#include <rex/perf/counter.h>
#include <rex/platform.h>
#include <rex/thread.h>
#include <rex/thread/timer_queue.h>

static_assert(REX_PLATFORM_SWITCH, "This file is Switch-only");

namespace rex::thread {

namespace {

constexpr size_t kSwitchMinStackBytes = 512ULL * 1024ULL;
constexpr size_t kSwitchMaxStackBytes = 2048ULL * 1024ULL;

// Map ShiftGlue ThreadPriority (higher = more urgent, ~1..32) to Horizon OS
// thread priority (lower = more urgent, valid app range 0x1C..0x3B, default 0x2C).
// Note: Thread::CreationParameters::initial_priority defaults to 0 and
// XThread::Create() passes Win32-scale 0/1; treat <= 0 as kNormal (16 -> 0x2C)
// and clamp guest/app threads to [0x1E..0x36] so NO active game thread is ever
// stranded at Horizon's lowest background priority 0x3B (59).
s32 ToHorizonPriority(int32_t rex_prio) {
  if (rex_prio <= 0) {
    return 0x2C;
  }
  const int32_t delta = std::clamp(rex_prio - 16, -10, 14);
  const int32_t hos = 0x2C - delta;
  return static_cast<s32>(std::clamp(hos, 0x1E, 0x36));
}

int32_t FromHorizonPriority(s32 hos_prio) {
  return std::clamp(16 + (0x2C - static_cast<int32_t>(hos_prio)), 1, 32);
}

s32 PickLowestCore(u64 sw_mask) {
  const u32 m = static_cast<u32>(sw_mask & 0x7u);
  if (m == 0u) return 0;
  return static_cast<s32>(__builtin_ctz(m));
}

s32 NextSpreadCore(std::atomic<uint32_t>& counter) {
  static constexpr s32 kOrder[3] = {1, 2, 0};
  return kOrder[counter.fetch_add(1u, std::memory_order_relaxed) % 3u];
}

// Collapse a 64-bit guest affinity mask onto Switch's 3 application cores (0..2).
u64 ToSwitchCoreMask(uint64_t mask) {
  if (mask == 0) return 0x7ULL;
  u64 out = 0;
  for (unsigned bit = 0; bit < 64; ++bit) {
    if (mask & (1ULL << bit)) {
      out |= (1ULL << (bit % 3U));
    }
  }
  return out ? out : 0x7ULL;
}

class SwitchWaiter {
 public:
  uint64_t generation() const { return generation_.load(std::memory_order_acquire); }

  void Notify() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      generation_.fetch_add(1, std::memory_order_release);
    }
    cond_.notify_one();
  }

  void WaitForChange(uint64_t seen, std::chrono::steady_clock::time_point deadline) {
    std::unique_lock<std::mutex> lock(mutex_);
    auto changed = [&] { return generation_.load(std::memory_order_relaxed) != seen; };
    if (deadline == std::chrono::steady_clock::time_point::max()) {
      cond_.wait(lock, changed);
    } else {
      cond_.wait_until(lock, deadline, changed);
    }
  }

 private:
  std::mutex mutex_;
  std::condition_variable cond_;
  std::atomic<uint64_t> generation_{0};
};

}  // namespace

void EnableAffinityConfiguration() {}

uint64_t GuestCpuAffinityMask(uint8_t guest_cpu) {
  // Fold 6 Xbox 360 hardware threads cleanly across Switch's 3 app cores (0..2).
  return uint64_t(1) << (guest_cpu % 3U);
}

uint32_t current_thread_system_id() {
  ::Thread* self = threadGetSelf();
  if (self && self->handle != INVALID_HANDLE) {
    return static_cast<uint32_t>(self->handle);
  }
  return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pthread_self()));
}

void MaybeYield() {
  svcSleepThread(YieldType_WithCoreMigration);
  __sync_synchronize();
}

void SyncMemory() {
  __sync_synchronize();
}

void Sleep(std::chrono::microseconds duration) {
  if (duration.count() <= 0) {
    svcSleepThread(YieldType_WithCoreMigration);
    return;
  }
  const s64 ns = static_cast<s64>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count());
  svcSleepThread(ns);
}

void SleepUntil(std::chrono::steady_clock::time_point deadline,
                std::chrono::microseconds spin) {
  using Clock = std::chrono::steady_clock;
  const auto wake_early = deadline - spin;
  auto now = Clock::now();
  if (now < wake_early) {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(wake_early - now).count();
    if (ns > 0) {
      svcSleepThread(static_cast<s64>(ns));
    }
  }
  while (Clock::now() < deadline) {
    SpinPause();
  }
}

void WaitUntil(std::chrono::steady_clock::time_point deadline) {
  using Clock = std::chrono::steady_clock;
  auto now = Clock::now();
  if (now < deadline) {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(deadline - now).count();
    if (ns > 0) {
      svcSleepThread(static_cast<s64>(ns));
    }
  }
}

thread_local bool g_alertable_state = false;
bool DispatchCurrentThreadUserCallback();
SwitchWaiter& CurrentThreadWaiter();

SleepResult AlertableSleep(std::chrono::microseconds duration) {
  g_alertable_state = true;
  const auto deadline = std::chrono::steady_clock::now() + duration;
  while (true) {
    const uint64_t seen = CurrentThreadWaiter().generation();
    if (DispatchCurrentThreadUserCallback()) {
      g_alertable_state = false;
      return SleepResult::kAlerted;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      g_alertable_state = false;
      return SleepResult::kSuccess;
    }
    CurrentThreadWaiter().WaitForChange(seen, deadline);
  }
}

TlsHandle AllocateTlsHandle() {
  pthread_key_t key = static_cast<pthread_key_t>(-1);
  int res = pthread_key_create(&key, nullptr);
  assert_zero(res);
  return static_cast<TlsHandle>(key);
}

bool FreeTlsHandle(TlsHandle handle) {
  return pthread_key_delete(static_cast<pthread_key_t>(handle)) == 0;
}

uintptr_t GetTlsValue(TlsHandle handle) {
  return reinterpret_cast<uintptr_t>(pthread_getspecific(static_cast<pthread_key_t>(handle)));
}

bool SetTlsValue(TlsHandle handle, uintptr_t value) {
  return pthread_setspecific(static_cast<pthread_key_t>(handle),
                             reinterpret_cast<void*>(value)) == 0;
}

// ============================================================================
// Waitable Condition Base & Event-Driven WaitMultiple
// ============================================================================

class SwitchConditionBase {
 public:
  virtual ~SwitchConditionBase() = default;
  virtual bool Signal() = 0;

  WaitResult Wait(std::chrono::milliseconds timeout) {
    bool ok = false;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      auto pred = [this] { return this->signaled(); };
      if (pred()) {
        ok = true;
      } else if (timeout == std::chrono::milliseconds::zero()) {
        ok = false;
      } else {
        ++cond_waiters_;
        if (timeout == std::chrono::milliseconds::max()) {
          cond_.wait(lock, pred);
          ok = true;
        } else {
          ok = cond_.wait_for(lock, timeout, pred);
        }
        --cond_waiters_;
      }
      if (ok) {
        post_execution();
      }
    }
    if (ok) {
      post_wait_unlocked();
      return WaitResult::kSuccess;
    }
    return WaitResult::kTimeout;
  }

  static std::pair<WaitResult, size_t> WaitEventDriven(
      SwitchConditionBase* const* handles, size_t count, bool wait_all, bool alertable,
      std::chrono::milliseconds timeout) {
    const auto deadline = (timeout == std::chrono::milliseconds::max())
                              ? std::chrono::steady_clock::time_point::max()
                              : std::chrono::steady_clock::now() + timeout;
    if (alertable && DispatchCurrentThreadUserCallback()) {
      return {WaitResult::kUserCallback, 0};
    }
    SwitchWaiter& waiter = CurrentThreadWaiter();
    for (size_t i = 0; i < count; ++i) {
      handles[i]->AddWaiter(&waiter);
    }
    std::pair<WaitResult, size_t> result{WaitResult::kTimeout, 0};
    while (true) {
      const uint64_t seen = waiter.generation();
      if (alertable && DispatchCurrentThreadUserCallback()) {
        result = {WaitResult::kUserCallback, 0};
        break;
      }
      size_t idx = 0;
      if (TryAcquire(handles, count, wait_all, &idx)) {
        result = {WaitResult::kSuccess, idx};
        break;
      }
      if (std::chrono::steady_clock::now() >= deadline) {
        result = {WaitResult::kTimeout, 0};
        break;
      }
      waiter.WaitForChange(seen, deadline);
    }
    for (size_t i = 0; i < count; ++i) {
      handles[i]->RemoveWaiter(&waiter);
    }
    if (result.first == WaitResult::kSuccess) {
      if (wait_all) {
        for (size_t i = 0; i < count; ++i) handles[i]->post_wait_unlocked();
      } else if (result.second < count) {
        handles[result.second]->post_wait_unlocked();
      }
    }
    return result;
  }

  virtual void* native_handle() const {
    return const_cast<std::condition_variable&>(cond_).native_handle();
  }

 protected:
  virtual bool signaled() const = 0;
  virtual void post_execution() = 0;
  virtual void post_wait_unlocked() {}

  void NotifyAllLocked() {
    PERF_counter_inc(kKernelObjectNotifies);
    if (!cond_waiters_ && waiters_.empty()) {
      PERF_counter_inc(kKernelObjectNotifiesNoWaiter);
      return;
    }
    if (cond_waiters_) {
      cond_.notify_all();
    }
    for (auto* w : waiters_) {
      w->Notify();
    }
  }

  std::condition_variable cond_;
  std::mutex mutex_;
  uint32_t cond_waiters_ = 0;

 private:
  void AddWaiter(SwitchWaiter* w) {
    std::lock_guard<std::mutex> lock(mutex_);
    waiters_.push_back(w);
  }

  void RemoveWaiter(SwitchWaiter* w) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find(waiters_.begin(), waiters_.end(), w);
    if (it != waiters_.end()) {
      waiters_.erase(it);
    }
  }

  static bool TryAcquire(SwitchConditionBase* const* handles, size_t count, bool wait_all,
                         size_t* out_index) {
    if (!wait_all) {
      for (size_t i = 0; i < count; ++i) {
        std::lock_guard<std::mutex> lock(handles[i]->mutex_);
        if (handles[i]->signaled()) {
          handles[i]->post_execution();
          *out_index = i;
          return true;
        }
      }
      return false;
    }
    constexpr size_t kStackOrderMax = 16;
    SwitchConditionBase* stack_order[kStackOrderMax];
    std::vector<SwitchConditionBase*> heap_order;
    SwitchConditionBase** order = stack_order;
    if (count > kStackOrderMax) {
      heap_order.resize(count);
      order = heap_order.data();
    }
    for (size_t i = 0; i < count; ++i) order[i] = handles[i];
    std::sort(order, order + count);
    const size_t uniq = static_cast<size_t>(std::unique(order, order + count) - order);
    if (uniq <= kStackOrderMax) {
      for (size_t i = 0; i < uniq; ++i) order[i]->mutex_.lock();
      bool all_sig = true;
      for (size_t i = 0; i < uniq; ++i) {
        if (!order[i]->signaled()) {
          all_sig = false;
          break;
        }
      }
      if (all_sig) {
        for (size_t i = 0; i < uniq; ++i) order[i]->post_execution();
      }
      for (size_t i = uniq; i > 0; --i) order[i - 1]->mutex_.unlock();
      if (!all_sig) return false;
      *out_index = 0;
      return true;
    }
    std::vector<std::unique_lock<std::mutex>> locks;
    locks.reserve(uniq);
    for (size_t i = 0; i < uniq; ++i) {
      locks.emplace_back(order[i]->mutex_);
    }
    for (size_t i = 0; i < uniq; ++i) {
      if (!order[i]->signaled()) return false;
    }
    for (size_t i = 0; i < uniq; ++i) {
      order[i]->post_execution();
    }
    *out_index = 0;
    return true;
  }

  std::vector<SwitchWaiter*> waiters_;
};

template <typename T>
class SwitchCondition {};

template <>
class SwitchCondition<Event> : public SwitchConditionBase {
 public:
  SwitchCondition(bool manual_reset, bool initial_state)
      : signal_(initial_state), manual_reset_(manual_reset) {}

  bool Signal() override {
    std::lock_guard<std::mutex> lock(mutex_);
    signal_ = true;
    NotifyAllLocked();
    return true;
  }

  void Reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    signal_ = false;
  }

 private:
  bool signaled() const override { return signal_; }
  void post_execution() override {
    if (!manual_reset_) signal_ = false;
  }
  bool signal_;
  const bool manual_reset_;
};

template <>
class SwitchCondition<Semaphore> : public SwitchConditionBase {
 public:
  SwitchCondition(uint32_t initial_count, uint32_t maximum_count)
      : count_(initial_count), maximum_count_(maximum_count) {}

  bool Signal() override { return Release(1, nullptr); }

  bool Release(uint32_t release_count, int* out_previous_count) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (release_count > maximum_count_ - count_) {
      return false;
    }
    if (out_previous_count) {
      *out_previous_count = static_cast<int>(count_);
    }
    count_ += release_count;
    NotifyAllLocked();
    return true;
  }

 private:
  bool signaled() const override { return count_ > 0; }
  void post_execution() override {
    --count_;
    cond_.notify_all();
  }
  uint32_t count_;
  const uint32_t maximum_count_;
};

template <>
class SwitchCondition<Mutant> : public SwitchConditionBase {
 public:
  explicit SwitchCondition(bool initial_owner) : count_(0) {
    if (initial_owner) {
      count_ = 1;
      owner_ = std::this_thread::get_id();
    }
  }

  bool Signal() override { return Release(); }

  bool Release() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (owner_ == std::this_thread::get_id() && count_ > 0) {
      --count_;
      if (count_ == 0) {
        NotifyAllLocked();
      }
      return true;
    }
    return false;
  }

  void* native_handle() const override {
    return const_cast<std::mutex&>(mutex_).native_handle();
  }

 private:
  bool signaled() const override {
    return count_ == 0 || owner_ == std::this_thread::get_id();
  }
  void post_execution() override {
    ++count_;
    owner_ = std::this_thread::get_id();
  }
  uint32_t count_;
  std::thread::id owner_;
};

template <>
class SwitchCondition<Timer> : public SwitchConditionBase {
 public:
  explicit SwitchCondition(bool manual_reset)
      : callback_(nullptr), signal_(false), manual_reset_(manual_reset) {}

  ~SwitchCondition() override { Cancel(); }

  bool Signal() override {
    std::lock_guard<std::mutex> lock(mutex_);
    signal_ = true;
    NotifyAllLocked();
    return true;
  }

  void SetOnce(std::chrono::steady_clock::time_point due_time,
               std::function<void()> opt_callback) {
    Cancel();
    std::lock_guard<std::mutex> lock(mutex_);
    callback_ = std::move(opt_callback);
    signal_ = false;
    wait_item_ = QueueTimerOnce(&CompletionRoutine, this, due_time);
  }

  void SetRepeating(std::chrono::steady_clock::time_point due_time,
                    std::chrono::milliseconds period,
                    std::function<void()> opt_callback) {
    Cancel();
    std::lock_guard<std::mutex> lock(mutex_);
    callback_ = std::move(opt_callback);
    signal_ = false;
    wait_item_ = QueueTimerRecurring(&CompletionRoutine, this, due_time, period);
  }

  void Cancel() {
    if (auto item = wait_item_.lock()) {
      item->Disarm();
    }
  }

  void* native_handle() const override { return nullptr; }

 private:
  static void CompletionRoutine(void* userdata) {
    auto* timer = static_cast<SwitchCondition<Timer>*>(userdata);
    if (!timer) return;
    timer->Signal();
    std::function<void()> cb;
    {
      std::lock_guard<std::mutex> lock(timer->mutex_);
      cb = timer->callback_;
    }
    if (cb) cb();
  }

  bool signaled() const override { return signal_; }
  void post_execution() override {
    if (!manual_reset_) signal_ = false;
  }

  std::weak_ptr<TimerQueueWaitItem> wait_item_;
  std::function<void()> callback_;
  bool signal_;
  const bool manual_reset_;
};

struct SwitchThreadStartData {
  std::function<void()> start_routine;
  bool create_suspended = false;
  int32_t initial_priority = 0;
  Thread* thread_obj = nullptr;
};

template <>
class SwitchCondition<Thread> : public SwitchConditionBase {
  enum class State {
    kUninitialized,
    kRunning,
    kSuspended,
    kFinished,
  };

 public:
  SwitchCondition() = default;

  explicit SwitchCondition(pthread_t thread)
      : thread_(thread),
        hos_handle_(threadGetSelf() ? threadGetSelf()->handle : CUR_THREAD_HANDLE),
        state_(State::kRunning) {}

  ~SwitchCondition() override {
    if (owned_thread_ && thread_ && !reaped_.exchange(true, std::memory_order_acq_rel)) {
      if (!pthread_equal(thread_, pthread_self())) {
        // Wake thread if it was created suspended and dropped without Resume(),
        // or abort it before it enters the suspended wait if not yet started.
        {
          std::lock_guard<std::mutex> lock(state_mutex_);
          aborted_ = true;
          if (state_ == State::kSuspended) {
            state_ = State::kFinished;
            suspend_count_ = 0;
            state_signal_.notify_all();
          }
        }
        pthread_join(thread_, nullptr);
      } else {
        pthread_detach(thread_);
      }
    }
  }

  bool Initialize(Thread::CreationParameters params, SwitchThreadStartData* start_data) {
    start_data->create_suspended = params.create_suspended;
    start_data->initial_priority = params.initial_priority;

    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
      return false;
    }
    const size_t clamped_stack =
        std::clamp(params.stack_size, kSwitchMinStackBytes, kSwitchMaxStackBytes);
    pthread_attr_setstacksize(&attr, clamped_stack);

    int prc = -1;
    for (int attempt = 0; attempt < 4; ++attempt) {
      prc = pthread_create(&thread_, &attr, ThreadStartRoutine, start_data);
      if (prc == 0) break;
      svcSleepThread(1'000'000LL);  // 1 ms backoff for transient thread-slot bursts
    }
    if (prc != 0) {
      pthread_attr_destroy(&attr);
      return false;
    }
    owned_thread_ = true;
    pthread_attr_destroy(&attr);
    return true;
  }

  bool Signal() override { return true; }

  uint32_t system_id() const {
    if (hos_handle_ != INVALID_HANDLE) {
      return static_cast<uint32_t>(hos_handle_);
    }
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(thread_));
  }

  uint64_t affinity_mask() const {
    return affinity_mask_.load(std::memory_order_acquire);
  }

  s32 ideal_core() const {
    return ideal_core_.load(std::memory_order_acquire);
  }

  s32 horizon_priority() const {
    const Handle h = hos_handle_.load(std::memory_order_acquire);
    if (h != INVALID_HANDLE &&
        (h != CUR_THREAD_HANDLE || pthread_equal(thread_, pthread_self()))) {
      s32 hos_prio = 0x2C;
      if (R_SUCCEEDED(svcGetThreadPriority(&hos_prio, h))) {
        return hos_prio;
      }
    }
    const s32 pinned = pinned_hos_priority_.load(std::memory_order_acquire);
    if (pinned != 0) return pinned;
    return ToHorizonPriority(cached_priority_.load(std::memory_order_acquire));
  }

  void ApplyPinnedHorizonPriority(s32 hos_prio) {
    const s32 clamped = std::clamp(hos_prio, static_cast<s32>(0x1C), static_cast<s32>(0x3B));
    pinned_hos_priority_.store(clamped, std::memory_order_release);
    cached_priority_.store(FromHorizonPriority(clamped), std::memory_order_release);
    const Handle h = hos_handle_.load(std::memory_order_acquire);
    if (h != INVALID_HANDLE &&
        (h != CUR_THREAD_HANDLE || pthread_equal(thread_, pthread_self()))) {
      svcSetThreadPriority(h, clamped);
    }
  }

  void ApplyPreferredCore(s32 preferred_core, u64 sw_mask) {
    const u32 mask32 = static_cast<u32>((sw_mask & 0x7u) ? (sw_mask & 0x7u) : 0x7u);
    s32 core = preferred_core;
    if (core < 0 || core > 2 || ((mask32 & (1u << core)) == 0u)) {
      core = PickLowestCore(mask32);
    }
    affinity_mask_.store(static_cast<uint64_t>(mask32), std::memory_order_release);
    ideal_core_.store(core, std::memory_order_release);
    const Handle h = hos_handle_.load(std::memory_order_acquire);
    if (h != INVALID_HANDLE &&
        (h != CUR_THREAD_HANDLE || pthread_equal(thread_, pthread_self()))) {
      svcSetThreadCoreMask(h, core, mask32);
    }
  }

  void set_affinity_mask(uint64_t mask) {
    WaitStarted();
    const u64 sw_mask = ToSwitchCoreMask(mask);
    ApplyPreferredCore(ideal_core_.load(std::memory_order_acquire), sw_mask);
  }

  void OnNameSet(std::string_view name) {
    if (name.empty()) return;
    WaitStarted();
    const u64 cur_mask = affinity_mask_.load(std::memory_order_acquire);
    // XThread::set_name appends " (<handle>)" so always prefix-match.
    if (name.rfind("GPU Commands", 0) == 0) {
      // PM4 decoder on Core 2 (mask 0x7 allows stealing any idle core).
      ApplyPreferredCore(2, 0x7u);
    } else if (name.rfind("GPU Recorder", 0) == 0) {
      // Deko3d recorder on Core 0 (light CPU ~2.5-3.3 ms/frame).
      ApplyPreferredCore(0, 0x7u);
    } else if (name.rfind("Guest 8255AE10", 0) == 0) {
      // FH1 Main game thread: Core 1, high app priority (0x26).
      ApplyPreferredCore(1, 0x7u);
      ApplyPinnedHorizonPriority(0x26);
    } else if (name.rfind("Guest 82FB4AF8", 0) == 0) {
      // FH1 FMOD mixer (sleeps ~90% on 5.33 ms audout): Core 0, priority 0x28.
      ApplyPreferredCore(0, 0x7u);
      ApplyPinnedHorizonPriority(0x28);
    } else if (name.rfind("Guest 825A6320", 0) == 0) {
      // FH1 Guest render thread: Core 0 (pipelined against GPU Commands on Core 2
      // and Main on Core 1 so all 3 heavy threads get dedicated cores when rec_thread=0).
      ApplyPreferredCore(0, 0x7u);
      ApplyPinnedHorizonPriority(0x2A);
    } else if (name.rfind("Guest 82D78248", 0) == 0 ||
               name.rfind("Guest 82DFB400", 0) == 0 ||
               name.rfind("Guest 82D784F8", 0) == 0) {
      // FH1 Physics / Cull worker threads: normal priority 0x2C across Cores 0..2.
      static std::atomic<uint32_t> s_work_rr{0};
      ApplyPreferredCore(NextSpreadCore(s_work_rr), cur_mask ? cur_mask : 0x7u);
      ApplyPinnedHorizonPriority(0x2C);
    } else if (name.rfind("Guest 82E4B478", 0) == 0 ||
               name.rfind("Guest 82E4B3A0", 0) == 0) {
      // FH1 Asset streamer: lower priority 0x32 (yields to gameplay/render,
      // well above Horizon's background floor so streaming never starves).
      static std::atomic<uint32_t> s_io_rr{0};
      ApplyPreferredCore(NextSpreadCore(s_io_rr), cur_mask ? cur_mask : 0x7u);
      ApplyPinnedHorizonPriority(0x32);
    } else if (name.rfind("Guest ", 0) == 0 || name.rfind("XThread", 0) == 0) {
      // Spread other guest PPC threads across Cores 0..2.
      static std::atomic<uint32_t> s_guest_rr{0};
      ApplyPreferredCore(NextSpreadCore(s_guest_rr), cur_mask ? cur_mask : 0x7u);
    }
  }

  int32_t priority() const {
    const Handle h = hos_handle_.load(std::memory_order_acquire);
    if (h != INVALID_HANDLE &&
        (h != CUR_THREAD_HANDLE || pthread_equal(thread_, pthread_self()))) {
      s32 hos_prio = 0x2C;
      if (R_SUCCEEDED(svcGetThreadPriority(&hos_prio, h))) {
        return FromHorizonPriority(hos_prio);
      }
    }
    return cached_priority_.load(std::memory_order_acquire);
  }

  void set_priority(int32_t new_priority) {
    WaitStarted();
    // Preserve role-pinned FH1 guest priorities against generic Win32 0/1 resets.
    const s32 pinned = pinned_hos_priority_.load(std::memory_order_acquire);
    if (pinned != 0) {
      const Handle h = hos_handle_.load(std::memory_order_acquire);
      if (h != INVALID_HANDLE &&
          (h != CUR_THREAD_HANDLE || pthread_equal(thread_, pthread_self()))) {
        svcSetThreadPriority(h, pinned);
      }
      return;
    }
    const int32_t norm_prio = (new_priority <= 0) ? ThreadPriority::kNormal : new_priority;
    cached_priority_.store(norm_prio, std::memory_order_release);
    const Handle h = hos_handle_.load(std::memory_order_acquire);
    if (h != INVALID_HANDLE &&
        (h != CUR_THREAD_HANDLE || pthread_equal(thread_, pthread_self()))) {
      svcSetThreadPriority(h, ToHorizonPriority(norm_prio));
    }
  }

  void QueueUserCallback(std::function<void()> callback) {
    WaitStarted();
    {
      std::lock_guard<std::mutex> lock(callback_mutex_);
      user_callbacks_.push_back(std::move(callback));
      has_pending_user_callbacks_.store(true, std::memory_order_release);
    }
    if (pthread_equal(thread_, pthread_self())) {
      if (g_alertable_state) {
        DispatchQueuedUserCallbacks();
      }
      return;
    }
    std::lock_guard<std::mutex> state_lock(state_mutex_);
    if (state_ == State::kFinished) return;
    waiter_.Notify();
  }

  SwitchWaiter& waiter() { return waiter_; }

  bool DispatchQueuedUserCallbacks() {
    if (!has_pending_user_callbacks_.load(std::memory_order_acquire)) {
      return false;
    }
    std::function<void()> cb;
    {
      std::lock_guard<std::mutex> lock(callback_mutex_);
      if (user_callbacks_.empty()) {
        has_pending_user_callbacks_.store(false, std::memory_order_release);
        return false;
      }
      cb = std::move(user_callbacks_.front());
      user_callbacks_.pop_front();
      has_pending_user_callbacks_.store(!user_callbacks_.empty(), std::memory_order_release);
    }
    if (cb) cb();
    return true;
  }

  bool Resume(uint32_t* out_previous_suspend_count = nullptr) {
    if (out_previous_suspend_count) *out_previous_suspend_count = 0;
    WaitStarted();
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (suspend_count_ == 0) return false;
    if (out_previous_suspend_count) *out_previous_suspend_count = suspend_count_;
    --suspend_count_;
    if (suspend_count_ == 0 && state_ == State::kSuspended) {
      state_ = State::kRunning;
    }
    state_signal_.notify_all();
    return true;
  }

  bool Suspend(uint32_t* out_previous_suspend_count = nullptr) {
    if (out_previous_suspend_count) *out_previous_suspend_count = 0;
    WaitStarted();
    const bool is_self = pthread_equal(pthread_self(), thread_) != 0;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      if (out_previous_suspend_count) *out_previous_suspend_count = suspend_count_;
      state_ = State::kSuspended;
      ++suspend_count_;
    }
    if (is_self) {
      std::unique_lock<std::mutex> lock(state_mutex_);
      state_signal_.wait(lock, [this] { return suspend_count_ == 0 || state_ == State::kFinished; });
    }
    return true;
  }

  void Terminate(int exit_code) {
    const bool is_self = pthread_equal(pthread_self(), thread_) != 0;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      if (state_ == State::kFinished) return;
      state_ = State::kFinished;
      suspend_count_ = 0;
      state_signal_.notify_all();
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      exit_code_ = exit_code;
      signaled_ = true;
      NotifyAllLocked();
    }
    waiter_.Notify();
    if (is_self) {
      pthread_exit(reinterpret_cast<void*>(static_cast<intptr_t>(exit_code)));
    }
  }

  void WaitStarted() const {
    std::unique_lock<std::mutex> lock(state_mutex_);
    state_signal_.wait(lock, [this] { return state_ != State::kUninitialized; });
  }

  void* native_handle() const override { return reinterpret_cast<void*>(thread_); }

 private:
  static void* ThreadStartRoutine(void* parameter);
  bool signaled() const override { return signaled_; }
  void post_execution() override {}
  void post_wait_unlocked() override {
    if (owned_thread_ && thread_ && !pthread_equal(thread_, pthread_self()) &&
        !reaped_.exchange(true, std::memory_order_acq_rel)) {
      pthread_join(thread_, nullptr);
    }
  }

  pthread_t thread_ = 0;
  bool owned_thread_ = false;
  std::atomic<Handle> hos_handle_{INVALID_HANDLE};
  std::atomic<uint64_t> affinity_mask_{0x7ULL};
  std::atomic<s32> ideal_core_{0};
  std::atomic<int32_t> cached_priority_{ThreadPriority::kNormal};
  std::atomic<s32> pinned_hos_priority_{0};
  std::atomic<bool> reaped_{false};
  bool signaled_ = false;
  bool aborted_ = false;
  int exit_code_ = 0;
  State state_ = State::kUninitialized;
  uint32_t suspend_count_ = 0;
  mutable std::mutex state_mutex_;
  mutable std::mutex callback_mutex_;
  mutable std::condition_variable state_signal_;
  std::deque<std::function<void()>> user_callbacks_;
  std::atomic<bool> has_pending_user_callbacks_{false};
  SwitchWaiter waiter_;
};

class SwitchWaitHandle {
 public:
  virtual ~SwitchWaitHandle() = default;
  virtual SwitchConditionBase& condition() = 0;
};

template <typename T>
class SwitchConditionHandle : public T, public SwitchWaitHandle {
 public:
  SwitchConditionHandle() = default;
  explicit SwitchConditionHandle(bool arg) : handle_(arg) {}
  explicit SwitchConditionHandle(pthread_t thread) : handle_(thread) {}
  SwitchConditionHandle(bool a, bool b) : handle_(a, b) {}
  SwitchConditionHandle(uint32_t a, uint32_t b) : handle_(a, b) {}
  ~SwitchConditionHandle() override = default;

  SwitchCondition<T>& condition() override { return handle_; }
  void* switch_condition_ptr() override { return static_cast<SwitchConditionBase*>(&handle_); }
  void* native_handle() const override { return handle_.native_handle(); }

 protected:
  SwitchCondition<T> handle_;
  friend class SwitchCondition<T>;
};

class SwitchEvent final : public SwitchConditionHandle<Event> {
 public:
  SwitchEvent(bool manual_reset, bool initial_state)
      : SwitchConditionHandle(manual_reset, initial_state) {}
  void Set() override { handle_.Signal(); }
  void Reset() override { handle_.Reset(); }
  void Pulse() override {
    handle_.Signal();
    MaybeYield();
    Sleep(std::chrono::microseconds(10));
    handle_.Reset();
  }
};

class SwitchSemaphore final : public SwitchConditionHandle<Semaphore> {
 public:
  SwitchSemaphore(int initial_count, int maximum_count)
      : SwitchConditionHandle(static_cast<uint32_t>(initial_count),
                              static_cast<uint32_t>(maximum_count)) {}
  bool Release(int release_count, int* out_previous_count) override {
    if (release_count < 1) return false;
    return handle_.Release(static_cast<uint32_t>(release_count), out_previous_count);
  }
};

class SwitchMutant final : public SwitchConditionHandle<Mutant> {
 public:
  explicit SwitchMutant(bool initial_owner) : SwitchConditionHandle(initial_owner) {}
  bool Release() override { return handle_.Release(); }
};

class SwitchTimer final : public SwitchConditionHandle<Timer> {
  using WClock_ = Timer::WClock_;
  using GClock_ = Timer::GClock_;

 public:
  explicit SwitchTimer(bool manual_reset) : SwitchConditionHandle(manual_reset) {}
  bool SetOnceAfter(rex::chrono::hundrednanoseconds rel_time,
                    std::function<void()> opt_callback = nullptr) override {
    return SetOnceAt(GClock_::now() + rel_time, std::move(opt_callback));
  }
  bool SetOnceAt(WClock_::time_point due_time,
                 std::function<void()> opt_callback = nullptr) override {
    return SetOnceAt(std::chrono::clock_cast<GClock_>(due_time), std::move(opt_callback));
  }
  bool SetOnceAt(GClock_::time_point due_time,
                 std::function<void()> opt_callback = nullptr) override {
    handle_.SetOnce(due_time, std::move(opt_callback));
    return true;
  }
  bool SetRepeatingAfter(rex::chrono::hundrednanoseconds rel_time,
                         std::chrono::milliseconds period,
                         std::function<void()> opt_callback = nullptr) override {
    return SetRepeatingAt(GClock_::now() + rel_time, period, std::move(opt_callback));
  }
  bool SetRepeatingAt(WClock_::time_point due_time, std::chrono::milliseconds period,
                      std::function<void()> opt_callback = nullptr) override {
    return SetRepeatingAt(std::chrono::clock_cast<GClock_>(due_time), period,
                          std::move(opt_callback));
  }
  bool SetRepeatingAt(GClock_::time_point due_time, std::chrono::milliseconds period,
                      std::function<void()> opt_callback = nullptr) override {
    handle_.SetRepeating(due_time, period, std::move(opt_callback));
    return true;
  }
  bool Cancel() override {
    handle_.Cancel();
    return true;
  }
};

class SwitchThread final : public SwitchConditionHandle<Thread> {
 public:
  SwitchThread() = default;
  explicit SwitchThread(pthread_t thread) : SwitchConditionHandle(thread) {}

  bool Initialize(CreationParameters params, std::function<void()> start_routine) {
    auto* data = new SwitchThreadStartData{
        std::move(start_routine), params.create_suspended, params.initial_priority, this};
    if (!handle_.Initialize(params, data)) {
      delete data;
      return false;
    }
    return true;
  }

  uint32_t system_id() const override { return handle_.system_id(); }
  void set_name(std::string name) override {
    name_ = std::move(name);
    handle_.OnNameSet(name_);
  }
  int32_t priority() override { return handle_.priority(); }
  void set_priority(int32_t new_priority) override { handle_.set_priority(new_priority); }
  uint64_t affinity_mask() override { return handle_.affinity_mask(); }
  void set_affinity_mask(uint64_t mask) override { handle_.set_affinity_mask(mask); }
  s32 ideal_core() const { return handle_.ideal_core(); }
  s32 horizon_priority() const { return handle_.horizon_priority(); }
  void QueueUserCallback(std::function<void()> callback) override {
    handle_.QueueUserCallback(std::move(callback));
  }
  bool Resume(uint32_t* out_previous_suspend_count) override {
    return handle_.Resume(out_previous_suspend_count);
  }
  bool Suspend(uint32_t* out_previous_suspend_count) override {
    return handle_.Suspend(out_previous_suspend_count);
  }
  void Terminate(int exit_code) override { handle_.Terminate(exit_code); }
};

thread_local SwitchThread* g_current_thread = nullptr;
thread_local SwitchCondition<Thread>* g_current_thread_cond = nullptr;

bool DispatchCurrentThreadUserCallback() {
  if (!g_current_thread_cond) {
    Thread::GetCurrentThread();
  }
  return g_current_thread_cond && g_current_thread_cond->DispatchQueuedUserCallbacks();
}

SwitchWaiter& CurrentThreadWaiter() {
  if (!g_current_thread_cond) {
    Thread::GetCurrentThread();
  }
  if (g_current_thread_cond) {
    return g_current_thread_cond->waiter();
  }
  static thread_local SwitchWaiter fallback_waiter;
  return fallback_waiter;
}

void* SwitchCondition<Thread>::ThreadStartRoutine(void* parameter) {
  auto* start_data = static_cast<SwitchThreadStartData*>(parameter);
  auto* thread = static_cast<SwitchThread*>(start_data->thread_obj);
  auto start_routine = std::move(start_data->start_routine);
  const bool create_suspended = start_data->create_suspended;
  const int32_t init_prio = start_data->initial_priority;
  delete start_data;

  g_current_thread = thread;
  g_current_thread_cond = &thread->condition();

  ::Thread* self = threadGetSelf();
  const Handle h = (self && self->handle != INVALID_HANDLE) ? self->handle : CUR_THREAD_HANDLE;
  thread->condition().hos_handle_.store(h, std::memory_order_release);
  // libnx's __syscall_thread_create spawns every pthread at priority 0x3B (lowest
  // possible) with ideal_core = -2 (Core 0). Always normalize priority to kNormal
  // (0x2C) or the requested priority and spread ideal_core across Cores 0..2
  // with full mask 0x7 so guest threads are never starved or piled onto Core 0.
  const int32_t eff_prio = (init_prio > 0) ? init_prio : ThreadPriority::kNormal;
  thread->condition().cached_priority_.store(eff_prio, std::memory_order_release);
  if (h != INVALID_HANDLE) {
    svcSetThreadPriority(h, ToHorizonPriority(eff_prio));
    static std::atomic<uint32_t> s_default_rr{0};
    const s32 init_core = NextSpreadCore(s_default_rr);
    thread->condition().ideal_core_.store(init_core, std::memory_order_release);
    thread->condition().affinity_mask_.store(0x7ULL, std::memory_order_release);
    svcSetThreadCoreMask(h, init_core, 0x7u);
  }

  bool should_run = true;
  {
    std::unique_lock<std::mutex> lock(thread->condition().state_mutex_);
    if (create_suspended) {
      if (thread->condition().aborted_) {
        thread->condition().state_ = State::kFinished;
        thread->condition().suspend_count_ = 0;
      } else {
        thread->condition().state_ = State::kSuspended;
        thread->condition().suspend_count_ = 1;
      }
    } else {
      thread->condition().state_ = State::kRunning;
    }
    thread->condition().state_signal_.notify_all();

    if (thread->condition().state_ == State::kSuspended) {
      thread->condition().state_signal_.wait(lock, [thread] {
        return thread->condition().suspend_count_ == 0 ||
               thread->condition().state_ == State::kFinished;
      });
    }
    should_run = (thread->condition().state_ != State::kFinished);
  }

  if (should_run) {
    start_routine();
  }

  {
    std::lock_guard<std::mutex> lock(thread->condition().state_mutex_);
    thread->condition().state_ = State::kFinished;
    thread->condition().state_signal_.notify_all();
  }
  {
    std::lock_guard<std::mutex> lock(thread->condition().mutex_);
    thread->condition().exit_code_ = 0;
    thread->condition().signaled_ = true;
    thread->condition().NotifyAllLocked();
  }

  g_current_thread = nullptr;
  g_current_thread_cond = nullptr;
  return nullptr;
}

// ============================================================================
// Public Factory & Wait Entrypoints (Zero-RTTI, Zero-Heap-Alloc Fast Paths)
// ============================================================================

inline SwitchConditionBase* ExtractCondition(WaitHandle* wait_handle) {
  if (!wait_handle) return nullptr;
  return static_cast<SwitchConditionBase*>(wait_handle->switch_condition_ptr());
}

WaitResult Wait(WaitHandle* wait_handle, bool is_alertable,
                std::chrono::milliseconds timeout) {
  auto* cond = ExtractCondition(wait_handle);
  if (!cond) return WaitResult::kFailed;
  if (!is_alertable) {
    return cond->Wait(timeout);
  }
  g_alertable_state = true;
  SwitchConditionBase* one[1] = {cond};
  auto res = SwitchConditionBase::WaitEventDriven(one, 1, false, true, timeout).first;
  g_alertable_state = false;
  return res;
}

WaitResult SignalAndWait(WaitHandle* wait_handle_to_signal,
                         WaitHandle* wait_handle_to_wait_on, bool is_alertable,
                         std::chrono::milliseconds timeout) {
  auto* sig = ExtractCondition(wait_handle_to_signal);
  auto* wait_on = ExtractCondition(wait_handle_to_wait_on);
  if (!sig || !wait_on) return WaitResult::kFailed;
  if (!sig->Signal()) return WaitResult::kFailed;
  if (!is_alertable) {
    return wait_on->Wait(timeout);
  }
  g_alertable_state = true;
  SwitchConditionBase* one[1] = {wait_on};
  auto res = SwitchConditionBase::WaitEventDriven(one, 1, false, true, timeout).first;
  g_alertable_state = false;
  return res;
}

std::pair<WaitResult, size_t> WaitMultiple(WaitHandle* wait_handles[],
                                           size_t wait_handle_count, bool wait_all,
                                           bool is_alertable,
                                           std::chrono::milliseconds timeout) {
  if (wait_handle_count == 0) {
    return {WaitResult::kFailed, 0};
  }
  if (!is_alertable && wait_handle_count == 1) {
    auto* cond = ExtractCondition(wait_handles[0]);
    if (!cond) return {WaitResult::kFailed, 0};
    return {cond->Wait(timeout), 0};
  }
  constexpr size_t kStackMax = 64;
  SwitchConditionBase* stack_conds[kStackMax];
  std::vector<SwitchConditionBase*> heap_conds;
  SwitchConditionBase** conds = stack_conds;
  if (wait_handle_count > kStackMax) {
    heap_conds.resize(wait_handle_count);
    conds = heap_conds.data();
  }
  for (size_t i = 0; i < wait_handle_count; ++i) {
    auto* cond = ExtractCondition(wait_handles[i]);
    if (!cond) return {WaitResult::kFailed, 0};
    conds[i] = cond;
  }
  if (is_alertable) g_alertable_state = true;
  auto res = SwitchConditionBase::WaitEventDriven(conds, wait_handle_count, wait_all,
                                                  is_alertable, timeout);
  if (is_alertable) g_alertable_state = false;
  return res;
}

std::unique_ptr<Event> Event::CreateManualResetEvent(bool initial_state) {
  return std::make_unique<SwitchEvent>(true, initial_state);
}

std::unique_ptr<Event> Event::CreateAutoResetEvent(bool initial_state) {
  return std::make_unique<SwitchEvent>(false, initial_state);
}

std::unique_ptr<Semaphore> Semaphore::Create(int initial_count, int maximum_count) {
  if (initial_count < 0 || initial_count > maximum_count || maximum_count <= 0) {
    return nullptr;
  }
  return std::make_unique<SwitchSemaphore>(initial_count, maximum_count);
}

std::unique_ptr<Mutant> Mutant::Create(bool initial_owner) {
  return std::make_unique<SwitchMutant>(initial_owner);
}

std::unique_ptr<Timer> Timer::CreateManualResetTimer() {
  return std::make_unique<SwitchTimer>(true);
}

std::unique_ptr<Timer> Timer::CreateSynchronizationTimer() {
  return std::make_unique<SwitchTimer>(false);
}

std::unique_ptr<Thread> Thread::Create(CreationParameters params,
                                       std::function<void()> start_routine) {
  auto thread = std::make_unique<SwitchThread>();
  if (!thread->Initialize(params, std::move(start_routine))) {
    return nullptr;
  }
  return thread;
}

Thread* Thread::GetCurrentThread() {
  if (g_current_thread) return g_current_thread;
  g_current_thread = new SwitchThread(pthread_self());
  g_current_thread_cond = &g_current_thread->condition();
  return g_current_thread;
}

void Thread::Exit(int exit_code) {
  if (g_current_thread) {
    g_current_thread->Terminate(exit_code);
  }
  pthread_exit(reinterpret_cast<void*>(static_cast<intptr_t>(exit_code)));
}

void set_current_thread_name(const std::string_view name) {
  if (g_current_thread) {
    g_current_thread->set_name(std::string(name));
  }
}

}  // namespace rex::thread

namespace fh1::switch_platform {

int32_t GetSwitchThreadIdealCore(const rex::thread::Thread* thread) {
  if (!thread) return -1;
  const auto* sw = static_cast<const rex::thread::SwitchThread*>(thread);
  return static_cast<int32_t>(sw->ideal_core());
}

int32_t GetSwitchThreadHorizonPriority(const rex::thread::Thread* thread) {
  if (!thread) return -1;
  const auto* sw = static_cast<const rex::thread::SwitchThread*>(thread);
  return static_cast<int32_t>(sw->horizon_priority());
}

}  // namespace fh1::switch_platform

// ============================================================================
// POSIX pthread_detach / std::thread::detach() support for devkitA64 + libnx
// ============================================================================
// libnx 4.12 implements __syscall_thread_{create,join,exit,self}, but leaves
// __syscall_thread_detach undefined (weak NULL in libsysbase.a), causing
// pthread_detach() to unconditionally return ENOSYS (88) and std::thread::detach()
// to throw std::system_error("Function not implemented") -> std::terminate()!
// Providing the strong __syscall_thread_detach symbol hooks directly into
// libsysbase's pthread_detach() and cleanly reaps detached libnx Threads via
// pthread_join() once their Horizon thread handle signals exit.
namespace {

std::mutex& DetachedMutex() {
  static std::mutex m;
  return m;
}

std::condition_variable& DetachedCv() {
  static std::condition_variable cv;
  return cv;
}

std::vector<pthread_t>& DetachedList() {
  static std::vector<pthread_t> list;
  return list;
}

void DetachedThreadReaperMain(void* /*arg*/) {
  while (true) {
    std::vector<pthread_t> snap_threads;
    std::vector<Handle> snap_handles;
    {
      std::unique_lock<std::mutex> lock(DetachedMutex());
      DetachedCv().wait(lock, [] { return !DetachedList().empty(); });
      const size_t limit = std::min<size_t>(DetachedList().size(), 64u);
      snap_threads.reserve(limit);
      snap_handles.reserve(limit);
      for (size_t i = 0; i < limit; ++i) {
        pthread_t pt = DetachedList()[i];
        auto* nt = reinterpret_cast<::Thread*>(pt);
        if (nt && nt->handle != INVALID_HANDLE) {
          snap_threads.push_back(pt);
          snap_handles.push_back(nt->handle);
        }
      }
    }

    if (snap_handles.empty()) {
      svcSleepThread(50'000'000ULL);
      continue;
    }

    // Sleep with 0% CPU until any detached thread exits (or 250 ms periodic
    // refresh so newly detached threads are added to the wait set promptly).
    s32 idx = -1;
    Result rc = svcWaitSynchronization(
        &idx, snap_handles.data(), static_cast<s32>(snap_handles.size()),
        250'000'000ULL);
    if (R_SUCCEEDED(rc) && idx >= 0 &&
        static_cast<size_t>(idx) < snap_threads.size()) {
      const pthread_t exited = snap_threads[static_cast<size_t>(idx)];
      bool owned = false;
      {
        std::lock_guard<std::mutex> lock(DetachedMutex());
        auto& list = DetachedList();
        auto it = std::find(list.begin(), list.end(), exited);
        if (it != list.end()) {
          list.erase(it);
          owned = true;
        }
      }
      if (owned) {
        pthread_join(exited, nullptr);
      }
    }
  }
}

void EnsureDetachedReaperStarted() {
  static std::once_flag started;
  std::call_once(started, [] {
    static ::Thread s_reaper{};
    if (R_SUCCEEDED(threadCreate(&s_reaper, &DetachedThreadReaperMain, nullptr,
                                 nullptr, 32 * 1024, 0x3B, -2))) {
      (void)threadStart(&s_reaper);
    }
  });
}

}  // namespace

extern "C" int __syscall_thread_detach(pthread_t thread) {
  if (thread == nullptr ||
      thread == reinterpret_cast<pthread_t>(static_cast<uintptr_t>(-1))) {
    return EINVAL;
  }

  const bool is_self = (pthread_equal(thread, pthread_self()) != 0);
  auto* nt = reinterpret_cast<::Thread*>(thread);

  // Fast path: if a non-self thread already exited before detach(), reap it
  // immediately without touching the background list.
  if (!is_self && nt && nt->handle != INVALID_HANDLE) {
    s32 idx = -1;
    if (R_SUCCEEDED(svcWaitSynchronization(&idx, &nt->handle, 1, 0))) {
      bool duplicate = false;
      {
        std::lock_guard<std::mutex> lock(DetachedMutex());
        const auto& list = DetachedList();
        duplicate = (std::find(list.begin(), list.end(), thread) != list.end());
      }
      if (duplicate) return EINVAL;
      pthread_join(thread, nullptr);
      return 0;
    }
  }

  {
    std::lock_guard<std::mutex> lock(DetachedMutex());
    auto& list = DetachedList();
    if (std::find(list.begin(), list.end(), thread) != list.end()) {
      return EINVAL;
    }
    list.push_back(thread);
  }
  EnsureDetachedReaperStarted();
  DetachedCv().notify_one();
  return 0;
}
