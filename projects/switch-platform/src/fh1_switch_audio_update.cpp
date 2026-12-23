// SPDX-License-Identifier: BSD-3-Clause
// fh1_switch_audio_update.cpp -- Switch-owned override of pinyon-shift's
// guest_native/audio_update.cpp (NR-1).
//
// Pass 31 (Nintendo Switch 3-core Cortex-A57):
//   Upstream Interval() kept audio logic at >= 30 Hz, which self-disabled
//   throttling (Interval() == 1) whenever frame rate dipped below ~57 FPS —
//   ironically piling 3x extra audio CPU load onto the exact frames trying to
//   recover to 60 FPS! Lowering the floor to >= 15 Hz lets
//   audio_update_interval=3 remain active across 40..60 FPS while carrying the
//   exact skipped delta-time (e.carried) into timed updates so car engine pitch,
//   smoothing, and audio timers stay 100% accurate.

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/system/xmemory.h>

#include "fh1_guest_address.h"
#include "guest_native/guest_native.h"

REXCVAR_DEFINE_UINT32(pinyon_shift_audio_update_interval, 2, "Pinyon Shift",
                      "Run the game's per-frame audio updates (car audio models, the audio "
                      "engine update and two others) on up to one frame in N, carrying the "
                      "skipped frames' time, and only as far as they stay at 15 Hz or more "
                      "(Switch NR-1; 1 = every frame)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_UINT32(pinyon_shift_audio_update_mask, 0xF, "Pinyon Shift",
                      "Which audio updates pinyon_shift_audio_update_interval slows: bit 0 car "
                      "audio models, 1 audio engine update, 2 the +52 update, 3 the +64 update")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace pinyon_shift::guest_native {
namespace {

constexpr bool kV4 = pinyon_shift::fh1::kTitleUpdateV4;

uint8_t* Host(uint8_t* base, uint32_t address) {
  return base + address + rex::memory::detail::PhysicalHostOffset(address);
}
uint32_t Load32(uint8_t* base, uint32_t address) {
  uint32_t value;
  std::memcpy(&value, Host(base, address), sizeof(value));
  return std::byteswap(value);
}
float LoadF32(uint8_t* base, uint32_t address) {
  return std::bit_cast<float>(Load32(base, address));
}
void StoreF32(uint8_t* base, uint32_t address, float value) {
  const uint32_t bits = std::byteswap(std::bit_cast<uint32_t>(value));
  std::memcpy(Host(base, address), &bits, sizeof(bits));
}

struct Command {
  uint32_t slot_offset;  // vtable offset the thunk calls
  uint32_t target;       // the update that slot holds
  bool timed;            // payload +4 holds the frame time
  bool flagged;          // payload +8 holds a flag byte
};
constexpr std::array<Command, 4> kCommands = {{
    {88, kV4 ? 0x82C86D38u : 0x82BC8410u, true, false},
    {44, kV4 ? 0x825253D0u : 0x824B7EE0u, true, true},
    {52, kV4 ? 0x82512C38u : 0x824A5F10u, false, false},
    {64, kV4 ? 0x8250F3F0u : 0x824A2918u, false, false},
}};

// Only CAudioThread executes the lists.
struct Entry {
  uint32_t object = 0;
  uint32_t command = 0;
  uint32_t skipped = 0;
  float carried = 0.0f;
  uint8_t flag = 0;
};
constexpr size_t kMaxEntries = 64;
struct State {
  std::array<Entry, kMaxEntries> entries{};
  size_t count = 0;
  uint32_t carrying = 0;  // entries with time carried
  float frame_time = 0.0f;  // the last frame time a timed update was given
};
State state;

// Switch Pass 31: keep updates at >= 15 Hz so audio_update_interval=3 remains
// active at 40..60 FPS (instead of collapsing to 1 below 57 FPS).
uint32_t Interval() {
  const uint32_t limit = REXCVAR_GET(pinyon_shift_audio_update_interval);
  if (limit <= 1 || state.frame_time <= 0.0f) return 1;
  const uint32_t fit = uint32_t((1.0f / 15.0f) / state.frame_time + 0.1f);
  return fit < 1 ? 1 : (fit < limit ? fit : limit);
}

Entry* Find(uint32_t command, uint32_t object, bool insert) {
  for (size_t i = 0; i < state.count; ++i) {
    Entry& e = state.entries[i];
    if (e.object == object && e.command == command) return &e;
  }
  if (!insert || state.count == kMaxEntries) return nullptr;
  Entry& e = state.entries[state.count++];
  e = Entry{};
  e.object = object;
  e.command = command;
  e.skipped = ~0u;  // the first call runs
  return &e;
}

void Run(Entry& e, const Command& c, PPCContext& ctx, uint8_t* base) {
  if (c.timed && e.carried != 0.0f) {
    const uint32_t time = ctx.r4.u32 + 4;
    StoreF32(base, time, LoadF32(base, time) + e.carried);
    --state.carrying;
  }
  e.carried = 0.0f;
  e.skipped = 0;
  if (c.flagged) e.flag = *Host(base, ctx.r4.u32 + 8);
}

template <size_t kIndex>
bool Gate(PPCContext& ctx, uint8_t* base) {
  const Command& c = kCommands[kIndex];
  const uint32_t object = ctx.r3.u32;
  if (object == 0) return false;
  const uint32_t table = Load32(base, object);
  if (table == 0 || Load32(base, table + c.slot_offset) != c.target) return false;
  if (c.timed) {
    const float dt = LoadF32(base, ctx.r4.u32 + 4);
    if (dt > 0.0f && dt < 1.0f) state.frame_time = dt;
  }
  const uint32_t interval = Interval();
  const bool on = interval > 1 && (REXCVAR_GET(pinyon_shift_audio_update_mask) >> kIndex) & 1;
  if (!on && state.carrying == 0) return false;
  Entry* e = Find(kIndex, object, on);
  if (e == nullptr) return false;
  const bool flag_changed = c.flagged && *Host(base, ctx.r4.u32 + 8) != e->flag;
  if (on && !flag_changed && e->skipped + 1 < interval) {
    ++e->skipped;
    if (c.timed) {
      if (e->carried == 0.0f) ++state.carrying;
      e->carried += LoadF32(base, ctx.r4.u32 + 4);
    }
    return true;  // this frame's call waits for the next run
  }
  Run(*e, c, ctx, base);
  return false;  // the original runs, with the carried time
}

bool Enabled() { return true; }  // Gate decides per call (the interval is hot)

size_t TimedWritten(const PPCContext& ctx, uint8_t* /*base*/, GuestRange* ranges) {
  ranges[0] = {ctx.r4.u32 + 4, 4};
  return 1;
}

#define PINYON_AUDIO_REPLACEMENT(var, index, label, base_address, v4_address, size, base_hash, \
                                 v4_hash, written_fn)                                       \
  Replacement var = {                                                                       \
      .name = label,                                                                        \
      .guest_address = kV4 ? v4_address : base_address,                                     \
      .guest_code_size = size,                                                              \
      .guest_code_fnv1a = kV4 ? v4_hash : base_hash,                                        \
      .returns = kReturnNone,                                                               \
      .enabled = Enabled,                                                                   \
      .native = Gate<index>,                                                                \
      .written = written_fn,                                                                \
  };

PINYON_AUDIO_REPLACEMENT(car_models_replacement, 0, "audio.update_rate.car_models", 0x82BB9CD8u,
                         0x82C78718u, 96, 0x3189C31701CC9FE7ull, 0x4FA413469884AAA1ull,
                         TimedWritten)
PINYON_AUDIO_REPLACEMENT(engine_replacement, 1, "audio.update_rate.engine", 0x8249BE98u,
                         0x82508890u, 24, 0x11094E4E9A208668ull, 0x11094E4E9A208668ull,
                         TimedWritten)
PINYON_AUDIO_REPLACEMENT(slot52_replacement, 2, "audio.update_rate.slot52", 0x8249BFC8u,
                         0x825089C0u, 96, 0x8E830442D5AFFDE6ull, 0xE8106FD9601DB107ull, nullptr)
PINYON_AUDIO_REPLACEMENT(slot64_replacement, 3, "audio.update_rate.slot64", 0x8249C130u,
                         0x82508B40u, 96, 0x678698BDB91DBCBCull, 0xA5A2D8350BBD4F32ull, nullptr)

#undef PINYON_AUDIO_REPLACEMENT

}  // namespace
}  // namespace pinyon_shift::guest_native

PINYON_GUEST_NATIVE(82BB9CD8, 82C78718, ::pinyon_shift::guest_native::car_models_replacement)
PINYON_GUEST_NATIVE(8249BE98, 82508890, ::pinyon_shift::guest_native::engine_replacement)
PINYON_GUEST_NATIVE(8249BFC8, 825089C0, ::pinyon_shift::guest_native::slot52_replacement)
PINYON_GUEST_NATIVE(8249C130, 82508B40, ::pinyon_shift::guest_native::slot64_replacement)
