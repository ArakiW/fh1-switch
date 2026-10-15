set -u
GUEST_OBJ=/work/.local/pinyon-shift/.local/generated/obj-aarch64
  CTL_OBJ="$GUEST_OBJ/pinyon_shift_recomp.0.o"
  NM=""
  for t in llvm-nm aarch64-none-elf-nm nm; do
    if command -v "$t" >/dev/null 2>&1 && [ "$("$t" -C "$CTL_OBJ" 2>/dev/null | wc -l)" -gt 1 ]; then
      NM="$t"
      break
    fi
  done
  if [ -z "$NM" ]; then
    echo "  no usable nm on PATH"
    exit 1
  fi
  echo "  nm in use          : $NM"
  tot=0; withCount=0; withPc=0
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
  ctl=$("$NM" -C "$CTL_OBJ" 2>/dev/null | grep -c 'sub_')
  echo "  control sub_* in .o0: $ctl"
  if [ "$tot" -eq 0 ] || [ "$ctl" -eq 0 ]; then
    echo "  CHECKER BROKEN"
  elif [ "$withCount" -ne "$tot" ] || [ "$withPc" -ne "$tot" ]; then
    echo "  FAIL: some guest objects are not instrumented"
  else
    echo "  OK  all $tot guest objects carry both hooks"
  fi
  echo "  and the STRPROBE reference, on the one TU that was touched:"
  "$NM" -C "$GUEST_OBJ/pinyon_shift_recomp.15.o" 2>/dev/null | grep -i 'fh1_str_probe' | sed 's/^/    /' || echo "    (none)"