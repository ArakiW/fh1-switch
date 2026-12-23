#!/bin/bash
# build-verify.sh -- rebuild the trace NRO and report every per-TU error file
# size, so a silent partial failure cannot be mistaken for success.
#
# Kept as a file rather than an inline `docker run -lc` because PowerShell
# rewrites quotes, $(...) and < inside such a command line.
set -u
GEN=/work/.local/pinyon-shift/.local/generated
OUT=/work/out/fh1-trace
cd "$GEN" || exit 1
mkdir -p "$OUT"

# Every translation unit this run rebuilds.  Single source of truth: the .err sweep
# and the link-line/freshness check below both iterate it, so adding a probe here is
# what makes forgetting the link line a 1-second failure instead of a 45-minute one.
BUILD_TUS="system_runtime_marks system_xmemory_marks core_memory_posix_switch \
 core_mman_switch core_filesystem_posix host_path_device \
 core_mapped_memory_posix system_xex_module system_user_module \
 filesystem_host_path_entry \
 system_mmio_handler \
 system_kernel_state system_xthread system_xthread_switch \
 system_xmodule system_xobject system_util_object_table \
 system_xdbf_utils kernel_xboxkrnl_memory kernel_xboxkrnl_threading \
 kernel_xboxkrnl_xboxkrnl_rtl \
 kernel_crt_threading system_thread_state \
 main hostptr_scan handle_census waiter_search guest_gap \
 kHostTable kHostTable_xmedia kHostTable_speech module_registry \
 filesystem_devices_null_file"

# Stamped before anything is rebuilt; the freshness check compares against it, so it
# must be touched, not created, or a leftover from a previous run would be newer
# than this run's objects.
: > "$OUT/.build-start"

bash /work/projects/m3-deko3d-backend-skeleton/build.sh > /tmp/backend.log 2>&1
echo "backend build rc=$?"

bash "$GEN/ladder/link-trace.sh" > /tmp/link.log 2>&1
echo "link rc=$?"
echo ""
echo "=== per-TU compiler error files (0 = clean) ==="
for f in $BUILD_TUS; do
  if [ -f "$OUT/$f.err" ]; then
    n=$(stat -c%s "$OUT/$f.err")
    printf '  %-20s %8s B' "$f.err" "$n"
    if [ "$n" -gt 0 ]; then printf '   <-- FIRST ERROR:\n'; head -4 "$OUT/$f.err" | sed 's/^/       /'; else printf '\n'; fi
  else
    printf '  %-20s (absent)\n' "$f.err"
  fi
done
echo ""
echo "=== link line completeness + freshness ==="
# Two failures of the same shape, both of which have cost a 45-minute build here:
#
#   COMPILED_NOT_LINKED  -- a probe was added with its compile step but not to the
#                           link line.  Every .err was 0 B, the .o built at the right
#                           size, and only the final link said "undefined reference".
#   STALE                -- an object that IS on the link line but was not rebuilt
#                           this run, so the NRO silently contains the previous build.
#
# The list below is the same explicit TU list the .err sweep above uses.  It is
# deliberately NOT derived by regexing link-trace.sh for `-o "$OUT/..."`, because
# that misses loop-built outputs (line 365 compiles "$OUT/kHostTable_$m.o" in a
# for-loop) and produced two false "LINKED_NOT_COMPILED" reports when I tried it.
# A hand-maintained list that the verifier already trusts is the more reliable
# source, and adding a probe to the .err list is what forces the link-line update.
LINK_LINE=$(sed -n '/-Wl,--start-group/,/-Wl,--end-group/p' "$GEN/ladder/link-trace.sh")
# $REBUILD is a multi-line quoted list of "name:source" entries; the link step turns
# it into $OBJS via ${entry%%:*}, so those objects are link inputs even though their
# names never appear literally on the --start-group line.  Both the first build
# version of this check and the hand-maintained-list version got this wrong and
# reported 22 false "COMPILED_NOT_LINKED" -- hence this expansion.
#
# The leading 'sed s/^REBUILD="//' is load-bearing and was found by measurement, not
# by reasoning: without it the first extracted name is "REBUILD=system_runtime_marks",
# because tr -d '"' deletes the quotes and glues the assignment name onto the first
# element.  That silently dropped exactly one of 31 names, so 30 passed and 1 failed,
# which is the shape of a real defect rather than a parsing bug.  The self-test in
# eden-test/selftest-link-line-check.sh asserts this name explicitly.
REBUILD_NAMES=$(sed -n '/^REBUILD="/,/"/p' "$GEN/ladder/link-trace.sh" \
  | sed 's/^REBUILD="//' | tr -d '"' | tr ' \t' '\n\n' | grep ':' \
  | sed 's/:.*//' | sed 's/\.o$//')
LINKED_NAMES=$(
  { printf '%s\n' "$REBUILD_NAMES"
    printf '%s' "$LINK_LINE" | grep -oE '\$OUT/[a-zA-Z0-9_.-]+\.o' | sed 's#\$OUT/##; s/\.o$//'
  } | sort -u
)
missed=0
for f in $BUILD_TUS; do
  if ! printf '%s\n' "$LINKED_NAMES" | grep -qx "$f"; then
    echo "  COMPILED_NOT_LINKED  $f.o   <-- not in \$REBUILD and not on the --start-group list"
    missed=$((missed+1))
    continue
  fi
  # Freshness: only meaningful for TUs this run recompiles.  $NOGPL/$GUEST/$OBJS
  # are prebuilt sdk-obj entries and are legitimately old, so they are excluded by
  # simply not being in this list.
  if [ -f "$OUT/$f.o" ]; then
    if [ "$OUT/$f.o" -ot "$OUT/.build-start" ]; then
      echo "  STALE               $f.o is older than this run's start   <-- stale object linked"
      missed=$((missed+1))
    fi
  else
    echo "  MISSING_OBJECT      $f.o   <-- on the link line but was never produced"
    missed=$((missed+1))
  fi
done
if [ "$missed" -eq 0 ]; then
  echo "  OK  all $(echo $BUILD_TUS | wc -w) rebuilt TUs are on the link line and newer than build start"
else
  echo "  $missed PROBLEM(S)"
fi
echo ""
echo "=== guest instrument presence (CONTENT, not mtime) ==="
# The guest's 233 recompiled TUs are NOT rebuilt by link-trace.sh; it archives
# obj-aarch64/ with `ar`.  Four separate failures hid behind "the build reported
# success" before this check existed:
#   1. obj-aarch64/ was never rebuilt at all (6 days stale)
#   2. build-all-aarch64.sh pointed at /work/gen, an empty tree -- 0 TUs compiled
#   3. a '#' comment inside INC="..." truncated the assignment (INC: unbound variable)
#   4. OBJ was not exported to the xargs child shells, so every object went to "/"
# In all four the .tsv said "234 ok" with fresh-looking byte sizes, because it stat'd
# whatever files existed.  mtime is not usable here either: a 270 MB tree rewritten
# through this bind mount keeps stale host-side directory timestamps.
#
# So the only trustworthy check is content: do the objects that get archived actually
# reference the hooks?  N objects out of N is the pass condition.
GUEST_OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64
if [ -d "$GUEST_OBJ" ]; then
  tot=0; withCount=0; withPc=0
  # Tool choice is validated, not hardcoded.  aarch64-none-elf-nm in the
    # ac-switch-builder-llvm18 image emits ONE line for these objects where llvm-nm
    # emits ~2,190, so this whole check degraded to "CHECKER BROKEN" on every build
    # and the presence dimension went unmeasured.  Pick the first tool that actually
    # reads the control object, and name the winner so the control line below is not
    # just a number with no provenance.
  CTL_OBJ="$GUEST_OBJ/pinyon_shift_recomp.0.o"
    NM=""
  for t in llvm-nm aarch64-none-elf-nm nm; do
    if command -v "$t" >/dev/null 2>&1 && [ "$("$t" -C "$CTL_OBJ" 2>/dev/null | wc -l)" -gt 1 ]; then
      NM="$t"
      break
      fi
  done
  if [ -z "$NM" ]; then
    echo "  no usable nm on PATH (tried llvm-nm, aarch64-none-elf-nm, nm)"
    echo "  CHECKER BROKEN: cannot read the guest objects at all"
    withCount=0; withPc=0; tot=0; ctl=0
  else
    echo "  nm in use          : $NM"
    for o in "$GUEST_OBJ"/pinyon_shift_recomp.*.o; do
      tot=$((tot+1))
      if "$NM" -C "$o" 2>/dev/null | grep -q 'fh1_watch::Count'; then
        withCount=$((withCount+1))
        fi
      if "$NM" -C "$o" 2>/dev/null | grep -q 'fh1_pc_sample'; then
        withPc=$((withPc+1))
      fi
    done
    echo "  recomp objects      : $tot"
    echo "  reference Count     : $withCount"
    echo "  reference pc_sample : $withPc"
    # Positive control: a symbol every recomp object defines.  Without it a missing
    # nm would report 0/233 and look like a clean failure rather than a broken check.
    ctl=$("$NM" -C "$CTL_OBJ" 2>/dev/null | grep -c 'sub_')
    echo "  control sub_* in .o0: $ctl"
  fi
  if [ "$tot" -eq 0 ] || [ "$ctl" -eq 0 ]; then
    echo "  CHECKER BROKEN: nm produced nothing; the numbers above are meaningless"
  elif [ "$withCount" -ne "$tot" ] || [ "$withPc" -ne "$tot" ]; then
    echo "  FAIL: some guest objects are not instrumented -- the NRO will not contain"
    echo "        the guest-side census or PC sampler, and they will report zeros"
    echo "        that look like guest results.  Run build-all-aarch64.sh first."
  else
    echo "  OK  all $tot guest objects carry both hooks"
  fi
else
  echo "  FAIL: $GUEST_OBJ does not exist"
fi
echo ""
echo "=== facade inputs (must exist before the link can succeed) ==="
for f in /work/out/fh1-facade/librex-facade-xmedia.a \
         /work/out/fh1-facade/librex-facade-speech.a \
         /work/projects/nro-slimming/stage/kHostTable_xmedia.cpp \
         /work/projects/nro-slimming/stage/kHostTable_speech.cpp \
         /work/projects/nro-slimming/stage/ppc_func_mappings_xmedia.bin \
         /work/projects/nro-slimming/stage/ppc_func_mappings_speech.bin; do
  if [ -f "$f" ]; then printf '  OK      %s (%s B)\n' "$f" "$(stat -c%s "$f")"
  else printf '  MISSING %s  <-- run eden-test/ladder-facade/build-facades.sh\n' "$f"; fi
done
echo ""
echo "=== artifact ==="
if [ ! -f "$OUT/fh1-switch.elf" ]; then
  echo "  ELF MISSING -- the link did not produce one"
  echo "  --- link log tail ---"
  tail -25 /tmp/link.log | sed 's/^/    /'
  exit 1
fi
# elf2nro reports failure on its own line and the link script does NOT exit
# non-zero for it, so a stale NRO from an earlier run survives a "successful"
# build and every later test runs the wrong binary. That happened twice before
# this check existed. Require the NRO to be newer than the ELF it came from, and
# refuse on any elf2nro error output.
if [ -s "$OUT/elf2nro.err" ]; then
  echo "  elf2nro reported an error:"
  sed 's/^/    /' "$OUT/elf2nro.err"
  echo "  NRO is STALE -- refusing to report success"
  exit 1
fi
if [ -f "$OUT/fh1-switch.nro" ] && [ "$OUT/fh1-switch.nro" -nt "$OUT/fh1-switch.elf" ]; then
  stat -c '  fh1-switch.nro  %s B  %y' "$OUT/fh1-switch.nro"
else
  echo "  NRO MISSING OR OLDER THAN THE ELF -- the pack step did not run"
  stat -c '  fh1-switch.elf  %s B  %y' "$OUT/fh1-switch.elf"
  stat -c '  fh1-switch.nro  %s B  %y' "$OUT/fh1-switch.nro" 2>/dev/null || echo "  (no nro)"
  exit 1
fi
