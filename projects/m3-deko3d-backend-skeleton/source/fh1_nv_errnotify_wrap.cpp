// fh1_nv_errnotify_wrap.cpp -- makes deko3d's queue fault poll survivable on Eden.
//
// Why this exists
// ---------------
// The render queue is created only when the backend is not headless, and the
// backend is hard-coded headless precisely because creating the queue hangs:
//
//   DEKO3D step7 dkQueueCreate SKIPPED (headless: no submitters, and the queue's
//                    fault poll trips Eden's stubbed GetErrorNotification)
//
// A headless backend has no submit queue, so no frame can ever be presented. That
// makes "no picture after 420 s" a property of the build rather than a symptom of
// the guest, which is why it is useless as a progress signal. This file is the
// step that unblocks actually seeing a frame.
//
// The defect, from the disassembly of the single call site
// (libdeko3d.a:gpu_error.o, _ZN2dk6detail5Queue10checkErrorEv):
//
//   8:  add  x1, sp, #0x20        ; x1 = &notif  -- UNINITIALISED stack buffer
//  10:  add  x20, x0, #0x18       ; the NvGpuChannel at this + 0x18
//  1c:  bl   nvGpuChannelGetErrorNotification
//  20:  cbnz w0, +0x88            ; Result != 0 -> error path
//  24:  ldrh w1, [sp, #46]        ; w1 = notif.status  (field at offset 14)
//  28:  cbnz w1, +0x38            ; status != 0 -> "the GPU faulted"
//  2c:  ret
//
// libnx declares (switch/nvidia/gpu_channel.h:27)
//   Result nvGpuChannelGetErrorNotification(NvGpuChannel* c, NvNotification* notif);
// and ioctl.h documents the field as `u16 status; // always -1`, i.e. nonzero
// means "a notification is pending".
//
// The in-tree note that motivated going headless claimed Eden "STUBBED
// nvGpuChannelGetErrorNotification and nothing is written". That claim is NOT
// supported by any log: across three runs there are zero ErrorNotification or
// NvGpu lines, and the only NVDRV stubs reported are Initialize and SetAruid.
// Eden has never been asked, because no queue was ever created. So this is the
// same shape as an unverified claim that was already retracted elsewhere in this
// tree -- an assumption read off a code path that was never exercised.
//
// That is precisely why the wrapper is worth having, and the logging matters more
// than the fix: the first time a queue exists, this prints the real Result and
// the real status, and the question stops being a question.
//
// What the zeroing buys regardless of Eden's behaviour: `notif` is an
// uninitialised stack buffer that checkError() reads a u16 out of. Whether the
// callee fills it, leaves it alone, or the call fails, the caller now sees a
// defined value. That is a real defect on its own terms, independent of emulators.
//
// How this fixes it
// -----------------
// ld --wrap=nvGpuChannelGetErrorNotification redirects the one undefined
// reference in libdeko3d.a to __wrap_*, while the original stays reachable as
// __real_*. The wrapper zeroes the output before calling through, so:
//
//   - a real service fills it  -> passed through unchanged, real faults still seen
//   - a stub leaves it alone   -> status == 0, which means "no fault"
//
// Both cases are correct, so this works on hardware and on Eden without knowing
// which one it is running on. A shadowing definition of the symbol itself would
// need to reproduce the libnx calling convention exactly and would lose access to
// the real implementation; --wrap needs neither.
//
// This is the same "force a definition to win over the archive" shape as the
// forced-archive-member fix: the tool is correct, it just has to be asked.

#include <switch.h>

#include <cstdio>

namespace {

// printf-style, and the attribute is deliberate: a `{}` placeholder in a printf
// call has already happened in this tree and printed the probe's own source line
// into the log.
void note(const char* what, Result rc, unsigned status) {
  std::printf("[nvwrap] %s rc=%d status=0x%04X\n", what, static_cast<int>(rc), status);
  std::fflush(stdout);
}

// A handful is enough. This runs on the queue's fault-poll thread, so the point
// is to prove the wrap is live and that Eden is not filling the struct -- not to
// log every submission for the life of the process.
constexpr int kMaxNotes = 8;
int g_notes = 0;

}  // namespace

extern "C" Result __real_nvGpuChannelGetErrorNotification(NvGpuChannel* c,
                                                          NvNotification* notif);

extern "C" Result __wrap_nvGpuChannelGetErrorNotification(NvGpuChannel* c,
                                                          NvNotification* notif) {
  if (notif == nullptr) {
    // Nothing to write into. Let the real one produce the error, if it cares.
    return __real_nvGpuChannelGetErrorNotification(c, notif);
  }

  // Zero first, so "the callee wrote nothing" is indistinguishable from
  // "the callee wrote a clean notification" -- which is the point. Without this
  // the caller reads stack garbage.
  *notif = NvNotification{};

  const Result rc = __real_nvGpuChannelGetErrorNotification(c, notif);

  if (g_notes < kMaxNotes) {
    ++g_notes;
    note(rc == 0 ? "call rc=0" : "call rc!=0", rc, notif->status);
    if (g_notes == kMaxNotes) {
      note("further calls not logged", rc, notif->status);
    }
  }
  return rc;
}
