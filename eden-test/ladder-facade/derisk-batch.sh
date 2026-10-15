#!/bin/bash
# De-risk the whole batch of changes made together in this round.
#
#   threading_posix.cpp  PosixThread::set_name no longer WaitStarted()s on
#                Switch. XThread::Create names every new thread before it
#                resumes it, so a host thread that pthread_create()s but never
#                gets scheduled left the guest main thread parked forever at
#                the return address of ExCreateThread. The name is diagnostic
#                only; blocking the title on it is never worth it.
#
#   xthread.cpp    step breadcrumbs through XThread::Create, so the next run
#                names WHICH call blocks instead of only which function.
#
#   xobject.cpp    the resolution probe logs every "create" branch (not just
#                the first per address) and is capped, so it can see a guest
#                re-initialising a header after we stashed our handle into it.
#
#   xboxkrnl_rtl.cpp  critical section mutual exclusion moved to a host-side
#                table. The old code locked by arithmetic on the guest's own
#                lock_count, which cannot work for a section the title never
#                initialised (lock_count=128 was observed), and Leave returned
#                before signalling whenever recursion_count was 0.
#
#   xboxkrnl_threading.cpp  the wait-side trace gains host= so a guest address
#                in that log can be joined to a host address in the probe log.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/tmp/derisk-batch
rm -rf "$T" && mkdir -p "$T"

SDKINC="-isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include
 -I$SDK/include -I$SDK/src -I$SDK/include/rex/platform/switch_posix
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include
 -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash
 -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source
 -I$SDK/thirdparty/inja/include -I$SDK/thirdparty/catch2
 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include
 -I$SDK/thirdparty/libmspack/cabextract/mspack
 -I$SDK/thirdparty/FFmpeg -I$SDK/thirdparty/libavcodec -I$SDK/thirdparty/libavutil"

COMMON="-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC"

# FH1_SETUP_MARKS must match the real link. xthread.cpp guards its breadcrumb
# macro with #ifdef FH1_SETUP_MARKS and falls back to ((void)0) without it, so
# a de-risk build that omits it silently validates a file where every new
# XT_TRACEF has been compiled out -- and the string check then fails for a
# reason that has nothing to do with the change under test.
MARKS="-DFH1_SETUP_MARKS"

rc_all=0
run() {
  local label="$1" src="$2" out="$3"
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -fdata-sections -ffunction-sections \
    $COMMON $MARKS $SDKINC -c "$src" -o "$T/$out" 2>"$T/$out.err"
  local rc=$?
  local bytes=0; [ -f "$T/$out" ] && bytes=$(stat -c%s "$T/$out")
  local diag
  diag=$(grep -cE 'error:|warning:' "$T/$out.err" 2>/dev/null); diag=${diag:-0}
  printf '  %-46s rc=%-3s obj=%-10s diag=%s\n' "$label" "$rc" "$bytes" "$diag"
  if [ "$rc" -ne 0 ] || [ "$diag" -ne 0 ]; then
    grep -E 'error:|warning:' "$T/$out.err" | head -20 | sed 's/^/      /'
    rc_all=1
  fi
}

echo "=== compile all six changed TUs ==="
run core_threading_posix.o            "$SDK/src/core/threading_posix.cpp"            core_threading_posix.o
run system_xthread.o                  "$SDK/src/system/xthread.cpp"                  system_xthread.o
run system_xobject.o                  "$SDK/src/system/xobject.cpp"                  system_xobject.o
run system_thread_state.o             "$SDK/src/system/thread_state.cpp"             system_thread_state.o
run kernel_xboxkrnl_xboxkrnl_rtl.o    "$SDK/src/kernel/xboxkrnl/xboxkrnl_rtl.cpp"    kernel_xboxkrnl_xboxkrnl_rtl.o
run kernel_xboxkrnl_xboxkrnl_threading.o \
    "$SDK/src/kernel/xboxkrnl/xboxkrnl_threading.cpp" kernel_xboxkrnl_xboxkrnl_threading.o

echo ""
echo "=== control: a pre-existing breadcrumb that is known to print ==="
# If this one is missing, the flag did not take effect and every other string
# check below is measuring nothing.
PRE=$(aarch64-none-elf-strings "$T/system_xthread.o" 2>/dev/null | grep -c 'XT KTHREAD')
printf '  %-44s %s hit(s)\n' 'XT KTHREAD (pre-existing, known good)' "$PRE"
if [ "${PRE:-0}" -lt 1 ]; then
  echo "  *** the breadcrumb macro is compiled out in this build; fix the flags"
  rc_all=1
fi

echo ""
echo "=== the strings that must survive into .rodata ==="
# Each of these is a measurement or a fix that silently becomes a no-op if the
# compiler drops it, and a no-op instrument looks exactly like a clean result.
check_str() {
  local obj="$1" pat="$2" label="$3"
  local n
  n=$(aarch64-none-elf-strings "$T/$obj" 2>/dev/null | grep -c -- "$pat")
  printf '  %-44s %s hit(s)\n' "$label" "$n"
  if [ "${n:-0}" -lt 1 ]; then rc_all=1; fi
}
check_str system_xthread.o 'XT Create step=spawned'     'XThread::Create step breadcrumbs'
check_str system_xthread.o 'XT Create step=resumed'     'XThread::Create resume breadcrumb'
check_str system_xobject.o 'host=0x%x as_type=%d'      'XOBJ probe printf format'
check_str system_xobject.o 'WAIT in  obj='             'XObject::Wait entry probe'
check_str system_xobject.o 'WAIT out obj='             'XObject::Wait exit probe'
check_str system_xobject.o 'WAIT no-handle obj='       'XObject::Wait no-handle probe'
check_str kernel_xboxkrnl_xboxkrnl_threading.o 'NTWAIT ENTER seq='    'NtWait gap probe: entry'
check_str kernel_xboxkrnl_xboxkrnl_threading.o 'NTWAIT PRE-WAIT seq=' 'NtWait gap probe: before Wait'
check_str kernel_xboxkrnl_xboxkrnl_rtl.o 'host_owner=' 'critical section NOT HELD trace'
check_str kernel_xboxkrnl_xboxkrnl_threading.o 'guest={:#x} host={:#x}' 'wait trace host= field'
check_str kernel_xboxkrnl_xboxkrnl_threading.o 'NtCreateSemaphore: from lr=' 'semaphore creator LR'
check_str kernel_xboxkrnl_xboxkrnl_threading.o 'NtCreateEvent: from lr='    'event creator LR'

echo ""
echo "=== set_name must no longer wait on Switch ==="
# WaitStarted() in set_name is the exact mechanism that wedged the guest main
# thread, so assert the call is gone from PosixThread::set_name's own path.
# Checked by disassembly, not by a string: the fix is a control-flow change and
# emits no distinctive text.
if aarch64-none-elf-objdump -d --demangle "$T/core_threading_posix.o" 2>/dev/null \
     | awk '/PosixThread::set_name/,/^$/' | grep -q 'WaitStarted'; then
  echo "  *** WaitStarted still reachable from PosixThread::set_name"
  rc_all=1
else
  echo "  PosixThread::set_name no longer calls WaitStarted: good"
fi

echo ""
echo "=== the flush-path probes must be printf-shaped, not fmt-shaped ==="
# LOSSY_FREE_TRACE is snprintf-based, so an fmt "seq={}" placeholder is emitted
# VERBATIM. A probe printing its own source line is indistinguishable at a glance
# from a probe that works, and "seq={} handle={:#x}" was read as data for a whole
# build cycle. Reject any literal braces in a probe format string.
BRACE=$(for f in core_threading_posix system_xthread system_xobject \
             system_thread_state kernel_xboxkrnl_xboxkrnl_rtl \
             kernel_xboxkrnl_xboxkrnl_threading; do
          aarch64-none-elf-strings "$T/$f.o" 2>/dev/null \
            | grep -E '^(WAIT|XOBJ|NTWAIT|NtCreate)' | grep '{' || true
        done)
if [ -n "$BRACE" ]; then
  echo "  *** fmt-style placeholders found in a printf (flushing) probe:"
  printf '%s\n' "$BRACE" | sed 's/^/      /'
  rc_all=1
else
  echo "  no fmt placeholders in any flushing probe: good"
fi

echo ""
echo "=== every XObjProbeDump call site must be budget-gated ==="
# The "reuse" branch once read `if (probe)` with no budget, so it emitted one
# line per (host thread, address) pair -- thousands of them. The guest reached
# only import 9,508 of 74,345 in 200 s because it was writing its own log at
# ~8 ms a line. Per-thread dedup is NOT a cap: many host threads reach the same
# objects. Every emission site has to go through XObjProbeBudget().
SRC="$SDK/src/system/xobject.cpp"
SITES=$(grep -c 'XObjProbeDump(' "$SRC" || true)
GATED=$(grep -c 'XObjProbeBudget()' "$SRC" || true)
printf '  XObjProbeDump call sites : %s\n' "$SITES"
printf '  XObjProbeBudget() checks : %s\n' "$GATED"
# The dump helper itself declares one call site implicitly? No: it is called
# from PRE, reuse, create and unhandled-type, so sites == gated checks.
if [ "$SITES" -ne "$GATED" ]; then
  echo "  *** an emission site is not budget-gated (sites != checks)"
  rc_all=1
else
  echo "  every emission site is budget-gated: good"
fi

echo ""
if [ "$rc_all" -eq 0 ]; then echo "DE-RISK OK - safe to run the full build"; else echo "DE-RISK FAILED"; fi
echo "DONE"
