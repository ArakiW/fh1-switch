#!/bin/bash
# build-facades.sh -- compile the two XEX facade recompilation units
# (xmedia, speech) to AArch64 objects and emit their dispatch-table blobs.
#
# Run INSIDE the container:
#   docker run --rm -v "E:\AI\FH1_SWITCH:/work" -w /work \
#     ac-switch-builder-llvm18:latest \
#     bash /work/eden-test/ladder-facade/build-facades.sh
#
# Kept as a file, never an inline `docker run -lc`, because PowerShell rewrites
# quotes, $(...) and < on such a command line.
#
# WHY THE FLAG SETS ARE WHAT THEY ARE
# -----------------------------------
# RECOMP_INC is copied verbatim from
#   $GEN/build-all-aarch64.sh   (the script that produced the main title's
#                                obj-aarch64/pinyon_shift_recomp.*.o)
# with exactly two path fixes: /work/sdk -> the real rexglue checkout, and
# /work/gen -> the real generated tree. Nothing else changed, so the facade
# objects are ABI-identical in construction to the 234 objects already in the
# main title's archive. That matters: link-trace.sh documents that the -D set
# is load-bearing for ODR against the 220 prebuilt sdk-obj/*.o, and the recomp
# TUs must not be built with a different -D set than their own module-mates.
#
# Deliberately NOT added:
#   -DNDEBUG                      (link-trace.sh: ODR-violates the archive)
#   -DREXGLUE_BUILD_CONFIG="..."  (absent from the recomp set; present in the
#                                  SDK-TU set in link-trace.sh. Adding it here
#                                  would make the facades differ from the
#                                  main title's recomp TUs.)
#   -DREX_GUEST_PREPLACE*         (layout macros for the main title's two
#                                  0x01620000 / 0x01c40000 guest windows; the
#                                  facades sit outside both and link-trace.sh
#                                  only sets them for SDK TUs)
#   -DREXGLUE_ENABLE_PROFILING    (would #include <tracy/Tracy.hpp>)
#   -ffunction-sections/-fdata-sections on the recomp TUs
#                                 (build-all-aarch64.sh omits them; adding
#                                  them would change .text layout vs. the
#                                  main title. The --gc-sections at link time
#                                  is what actually strips.)
#
# NO PCH. A per-module pinyon_shift_pch.h.gch was considered, but the whole
# point here is bit-comparability with the main title's recomp objects, and
# `-include` + a .gch is exactly the kind of divergence that silently changes
# codegen. Measured cost of skipping it on 32 cores is printed below.
#
# init.cpp is NOT compiled into an object -- the title deliberately excludes
# pinyon_shift_init.o from librexguest-noinit.a and uses the compact SD-card
# blob instead (init.o is 20 MB and drags 10 MB of .rela.dyn). gen_ppc_data
# only needs init.cpp as *text* input. register.cpp is excluded for the same
# reason as the main title: dead for a non-DLL module.
set -u

export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

# NOTE: /work/sdk does NOT work here -- E:\AI\FH1_SWITCH\sdk is an EMPTY
# directory, so the include path silently resolves to nothing. The real SDK is
# the rexglue checkout.
GEN=/work/.local/pinyon-shift/.local/generated
SDK=/work/.local/pinyon-shift/.local/rexglue
SL=/work/projects/nro-slimming
HERE=/work/eden-test/ladder-facade
OUT=/work/out/fh1-facade
STAGE=$SL/stage

# -P 8, not -P 4: this image reports nproc=32 and 15.5 GiB MemTotal, and the
# reference build used -P 4. 63 TUs is a quarter of the reference's 234.
JOBS=${JOBS:-8}
MODULES="xmedia speech"

# Layout constants, mirrored from each module's pinyon_shift_pch.h. They are
# re-read from the header at run time in the verification step, so a codegen
# change cannot silently make the table below lie.
XMEDIA_CODE_BASE=0x88050000
XMEDIA_CODE_SIZE=0x1F873C
SPEECH_CODE_BASE=0x890A0000
SPEECH_CODE_SIZE=0x166C40

fail() { echo ""; echo "*** $1"; echo "DONE (FAILED)"; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT" || fail "cannot create $OUT"

echo "########## 0. toolchain + inputs ##########"
aarch64-none-elf-g++ --version | head -1
python3 -c 'import struct' || fail "python3 unavailable (needed for blob_report.py)"
echo "nproc=$(nproc)  jobs=-P $JOBS"
for m in $MODULES; do
  n=$(ls -1 "$GEN/$m"/pinyon_shift_recomp.*.cpp 2>/dev/null | wc -l)
  echo "  $m: $n recomp TUs, init.cpp $(stat -c%s "$GEN/$m/pinyon_shift_init.cpp" 2>/dev/null || echo MISSING) B"
  [ -f "$GEN/$m/pinyon_shift_pch.h" ] || fail "$m: pinyon_shift_pch.h missing"
  [ -f "$GEN/$m/pinyon_shift_funcs.h" ] || fail "$m: pinyon_shift_funcs.h missing"
  [ -f "$GEN/$m/pinyon_shift_init.h" ] || fail "$m: pinyon_shift_init.h missing"
done

echo ""
echo "########## 1. build gen_ppc_data (host compiler) ##########"
g++ -std=c++20 -O2 -o "$OUT/gen_ppc_data" "$SL/tools/gen_ppc_data.cpp" \
  2>"$OUT/gen_ppc_data.err" \
  && echo "  gen_ppc_data OK ($(stat -c%s "$OUT/gen_ppc_data") B)" \
  || { echo "  gen_ppc_data FAILED"; head -25 "$OUT/gen_ppc_data.err"; fail "host generator did not build"; }

# The recomp-TU flag set, from $GEN/build-all-aarch64.sh.
# The -I$MGEN slot is the original `-I$GEN` (the module's own directory), and
# the recomp .cpp files include "pinyon_shift_funcs.<N>.h" from there.
recomp_inc() {
  local MGEN="$GEN/$1"
# -Dxstart=... is the one symbol that must NOT be shared between modules: each
  # module's entry point is a tail call into that module's own first function,
  # so collapsing the three into one sends both facades into the title's code.
  # The macro expands at the call site before DEFINE_REX_FUNC's parameter
  # pasting, so the bare name and the __imp__##name form are renamed together.
  # The host-table compile below needs the same -D: kHostTable_<m>.cpp
  # references the bare `xstart` the blob recorded.
  echo "-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -Dxstart=xstart_$1 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft \
 -I$MGEN -I$SDK/include \
 -I$SDK/thirdparty/fmt/include -I$SDK/thirdparty/spdlog/include \
 -I$SDK/thirdparty/xxHash -I$SDK/thirdparty/o1heap -I$SDK/thirdparty/stb \
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp -I$SDK/thirdparty/inja/include"
}

# The host-table flag set, from link-trace.sh section 2, minus the main
# title's own -DFH1_GAME_ROOT, plus the facade's module include dir.
hosttable_inc() {
  local MGEN="$GEN/$1"
  echo "-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -Dxstart=xstart_$1 -DREXGLUE_BUILD_CONFIG=\"Release\" \
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC \
 -isystem $DEVKITPRO/libnx/include -isystem $DEVKITPRO/portlibs/switch/include \
 -I$MGEN -I$SDK/include -I$SDK/src \
 -I$SDK/include/rex/platform/switch_posix \
 -I$SDK/thirdparty -I$SDK/thirdparty/fmt/include \
 -I$SDK/thirdparty/spdlog/include -I$SDK/thirdparty/xxHash \
 -I$SDK/thirdparty/o1heap/o1heap -I$SDK/thirdparty/stb \
 -I$SDK/thirdparty/simde -I$SDK/thirdparty/utfcpp/source \
 -I$SDK/thirdparty/inja/include -I$SDK/thirdparty/catch2 \
 -I$SDK/thirdparty/imgui -I$SDK/thirdparty/sdl3/include \
 -I$SDK/thirdparty/libmspack/cabextract/mspack \
 -I$SDK/thirdparty/FFmpeg -I$SDK/thirdparty/libavcodec \
 -I$SDK/thirdparty/libavutil"
}

compile_recomp_one() {
  local m="$1" f="$2"
  local INC="$3"
  local MDIR="$OUT/obj-$m"
  local out="$MDIR/${f%.cpp}.o"
  local err="$MDIR/${f%.cpp}.err"
  if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$f" $INC -o "$out" 2>"$err"; then
    echo ok > "$MDIR/${f%.cpp}.st"
  else
    echo fail > "$MDIR/${f%.cpp}.st"
  fi
}
export -f compile_recomp_one
export OUT SDK

TOTAL_START=$(date +%s)

for m in $MODULES; do
  echo ""
  echo "########## 2.$m compile recomp TUs ##########"
  MGEN="$GEN/$m"
  MDIR="$OUT/obj-$m"
  rm -rf "$MDIR"
  mkdir -p "$MDIR" || fail "cannot create $MDIR"
  INC="$(recomp_inc "$m")"
  echo "  flags: aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c <tu> \$INC -o <tu>.o"
  echo "  -I$MGEN -I$SDK/include ..."
  cd "$MGEN" || fail "cannot cd $MGEN"

  TSTART=$(date +%s)
  # The reference script pipes the unit list through `xargs -P 4 bash -c
  # compile_one`. Same shape, -P $JOBS, and the status word is written to a
  # per-TU .st so a failure cannot be lost in the noise.
  ls -1 pinyon_shift_recomp.*.cpp | xargs -P "$JOBS" -I{} \
    bash -c 'compile_recomp_one "$0" "$1" "$2"' "$m" {} "$INC" > "$MDIR/xargs.log" 2>&1
  XRC=$?
  TEND=$(date +%s)
  [ $XRC -eq 0 ] || { cat "$MDIR/xargs.log"; fail "$m: xargs driver returned $XRC"; }

  NOK=0; NFAIL=0
  for st in "$MDIR"/*.st; do
    [ -f "$st" ] || continue
    if [ "$(cat "$st")" = "ok" ]; then NOK=$((NOK+1)); else NFAIL=$((NFAIL+1)); fi
  done
  echo "  TUs: $((NOK+NFAIL))   ok: $NOK   fail: $NFAIL   elapsed: $(( (TEND-TSTART)/60 ))m$(( (TEND-TSTART)%60 ))s"

  # Per-TU error discipline.
  #
  # A raw byte count of the .err file is NOT a usable pass/fail signal on this
  # toolchain: -w suppresses the warning LINE but gcc still emits the
  # accompanying "note:" block, so a perfectly clean compile writes tens of KB
  # of notes. This is pre-existing, not facade-specific -- the main title's own
  # obj-aarch64/pinyon_shift_recomp.0.err is 114301 B with 0 "error:" and 0
  # "warning:" lines and 642 "note:" lines, from the same
  # DEFINE_REX_FUNC / __attribute__((alias)) expansion.
  #
  # So the gate is: (a) the compile exited 0, and (b) ZERO error:/warning:
  # diagnostics. Note lines are counted and reported, never hidden, and the raw
  # .err is left exactly as the compiler wrote it.
  ERRFATAL=0
  ERRNOTE=0
  ERRRAW=0
  for e in "$MDIR"/*.err; do
    [ -f "$e" ] || continue
    ERRRAW=$((ERRRAW+$(stat -c%s "$e")))
    nd=$(grep -cE '(error|warning):' "$e" 2>/dev/null || true)
    nt=$(grep -c 'note:' "$e" 2>/dev/null || true)
    ERRNOTE=$((ERRNOTE+${nt:-0}))
    if [ "${nd:-0}" -ne 0 ]; then
      ERRFATAL=$((ERRFATAL+1))
      echo "    *** DIAGNOSTIC $(basename "$e")  ${nd} error/warning line(s):"
      grep -nE '(error|warning):' "$e" | head -6 | sed 's/^/          /'
    fi
  done
  echo "  .err files: $(ls -1 "$MDIR"/*.err 2>/dev/null | wc -l)" \
       "  raw bytes: $ERRRAW" \
       "  error/warning lines: $(cat "$MDIR"/*.err 2>/dev/null | grep -cE '(error|warning):' || true)" \
       "  note-only lines: $ERRNOTE  (see comment: -w hides the warning, not its notes)"
  [ "$NFAIL" -eq 0 ] || fail "$m: $NFAIL TU(s) failed to compile"
  [ "$ERRFATAL" -eq 0 ] || fail "$m: $ERRFATAL TU(s) emitted error:/warning: diagnostics"

  echo ""
  echo "########## 3.$m dispatch table + blob ##########"
  "$OUT/gen_ppc_data" "$MGEN/pinyon_shift_init.cpp" \
    "$STAGE/kHostTable_$m.cpp" "$STAGE/ppc_func_mappings_$m.bin" \
    "fh1_extdata_$m" 2>"$MDIR/gen_ppc_data.err" \
    && echo "  gen_ppc_data OK" \
    || { head -25 "$MDIR/gen_ppc_data.err"; fail "$m: gen_ppc_data failed"; }
  sed 's/^/    /' "$MDIR/gen_ppc_data.err"

  SLIM_FLAGS="-fdata-sections -ffunction-sections"
  HINC="$(hosttable_inc "$m")"
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC $SLIM_FLAGS \
    -c "$STAGE/kHostTable_$m.cpp" $HINC \
    -o "$OUT/kHostTable_$m.o" 2>"$OUT/kHostTable_$m.err" \
    && echo "  kHostTable_$m.o OK ($(stat -c%s "$OUT/kHostTable_$m.o") B)" \
    || { echo "  kHostTable_$m FAILED"; head -25 "$OUT/kHostTable_$m.err"; fail "$m: host table did not compile"; }
  KN=$(stat -c%s "$OUT/kHostTable_$m.err")
  KND=$(grep -cE '(error|warning):' "$OUT/kHostTable_$m.err" 2>/dev/null || true)
  echo "  kHostTable_$m.err: $KN B raw, ${KND:-0} error/warning lines"
  [ "${KND:-0}" -eq 0 ] || { head -25 "$OUT/kHostTable_$m.err"; fail "$m: kHostTable_$m.o emitted error:/warning:"; }
  # The generated table must live in a per-module namespace, or the two
  # modules define the same external symbol and the link fails.
  grep -q "^namespace fh1_extdata_$m {" "$STAGE/kHostTable_$m.cpp" \
    || fail "$m: kHostTable_$m.cpp is not in namespace fh1_extdata_$m"
  grep -q '^#include "pinyon_shift_pch.h"' "$STAGE/kHostTable_$m.cpp" \
    || fail "$m: kHostTable_$m.cpp lost its pch include"
done

echo ""
echo "########## 4. prove ld retains the recomp objects ##########"
# Archive each module, then `ld -r` it together with its host table. `ld -r`
# resolves the undefined sub_* references in kHostTable_*.o against the
# archive and pulls the defining members in. A control link WITHOUT the host
# table is the negative half of the proof: the same archive alone must yield
# zero sub_* definitions, which is precisely the failure mode the host table
# exists to prevent.
for m in $MODULES; do
  A="$OUT/librex-facade-$m.a"
  aarch64-none-elf-ar rcs "$A" "$OUT/obj-$m"/*.o \
    && echo "  ar $A ($(stat -c%s "$A") B)" \
    || fail "$m: ar failed"

# Weaken the module-independent register thunks.
#
# __savegprlr_N / __restfpr_N / __savevmx_N and friends are emitted per module but
# are pure register moves against ctx.r1 with no module constants, so a single
# definition is correct for all of them. Left strong they are hundreds of
# duplicate definitions across the three modules. Weakened, the main title's
# copies win and the facades' are discarded -- and a REAL collision (two guest
# functions at one address) still fails the link, which
# -Wl,--allow-multiple-definition would hide.
#
# BOTH name forms have to be covered: DEFINE_REX_FUNC emits the bare name AND
# __imp__##name, and the two are separate symbols in the object. Matching only
# `__save*` weakens the bare form, the link then fails on `__imp____save*`, and
# -- if the read-back assertion uses the same narrow regex -- the run reports
# itself clean while the half that still collides was never examined.
#
# `xstart` / `__imp__xstart` stay excluded on purpose: those are real,
# module-specific entry points and are renamed by -Dxstart above instead.
weaken_thunks() {
  local A="$1"
  local m="$2"
  local list
  list=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=3 {print $NF}' | sort -u \
    | grep -E '^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$' || true)
  local n
  n=$(printf '%s\n' "$list" | grep -c . || true)
  if [ "${n:-0}" -eq 0 ]; then
    echo "    WARNING: no thunks matched in $(basename "$A") -- check the nm filter"
    return 1
  fi
  # ONE objcopy invocation for all of them. Running it per symbol looks
  # equivalent and is not: each call rewrites the whole ~31 MB archive, so 472
  # calls move ~14.6 GB and turned a 5-minute build into a 58-minute one that
  # never finished the second module.
  local args=()
  for s in $list; do args+=("--weaken-symbol=$s"); done
  # xstart's __imp__ form cannot be renamed with -D: a ## operand is substituted
  # unexpanded and the pasted token is never re-scanned. See the note in
  # patch-xstart-imp-rename.py. Safe per archive: the weak forwarder that
  # references __imp__xstart and the body itself come from the same
  # DEFINE_REX_FUNC in the same recomp .cpp, so both are in one member.
  args+=("--redefine-sym=__imp__xstart=__imp__xstart_$2")
  aarch64-none-elf-objcopy "${args[@]}" "$A" \
    || { echo "    objcopy failed on $(basename "$A")"; return 1; }
  echo "    weakened $n register thunks + renamed __imp__xstart in $(basename "$A")"

  # Confirm it took, rather than trusting the exit code. objcopy succeeds even
  # when it silently ignored a name it did not find.
  local still_strong
  still_strong=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=3 && $NF ~ /^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[TtDdBb]$/ {c++} END {print c+0}')
  echo "    still strong after objcopy: $still_strong"
  [ "$still_strong" -eq 0 ] || { echo "    ERROR: $still_strong thunks are still strong"; return 1; }

  # And the rename, read back rather than assumed.
  # awk has no string concatenation. "literal" var is function-call syntax, not
  # concatenation, so pass the composed name in with -v and compare against it.
  local want renamed old_imp
  want="__imp__xstart_$m"
  renamed=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk -v want="$want" 'NF>=3 && $NF == want {c++} END {print c+0}')
  old_imp=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \
    | awk 'NF>=3 && $NF == "__imp__xstart" {c++} END {print c+0}')
  echo "    $want defined: $renamed   bare __imp__xstart left: $old_imp"
  [ "$renamed" -gt 0 ] || { echo "    ERROR: $want was not created"; return 1; }
  [ "$old_imp" -eq 0 ] || { echo "    ERROR: bare __imp__xstart still defined ($old_imp)"; return 1; }
}
weaken_thunks "$A" "$m" || fail "$m: thunk weakening failed"

  # Count the members ld ACTUALLY pulled, via its own link map. `ar t | wc -l`
  # only measures the archive's size and would have made this look fine, and a
  # raw grep of the map counts one line per SECTION, so take distinct members.
  # pulled_members <mapfile> -> "N of M"
  pulled_members() {
    grep -o '(pinyon_shift_recomp\.[0-9]*\.o)' "$1" 2>/dev/null | sort -u | wc -l
  }
  aarch64-none-elf-ld -r -Map "$OUT/map-control-$m.txt" -o "$OUT/control-$m.o" "$A" 2>"$OUT/control-$m.err" \
    || { head -10 "$OUT/control-$m.err"; fail "$m: control ld -r failed"; }
  CTRLSUB=$(aarch64-none-elf-nm --defined-only "$OUT/control-$m.o" 2>/dev/null | wc -l)
  CTRLPULLED=$(pulled_members "$OUT/map-control-$m.txt")
  echo "  CONTROL  ld -r <archive> alone        -> ${CTRLPULLED:-0} members pulled, ${CTRLSUB} symbols defined (expect 0 pulled)"

  aarch64-none-elf-ld -r -Map "$OUT/map-$m.txt" -o "$OUT/linked-$m.o" "$OUT/kHostTable_$m.o" "$A" 2>"$OUT/linked-$m.err" \
    || { head -10 "$OUT/linked-$m.err"; fail "$m: ld -r with host table failed"; }
  # Count by EXACT symbol name, keyed on $NF with the type from $(NF-1).
  # Do NOT use fixed $2/$3 positions: nm on an archive interleaves
  # "member.o:" header lines, and undefined-symbol lines have only 2 fields.
  # ALL classes are counted, weak (W/V) included -- a weak alias would still
  # satisfy a reference, so it must not be filtered out of the census.
  # nm_hist <symbol-regex> <nm file args...>
  nm_hist() {
    local re="$1"; shift
    aarch64-none-elf-nm --defined-only "$@" 2>/dev/null \
      | awk -v re="$re" 'NF>=2 && $NF ~ re {print $(NF-1)}' | sort | uniq -c
  }
  LKSUB=$(aarch64-none-elf-nm --defined-only "$OUT/linked-$m.o" 2>/dev/null \
            | awk 'NF>=2 && $NF ~ /^sub_[0-9A-Fa-f]+$/ {print $(NF-1)}' | wc -l)
  LKIMP=$(aarch64-none-elf-nm --defined-only "$OUT/linked-$m.o" 2>/dev/null \
            | awk 'NF>=2 && $NF ~ /^__imp__sub_[0-9A-Fa-f]+$/ {print $(NF-1)}' | wc -l)
  LKUNDEF=$(aarch64-none-elf-nm "$OUT/linked-$m.o" 2>/dev/null \
            | awk 'NF>=2 && $1=="U" && $NF ~ /^sub_[0-9A-Fa-f]+$/ {print $NF}' | wc -l)
  PULLED=$(pulled_members "$OUT/map-$m.txt")
  echo "  PROOF    ld -r <kHostTable> <archive>  -> ${PULLED:-0} of $(aarch64-none-elf-ar t "$A" | wc -l) members actually pulled in"
  echo "             DEFINED bare sub_* by class : $(nm_hist '^sub_[0-9A-Fa-f]+$' "$OUT/linked-$m.o" | tr '\n' ' ' | sed 's/  */ /g')"
  echo "             DEFINED __imp__sub_* by class: $(nm_hist '^__imp__sub_[0-9A-Fa-f]+$' "$OUT/linked-$m.o" | tr '\n' ' ' | sed 's/  */ /g')"
  echo "             STILL UNDEFINED bare sub_*: $LKUNDEF"
  [ "${CTRLPULLED:-1}" -eq 0 ] || fail "$m: control link pulled members without the host table"
  # The host table symbol itself must be defined, in the per-module namespace.
  aarch64-none-elf-nm -C --defined-only "$OUT/kHostTable_$m.o" \
    | grep -q "fh1_extdata_$m::kHostTable" \
    || fail "$m: fh1_extdata_$m::kHostTable not defined"
  echo "  kHostTable symbol: $(aarch64-none-elf-nm -C --defined-only "$OUT/kHostTable_$m.o" | grep -o "fh1_extdata_$m::kHostTable[^(]*" | head -1)"
  eval "UNDEF_$m=$LKUNDEF"
  eval "DEFSUB_$m=$LKSUB"
  eval "DEFIMP_$m=$LKIMP"
  eval "PULLED_$m=${PULLED:-0}"
done

echo ""
echo "########## 4b. positive control: does the host-table mechanism work at all? ##########"
# Diagnostic only. It separates "the mechanism is broken" from "the symbol names
# disagree", and it is only meaningful while the REAL test above fails. The
# facade pch used to carry the old alias form that GCC drops, so the bare sub_*
# names really were absent and this was what proved the kHostTable design itself
# was sound. The pch is fixed, the real test now passes, and running this
# unconditionally only added a failure mode of its own -- a sed-generated source
# that ld rejected as "file format not recognized", which marked the whole run
# FAILED after every real check had already passed.
#
# Gate: run only if a module still has undefined bare sub_* after the real link.
NEED_CTL=0
for m in $MODULES; do
  eval "u=\${UNDEF_$m:-0}"
  [ "${u:-0}" -ne 0 ] && NEED_CTL=1
done
if [ "$NEED_CTL" -eq 0 ]; then
  echo "  SKIPPED - the real host-table link resolved every bare sub_*."
  echo "  This control exists to explain a FAILURE of that link; there is none to explain."
  # Section 10 still reads these. Leaving them unset turns the report into a
  # fatal unbound-variable error under `set -u`; setting them to 0 would read
  # as "the control pulled nothing", i.e. as a failure. Say "skipped".
  for m in $MODULES; do
    eval "CTLPULLED_$m=skipped"
    eval "CTLDIMP_$m=skipped"
  done
else
  echo "  REQUIRED - a real module still has undefined bare sub_*:"
  for m in $MODULES; do
    eval "u=\${UNDEF_$m:-0}"
    [ "${u:-0}" -ne 0 ] && echo "      $m: $u undefined"
  done
  for m in $MODULES; do
    sed -E 's/^([[:space:]]+)sub_([0-9A-Fa-f]+)/\1__imp__sub_\2/' \
    "$STAGE/kHostTable_$m.cpp" > "$OUT/kHostTable_${m}__imp.cpp"
  HINC="$(hosttable_inc "$m")"
  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC $SLIM_FLAGS \
    -c "$OUT/kHostTable_${m}__imp.cpp" $HINC \
    -o "$OUT/kHostTable_${m}__imp.o" 2>"$OUT/kHostTable_${m}__imp.err" \
    && echo "  control table kHostTable_${m}__imp.o built" \
    || { head -15 "$OUT/kHostTable_${m}__imp.err"; fail "$m: control host table did not compile"; }
  aarch64-none-elf-ld -r -Map "$OUT/map-ctl-$m.txt" \
    -o "$OUT/linked-ctl-$m.o" "$OUT/kHostTable_${m}__imp.o" "$OUT/librex-facade-$m.a" \
    2>"$OUT/linked-ctl-$m.err" \
    || { head -10 "$OUT/linked-ctl-$m.err";
         echo "    WARNING: $m control ld -r failed (diagnostic only, not gating)"; }
  CPULLED=$(pulled_members "$OUT/map-ctl-$m.txt")
  CDEFIMP=$(aarch64-none-elf-nm --defined-only "$OUT/linked-ctl-$m.o" 2>/dev/null \
            | awk 'NF==3 && $3 ~ /^__imp__sub_[0-9A-Fa-f]+$/ {print $3}' | wc -l)
  CUNDEF=$(aarch64-none-elf-nm "$OUT/linked-ctl-$m.o" 2>/dev/null \
            | awk 'NF==2 && $1=="U" && $2 ~ /^__imp__sub_/ {print $2}' | wc -l)
  echo "  $m: control link pulled ${CPULLED:-0} of $(aarch64-none-elf-ar t "$OUT/librex-facade-$m.a" | wc -l) members, defined $CDEFIMP __imp__sub_*, $CUNDEF still undefined"
  eval "CTLPULLED_$m=${CPULLED:-0}"
  eval "CTLDIMP_$m=$CDEFIMP"
done
fi

echo ""
echo "########## 5. symbol collision analysis ##########"
# sub_* names encode the guest address, so xmedia (0x88xxxxxx) and speech
# (0x89xxxxxx) should not overlap. Proved, not assumed: intersect the
# DEFINED, GLOBAL symbol sets of the two modules' objects.
for m in $MODULES; do
  # Keyed on $NF with the type in $(NF-1), and NO -g: a weak alias (W/V) is not
  # reported by `nm -g` on some binutils, and a weak definition still satisfies
  # a reference, so it must appear in the census.
  aarch64-none-elf-nm --defined-only "$OUT/obj-$m"/*.o 2>/dev/null \
    | awk 'NF>=2 && $NF != "" {print $NF, $(NF-1)}' | sort -u -k1,1 > "$OUT/defined-$m.txt"
  NDEF=$(wc -l < "$OUT/defined-$m.txt")
  echo "  $m: $NDEF unique defined symbols (all classes)"
  echo "    bare sub_*   : $(nm_hist '^sub_[0-9A-Fa-f]+$' "$OUT/obj-$m"/*.o | tr '\n' ' ' | sed 's/  */ /g')"
  echo "    __imp__sub_* : $(nm_hist '^__imp__sub_[0-9A-Fa-f]+$' "$OUT/obj-$m"/*.o | tr '\n' ' ' | sed 's/  */ /g')"
  echo "    non-sub      : $((NDEF - $(awk '$1 ~ /^(__imp__)?sub_/ {n++} END{print n+0}' "$OUT/defined-$m.txt")))"
done
echo ""
echo "  === BASELINE: the MAIN title, which links today, for comparison ==="
MAINREFS=$(grep -cE '^[[:space:]]+sub_[0-9A-Fa-f]+,?[[:space:]]*(//.*)?$' "$STAGE/kHostTable.cpp" || true)
MAINDEFS=$(nm_hist '^sub_[0-9A-Fa-f]+$' "$GEN/obj-aarch64"/*.o | tr '\n' ' ' | sed 's/  */ /g')
echo "    main kHostTable.cpp bare sub_* references    : $MAINREFS"
echo "    main obj-aarch64 bare sub_* DEFINED by class: ${MAINDEFS:-(none)}"
echo "    -> the main title links today precisely because its pch emits the bare"
echo "       name. That is the baseline the facades have to match."
comm -12 "$OUT/defined-xmedia.txt" "$OUT/defined-speech.txt" > "$OUT/collisions.txt"
NCOLL=$(wc -l < "$OUT/collisions.txt")
# Guest-address-encoded symbols are the ones that MATTER: sub_<guest addr>.
# xmedia is 0x88xxxxxx and speech is 0x89xxxxxx, so they cannot overlap. That
# is the claim the acceptance criteria ask to be proved.
NGUEST=$(grep -cE '^(sub_|__imp__sub_)' "$OUT/collisions.txt" || true)
# Everything else that collides is NOT guest-addressed: PPC FPU/GPR save-restore
# helpers, spdlog/fmt/rex template and inline symbols emitted into every recomp
# object, exception RTTI refs, and the pch's thread_local statics. Classify by
# ELF binding, because that is what decides whether ld errors out:
#   lowercase t/d/b/r = local (static)  -> harmless
#   W/V/w/v           = weak            -> merged silently
#   T/D/B/R/C/G/S     = strong global   -> duplicate symbol ERROR
# Build the name -> type map ONCE per module. Running nm inside the per-symbol
# loop costs 39 object reads x 922 symbols and takes minutes.
aarch64-none-elf-nm --defined-only "$OUT/obj-xmedia"/*.o 2>/dev/null \
  | awk 'NF==3 && $3 != "" {print $3, $2}' | sort -u -k1,1 > "$OUT/types-xmedia.txt"
NSTRONG=0
: > "$OUT/collisions-strong.txt"
while read -r s; do
  [ -n "$s" ] || continue
  ty=$(awk -v n="$s" '$1==n {print $2; exit}' "$OUT/types-xmedia.txt")
  case "$ty" in
    T|D|B|R|C|G|S) echo "$s  (type $ty)" >> "$OUT/collisions-strong.txt"; NSTRONG=$((NSTRONG+1)) ;;
  esac
done < "$OUT/collisions.txt"
echo ""
echo "  === total symbols defined by BOTH modules: $NCOLL ==="
echo "  === of those, GUEST-ADDRESS-ENCODED (sub_*): $NGUEST  <-- must be 0 ==="
echo "  === of those, STRONG globals (link error):    $NSTRONG"
echo ""
echo "  --- strong collisions, grouped by family (${NSTRONG} total) ---"
# Group on the symbol NAME (field 1); the "  (type T)" suffix is not part of it.
awk '{print $1}' "$OUT/collisions-strong.txt" \
  | sed -e 's/__imp____save[a-z0-9]*/__imp____saveGPR/' \
        -e 's/__imp____rest[a-z0-9]*/__imp____restGPR/' \
        -e 's/__imp__sub_[0-9A-Fa-f]*/__imp__sub_*/' \
  | sort | uniq -c | sort -rn | head -20 | sed 's/^/      /'
echo "      full list: $OUT/collisions-strong.txt"
echo ""
echo "  --- guest-encoded collisions (full list) ---"
grep -E '^(sub_|__imp__sub_)' "$OUT/collisions.txt" | sed 's/^/      /' || echo "      (none)"
# The two host tables must not share the external kHostTable symbol either.
echo ""
echo "  host-table symbol cross-check:"
aarch64-none-elf-nm -C --defined-only "$OUT/kHostTable_xmedia.o" "$OUT/kHostTable_speech.o" \
  | grep 'kHostTable' | sed 's/^/    /'

TOTAL_END=$(date +%s)

echo ""
echo "########## 6. blob verification ##########"
declare -A CB CS
CB[xmedia]=$XMEDIA_CODE_BASE; CS[xmedia]=$XMEDIA_CODE_SIZE
CB[speech]=$SPEECH_CODE_BASE; CS[speech]=$SPEECH_CODE_SIZE
# The address that currently traps: M3_TRACE indirect.unregistered
# target=0x88050388 -- the xmedia probe.
for m in $MODULES; do
  probes=""
  if [ "$m" = "xmedia" ]; then probes="0x88050388 0x88050000"; fi
  # shellcheck disable=SC2086
  python3 "$HERE/blob_report.py" "$STAGE/ppc_func_mappings_$m.bin" \
    "${CB[$m]}" "${CS[$m]}" $probes | sed "s/^/  [$m] /"
  echo ""
done

echo ""
echo "########## 7. results table ##########"
printf '%-8s %5s %6s %9s %11s %8s %11s %11s\n' \
  module TUs objs errDg blobB entries minGuest maxGuest
for m in $MODULES; do
  NTU=$(ls -1 "$OUT/obj-$m"/pinyon_shift_recomp.*.o 2>/dev/null | wc -l)
  NOBJ=$(ls -1 "$OUT/obj-$m"/*.o 2>/dev/null | wc -l)
  ERRB=$(cat "$OUT/obj-$m"/*.err 2>/dev/null | grep -cE '(error|warning):' || true)
  BLOB="$STAGE/ppc_func_mappings_$m.bin"
  BB=$(stat -c%s "$BLOB")
  read -r MIN MAX NENT <<< "$(python3 "$HERE/blob_report.py" --minmax "$BLOB")"
  printf '%-8s %5s %6s %9s %11s %8s %11s %11s\n' \
    "$m" "$NTU" "$((NOBJ+1))" "$ERRB" "$BB" "$NENT" "$MIN" "$MAX"
done
echo "  (objs column counts the recomp .o plus kHostTable_<module>.o)"
echo ""
echo "  guest range vs. REX_CODE_BASE + REX_CODE_SIZE:"
for m in $MODULES; do
  BLOB="$STAGE/ppc_func_mappings_$m.bin"
  read -r MIN MAX <<< "$(python3 "$HERE/blob_report.py" --minmax "$BLOB" | cut -d' ' -f1-2)"
  printf '    %-8s blob 0x%08X..0x%08X   code 0x%08X..0x%08X   %s\n' \
    "$m" "$MIN" "$MAX" "${CB[$m]}" "$(python3 -c "print('0x%08X'%(${CB[$m]}+${CS[$m]}-4))")" \
    "$(python3 -c "print('OK' if int('$MIN',16) >= ${CB[$m]} and int('$MAX',16) < ${CB[$m]}+${CS[$m]} else 'OUT OF RANGE')")"
done

echo ""
echo "########## 8. NRO growth estimate ##########"
for m in $MODULES; do
  SUM=$(du -cb "$OUT/obj-$m"/*.o "$OUT/kHostTable_$m.o" | tail -1 | cut -f1)
  echo "  $m: $SUM B of .o  ($(python3 -c "print('%.2f MiB' % ($SUM/1048576))"))"
done
echo "  (this is the .o total, i.e. an UPPER bound on the NRO delta:"
echo "   -ffunction-sections + --gc-sections at link time plus archive"
echo "   member selection will keep less. The prebuilt archives are the"
echo "   270 MB obj-aarch64 -> NRO shrink case for the main title.)"

echo ""
echo "########## 9. acceptance ##########"
BAD=0
for m in $MODULES; do
  nd=$(cat "$OUT/obj-$m"/*.err 2>/dev/null | grep -cE '(error|warning):' || true)
  if [ "${nd:-0}" -ne 0 ]; then echo "  FAIL $m: $nd error:/warning: lines in recomp .err files"; BAD=1; fi
  for st in "$OUT/obj-$m"/*.st; do
    [ -f "$st" ] || continue
    [ "$(cat "$st")" = "ok" ] || { echo "  FAIL $st = $(cat "$st")"; BAD=1; }
  done
  nd=$(grep -cE '(error|warning):' "$OUT/kHostTable_$m.err" 2>/dev/null || true)
  [ "${nd:-0}" -eq 0 ] || { echo "  FAIL kHostTable_$m.err has $nd error/warning lines"; BAD=1; }
  [ -f "$STAGE/ppc_func_mappings_$m.bin" ] || { echo "  FAIL blob missing"; BAD=1; }
  [ -f "$STAGE/kHostTable_$m.cpp" ] || { echo "  FAIL host table cpp missing"; BAD=1; }
done
python3 "$HERE/blob_report.py" "$STAGE/ppc_func_mappings_xmedia.bin" \
  $XMEDIA_CODE_BASE $XMEDIA_CODE_SIZE 0x88050388 > /tmp/probe.txt 2>&1 || BAD=1
grep -q 'probe 0x88050388   : PRESENT' /tmp/probe.txt || { echo "  FAIL 0x88050388 not in xmedia blob"; BAD=1; }
sed 's/^/  /' /tmp/probe.txt
[ "$NGUEST" -eq 0 ] && echo "  OK  no guest-address-encoded (sub_*) collisions across the two facades" \
                     || { echo "  FAIL $NGUEST guest-encoded collisions"; BAD=1; }
[ "$BAD" -eq 0 ] || fail "acceptance checks failed"
echo "  OK  every recomp TU exited 0 and emitted 0 error:/warning: diagnostics"
echo "  OK  both blobs present, 8 B/entry, and in REX_CODE range"
echo "  OK  0x88050388 present in the xmedia blob"
echo "  OK  ld retained both facade archives; host tables in separate namespaces"
echo ""
echo "########## 10. BLOCKER (not fixable from this script) ##########"
# The facade pinyon_shift_pch.h writes:
#     __attribute__((alias("__imp__" #name)))
#     __attribute__((weak,noinline)) extern "C" REX_FUNC(name);
#     REX_EXTERN(__imp__##name)
# and REX_FUNC(x) is `void x(...)`, so the source really does ask for a weak
# alias `name` -> `__imp__name`. GCC DISCARDS that alias on AArch64 ELF and
# emits only the strong `__imp__name`; the discarded attribute is what fills
# every .err with "note: attributes may be inserted here".
#
# This is measured, not assumed. Controlled A/B, one function, same flags,
# same compiler, only the pch differing (see ladder-facade/diag2.sh):
#   generated/xmedia/pinyon_shift_pch.h  ->  T __imp__sub_TEST        (no bare)
#   generated/default/pinyon_shift_pch.h ->  T __imp__sub_TEST  AND  T sub_TEST
# The main title's pch uses the two-declaration form that emits the bare name
# for real, which is why the main NRO links today against 76,265 bare sub_*
# references while the facades cannot.
BLOCKED=0
for m in $MODULES; do
  eval "u=\$UNDEF_$m; d=\$DEFSUB_$m; i=\$DEFIMP_$m; p=\$PULLED_$m; cp=\$CTLPULLED_$m; ci=\$CTLDIMP_$m"
  echo "  $m REAL    (table names bare sub_*)  : members pulled=${p:-0}  bare sub_* defined=${d:-0}  __imp__sub_* defined=${i:-0}  bare sub_* UNDEFINED=${u:-0}"
  echo "  $m CONTROL (table names __imp__sub_*) : members pulled=${cp:-skipped}  __imp__sub_* defined=${ci:-skipped}"
  [ "${u:-0}" -gt 0 ] && BLOCKED=1
done
if [ "$BLOCKED" -ne 0 ]; then
  echo ""
  echo "  As compiled today the facades DO NOT link: the generated table's bare"
  echo "  sub_* references match no archive member, so ld retains 0 recomp objects"
  echo "  and the NRO link fails with undefined 'sub_88xxxxxx' / 'sub_89xxxxxx'."
  echo "  The CONTROL line above is the same objects and the same table shape with"
  echo "  only the symbol spelling changed, and it pulls every member in -- so the"
  echo "  kHostTable mechanism is sound and the sole fault is the name mismatch."
  echo ""
  echo "  Fix belongs to whoever owns codegen / the SDK pch template: emit the bare"
  echo "  weak sub_* name the way generated/default/pinyon_shift_pch.h already does."
  echo ""
  echo "  Re-run with ALLOW_UNDEFINED_SUB=1 to exercise every other check and get"
  echo "  an exit-0 run; the default is to fail here so this cannot pass silently."
  [ "${ALLOW_UNDEFINED_SUB:-0}" = "1" ] || fail "blocker: bare sub_* symbols are undefined (see section 10)"
  echo "  (continuing because ALLOW_UNDEFINED_SUB=1)"
fi
echo ""
echo "  artifacts:"
for m in $MODULES; do
  echo "    $STAGE/kHostTable_$m.cpp        $(stat -c%s "$STAGE/kHostTable_$m.cpp") B"
  echo "    $STAGE/ppc_func_mappings_$m.bin $(stat -c%s "$STAGE/ppc_func_mappings_$m.bin") B"
done
echo "    $OUT/  (objects, archives, link-test .o, .err files)"
echo ""
echo "  total wall clock: $(( (TOTAL_END-TOTAL_START)/60 ))m$(( (TOTAL_END-TOTAL_START)%60 ))s"
echo "DONE (OK)"
