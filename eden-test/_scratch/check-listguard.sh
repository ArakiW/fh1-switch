#!/bin/bash
# Check the UNINITIALISED-LIST GUARD patch in recomp.32.cpp, and print the addresses it
# reasoning depends on -- DERIVED FROM THE FILE, never hand-converted.
#
# The hand conversion is not hypothetical: in one session 28220 was converted to hex
# three times (0x6E6C, 0x6E5C, then 0x6E3C) and the `lis` base was additionally off by
# 0x10000 (it is 0x83280000, from `lis r11,-31959`, NOT 0x83290000).  Four chances to be
# wrong, so the addresses are read out of the source and printed by the script.
set -u
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
GEN=/work/.local/pinyon-shift/.local/generated/default
# The INC block interpolates $SDK, $GEN and $DEVKITPRO, and `set -u` turns a missing one
# into "SDK: unbound variable" -- which is what happened on the first run of this check.
SDK=/work/.local/pinyon-shift/.local/rexglue
BUILD=/work/.local/pinyon-shift/.local/generated/build-all-noprobe.sh
SRC="$GEN/pinyon_shift_recomp.32.cpp"
TMP=/tmp/guard-check
rm -rf "$TMP"; mkdir -p "$TMP"

echo "=== 1. derive the addresses from the source ==="
python3 - "$SRC" <<'PY'
import re, sys
txt = open(sys.argv[1], encoding='utf-8', errors='replace').read()
m = re.search(r"^DEFINE_REX_FUNC\(sub_82A7C890\) \{", txt, re.M)
if not m:
    print("  FAIL: sub_82A7C890 not found"); raise SystemExit(1)
nxt = re.search(r"^DEFINE_REX_FUNC\(", txt[m.end():], re.M)
body = txt[m.end(): m.end() + (nxt.start() if nxt else len(txt))]

# The `lis` base: ctx.rX.s64 = <negative literal>  ->  u32 = 2^32 + literal
lits = [int(v) for v in re.findall(r"ctx\.r\d+\.s64 = (-\d+);", body)]
if not lits:
    print("  FAIL: no negative lis literal in the body"); raise SystemExit(1)
base = (lits[0] + (1 << 32)) & 0xFFFFFFFF
offs = [int(o) for o in re.findall(r"ctx\.r\d+\.s64 = ctx\.r\d+\.s64 \+ (\d+);", body)]
print("  lis literal  : %d  ->  base 0x%08X" % (lits[0], base))
for o in sorted(set(offs)):
    print("  addi +%-6d -> guest 0x%08X   (head/sentinel if it is the one loaded with lwz)" % (o, base + o))
# The offset that is also the argument of a lwz off the base is the list head.
lwz = [int(o) for o in re.findall(r"REX_LOAD_U32\(ctx\.r\d+\.u32 \+ (\d+)\);", body)]
for o in sorted(set(lwz)):
    print("  lwz  +%-6d -> guest 0x%08X   <== the value the loop tests" % (o, base + o))
print()
print("  EXPECTED: base 0x83290000, critsec 0x83296E20, head 0x83296E3C")
ok = (base == 0x83290000) and (base + 28220 in [base + o for o in offs]) and (base + 28192 in [base + o for o in offs])
print("  CONTROL: %s" % ("OK" if ok else "FAILED -- the derivation does not match the stated addresses"))
if not ok:
    raise SystemExit(1)
PY
[ $? -eq 0 ] || exit 1

echo ""
echo "=== 2. the guard must be present and syntactically sane ==="
if grep -q 'if (ctx.cr6.eq || ctx.r11.u32 == 0u) goto loc_82A7C8E8;' "$SRC"; then
  echo "  guard present: ok"
else
  echo "  FAIL: guard not found"; exit 1
fi
# A stray '#' where a comment was intended is exactly the mistake made while writing this
# patch, so it gets its own check rather than being left to the compiler's mood.
if grep -n '^[[:space:]]*#[^i]' "$SRC" | grep -v '^[0-9]*:#' | head -3 | grep -q .; then
  echo "  FAIL: a stray preprocessor directive is in the patched region"
  grep -n '^[[:space:]]*#[^i]' "$SRC" | grep -v '^[0-9]*:#' | head -3 | sed 's/^/      /'
  exit 1
fi
echo "  no stray directives: ok"

echo ""
echo "=== 3. compile that one TU with the probe-free flags ==="
# Flags lifted from the build variant that produced the current card NRO, so the check
# compiles the same way the real build will.
if [ ! -f "$BUILD" ]; then echo "FAIL: $BUILD missing -- run build-noprobe.sh first"; exit 1; fi
# build-all-aarch64.sh's INC ends on "-I$SDK/thirdparty/inja/include"", NOT on libavutil"
# (that one is link-trace.sh's SDK_INC).  Using the wrong anchor made sed run to EOF and
# handed the entire rest of the build script to g++ as arguments.
INC=$(sed -n '/^INC="/,/^ -I.*include"$/p' "$BUILD" | sed '1s/^INC="//; $s/"[[:space:]]*$//; s/[[:space:]]*\\$//' | tr '\n' ' ')
WORDS=$(printf '%s' "$INC" | wc -w)
echo "  INC words: $WORDS"
[ "$WORDS" -le 60 ] || { echo "  FAIL: sed range ran past the INC block"; exit 1; }
eval "set -- $INC"
cd "$GEN" || exit 1
if aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC -c "$SRC" "$@" -o "$TMP/one.o" 2>"$TMP/one.err"; then
  echo "  OK  $(stat -c%s "$TMP/one.o") B   stderr=$(wc -c < "$TMP/one.err") B"
  if [ -s "$TMP/one.err" ]; then head -6 "$TMP/one.err" | sed 's/^/    /'; fi
else
  echo "  FAILED"; grep -m10 'error:' "$TMP/one.err" | sed 's/^/    /'; exit 1
fi

echo ""
echo "GUARD PATCH CHECK PASS"
