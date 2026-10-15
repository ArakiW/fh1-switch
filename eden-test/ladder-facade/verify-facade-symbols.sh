#!/bin/bash
# Independent verification of the facade recompile artifacts produced by
# eden-test/ladder-facade/build-facades.sh.
#
# Question being answered: do the facade recomp objects actually define the bare
# `sub_*` symbols that stage/kHostTable_<module>.cpp references, so that a normal
# NRO link will resolve them?
#
# Why this needed its own check: the codegen PCH defines each function twice
# (pinyon_shift_pch.h:74-77, non-Apple branch):
#     __attribute__((alias("__imp__" #name)))                 <- sub_* is an ALIAS
#     __attribute__((weak, noinline)) extern "C" REX_FUNC(name);
#     REX_EXTERN(__imp__##name)                                <- __imp__* is the real body
# A census that only counts strong/global symbols (nm's T/D/B classes) reports
# "0 sub_*" and wrongly concludes the host table cannot link. `sub_*` shows up as
# a WEAK symbol (nm class W/V), so the census has to count those too.
set -u
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

FAC=/work/out/fh1-facade
STAGE=/work/projects/nro-slimming/stage

for m in xmedia speech; do
  A="$FAC/librex-facade-$m.a"
  T="$STAGE/kHostTable_$m.cpp"
  B="$STAGE/ppc_func_mappings_$m.bin"
  echo "########## $m ##########"
  if [ ! -f "$A" ]; then echo "  MISSING archive $A"; continue; fi
  if [ ! -f "$T" ]; then echo "  MISSING host table $T"; continue; fi

  echo "  archive: $(stat -c%s "$A") B   table: $(stat -c%s "$T") B   blob: $(stat -c%s "$B") B"

  # How many symbols does the archive define, by class?
  aarch64-none-elf-nm --defined-only "$A" 2>/dev/null | awk '{print $2}' | sort | uniq -c \
    | while read -r n cls; do printf '    defined class %-3s %8d\n' "$cls" "$n"; done

  BARE_DEF=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null | awk '$2 ~ /^[WV]$/ && $3 ~ /^sub_[0-9A-Fa-f]+$/ {print $3}' | sort -u | wc -l)
  IMP_DEF=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null | awk '$2 ~ /^[TDBRWV]$/ && $3 ~ /^__imp__sub_[0-9A-Fa-f]+$/ {print $3}' | sort -u | wc -l)
  BARE_REF=$(grep -cE '^\s+sub_[0-9A-Fa-f]+,' "$T" || true)
  echo "    defined bare sub_*      : $BARE_DEF"
  echo "    defined __imp__sub_*    : $IMP_DEF"
  echo "    referenced by host table: $BARE_REF"

  if [ "$BARE_DEF" -eq 0 ]; then
    echo "    VERDICT: NO bare sub_* defined -> host table CANNOT link"
  elif [ "$BARE_DEF" -lt "$BARE_REF" ]; then
    echo "    VERDICT: PARTIAL - $((BARE_REF - BARE_DEF)) referenced symbols have no definition"
  else
    echo "    VERDICT: OK - every referenced bare sub_* is defined"
  fi
  echo ""
done

echo "########## real link test: host table + archive ##########"
# The decisive test. Extract nothing; just ask ld to resolve the host table's
# references against the archive and report what is still undefined.
for m in xmedia speech; do
  A="$FAC/librex-facade-$m.a"
  T="$STAGE/kHostTable_$m.cpp"
  [ -f "$A" ] && [ -f "$T" ] || continue
  rm -f /tmp/lt_$m.err
  aarch64-none-elf-g++ -c -o /tmp/kt_$m.o "$T" \
      -I"$(dirname "$T")" -std=gnu++23 -O0 -w 2>/tmp/lt_$m.err
  echo "  [$m] host table compile rc=$?  err_bytes=$(stat -c%s /tmp/lt_$m.err)"
  head -5 /tmp/lt_$m.err | sed 's/^/      /'
  if [ -f /tmp/kt_$m.o ]; then
    aarch64-none-elf-ld -r -o /tmp/lt_$m.merged.o /tmp/kt_$m.o "$A" 2>/tmp/ltl_$m.err
    LEFT=$(grep -c 'undefined reference' /tmp/ltl_$m.err || true)
    echo "  [$m] ld -r merged rc=$?  undefined_references=$LEFT"
    grep 'undefined reference' /tmp/ltl_$m.err | head -5 | sed 's/^/      /'
  fi
  echo ""
done
echo "DONE"
