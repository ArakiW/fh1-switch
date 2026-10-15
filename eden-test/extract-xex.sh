#!/bin/sh
# extract-xex.sh -- pull default.xex out of the FH1 DVD ISO.
#
# 7-Zip on the host reports "Headers Error" and truncates the XEX to 16384
# bytes, but the XEX's own header says security_offset = 0x7000, i.e. the real
# file is at least ~0x7000 bytes. So the host extractor is not trustworthy here;
# this tries libarchive/7-Zip/xorriso inside WSL instead, which handle the
# UDF+ISO9660 hybrid that a redump produces.
set -u
ISO="/mnt/e/AI/FH1_SWITCH/tools/fh1_eu_iso/Forza Horizon (Europe) (En,Fr,De,Es,It,Nl).iso"
OUT="/mnt/e/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/switch/fh1"
mkdir -p "$OUT"

echo "=== iso present? ==="
ls -l "$ISO" || { echo "ISO NOT FOUND"; exit 1; }

echo ""
echo "=== first bytes of the ISO (identify the filesystem type) ==="
head -c 32768 "$ISO" | od -A d -t x1 | head -3
echo "  --- strings in the first 32 KiB ---"
head -c 32768 "$ISO" | strings 2>/dev/null | head -12

echo ""
echo "=== available extractors ==="
for t in 7z 7za 7zr bsdtar xorriso isoinfo; do
  if command -v "$t" >/dev/null 2>&1; then echo "  $t: $(command -v $t)"; else echo "  $t: no"; fi
done

echo ""
echo "=== try each extractor for default.xex ==="
for t in 7z 7za 7zr bsdtar; do
  command -v "$t" >/dev/null 2>&1 || continue
  echo "--- $t ---"
  rm -f "$OUT/default.XEX"
  case "$t" in
    bsdtar) $t -x -f "$ISO" -C "$OUT" default.xex 2>&1 | head -3 ;;
    *)      $t e -y -o"$OUT" "$ISO" 'default.XEX' 2>&1 | tail -3 ;;
  esac
  for f in "$OUT/default.XEX" "$OUT/default.xex"; do
    if [ -f "$f" ]; then
      sz=$(stat -c%s "$f")
      echo "  extracted: $f  $sz bytes"
      if [ "$sz" -gt 28500 ]; then
        echo "  >>> size is consistent with security_offset=0x7000; keeping it"
        printf '  magic: '; head -c4 "$f" | od -A n -t c | tr -d '\n'; echo
        printf '  security_offset (0x10): '; od -A n -t x4 -j16 -N4 "$f" | tr -s ' '
        echo "  OK"
        exit 0
      else
        echo "  >>> still truncated, trying next extractor"
      fi
    fi
  done
done
echo "ALL EXTRACTORS FAILED"
exit 1
