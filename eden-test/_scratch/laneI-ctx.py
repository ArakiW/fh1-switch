import re, sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
F = GEN / "pinyon_shift_recomp.0.cpp"
t = F.read_text(encoding="utf-8", errors="replace")

print("=== where does a context/ctx object come from? ===")
for m in list(re.finditer(r"#include\s*[<\"]([^>\"]+)[>\"]", t))[:15]:
    print("  include", m.group(1))

print("\n=== sample emitted statements (POSITIVE CONTROL that we read real code) ===")
for m in list(re.finditer(r"^.*ctx\.r\d+\.s64 = .*$", t, re.M))[:8]:
    print("   ", m.group(0).strip()[:100])

print("\n=== any assignment producing a value > 2^32 as a literal? ===")
big = re.findall(r"ctx\.\w+\.(?:s64|u64) = (-?\d{10,});", t)
bigi = [int(x) for x in big]
print("  literals with >=10 digits:", len(bigi))
print("  any with bit_length>32:", sum(1 for v in bigi if abs(v).bit_length() > 32))
print("  max bit_length:", max((abs(v).bit_length() for v in bigi), default=0))
for v in sorted(set(bigi), key=lambda x: -abs(x))[:8]:
    print("      %d  (0x%X, bits=%d)" % (v, v & 0xFFFFFFFFFFFFFFFF, abs(v).bit_length()))

print("\n=== DEFINE_REX_FUNC count (control) ===")
print("  ", len(re.findall(r"DEFINE_REX_FUNC\(", t)))