import re, sys
from pathlib import Path
GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
DEF   = re.compile(r"^DEFINE_REX_FUNC\((\w+)")
LIS   = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
DERIV = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
MV    = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
CALL  = re.compile(r"__imp__(\w+)\(")
STORE = re.compile(r"REX_STORE_U(?:32|64)\(|memory::store\w*\(")

def split_functions(path):
    out, name, body = [], None, []
    for line in path.read_text(errors="replace").splitlines():
        m = DEF.match(line)
        if m:
            if name: out.append((name, body))
            name, body = m.group(1), []
        elif name is not None: body.append(line)
    if name: out.append((name, body))
    return out

def scan(page, lis_value):
    """FIXED: seed the propagation map with the lis base (the original script never did)."""
    tv = lis_value & 0xFFFFFFFF
    page_fns, set_fns, store_fns, self_hit, self_seen = [], [], [], False, False
    for path in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
        for name, body in split_functions(path):
            text = "\n".join(body)
            seeded = {m.group(1) for m in LIS.finditer(text) if int(m.group(2)) & 0xFFFFFFFF == tv}
            if not seeded:
                continue
            if name == "sub_82A7A280" and tv == 0x83310000: self_seen = True
            der = {r: tv for r in seeded}                      # <-- THE FIX
            for m in DERIV.finditer(text):
                if m.group(2) in der:
                    der[m.group(1)] = (der[m.group(2)] + int(m.group(3))) & 0xFFFFFFFF
            for m in MV.finditer(text):
                if m.group(2) in der: der[m.group(1)] = der[m.group(2)]
            touched = sorted({a for a in der.values() if (a & 0xFFFF0000) == page})
            if not touched: continue
            page_fns.append((name, touched))
            calls = {m.group(1) for m in CALL.finditer(text)}
            sig = sorted(c for c in calls if ("SetEvent" in c or "Signal" in c or "Pulse" in c or "ReleaseSemaphore" in c))
            if sig: set_fns.append((name, touched, sig))
            if STORE.search(text): store_fns.append((name, touched))
            if name == "sub_82A7A280" and 0x833165E0 in touched: self_hit = True
    return page_fns, set_fns, store_fns, self_seen, self_hit

def lis_for(page):
    imm = (page >> 16) & 0xFFFF
    return (imm - 0x10000 if imm & 0x8000 else imm) * 0x10000

def main():
    # SELF-CHECK 1 POSITIVE: the known real setter path must be found.
    pf, sf, stf, seen, hit = scan(0x83310000, -2093940736)
    if not (seen and hit and any(0x833165A0 in t for _, t, _ in sf)):
        print(f"SELF-TEST FAIL(positive): seen={seen} addr_hit={hit} setfns={len(sf)}"); return 2
    print(f"SELF-TEST OK(positive): sub_82A7A280 -> 0x833165E0 found; {len(pf)} fns touch 0x83310000, {len(sf)} signal")
    # SELF-CHECK 2 NEGATIVE: deliberately corrupted page must be REJECTED.
    # NEGATIVE CONTROL: a page the guest demonstrably never materialises must yield
    # ZERO hits. Proves the checker is capable of returning "none" (not hardcoded).
    nopf, _, _, _, _ = scan(0x8FFF0000, lis_for(0x8FFF0000))
    if nopf:
        print(f"SELF-TEST FAIL(negative): impossible page 0x8FFF0000 matched {len(nopf)} fns"); return 2
    print(f"SELF-TEST OK(negative): impossible page 0x8FFF0000 -> 0 fns (checker CAN return none)")

    for target, label in ((0x832C6940,"HYPOTHESIS"), (0x83296940,"attested"), (0x833165A0,"attested")):
        page = target & 0xFFFF0000
        pf, sf, stf, _, _ = scan(page, lis_for(page))
        near = [f for f in pf if any(abs((a & 0xFFF) - (target & 0xFFF)) <= 16 for a in f[1])]
        print(f"\n=== 0x{target:08X} ({label}) page 0x{page:08X} ===")
        print(f"  fns materialising page        : {len(pf)}")
        print(f"  ...AND calling set/signal     : {len(sf)}")
        print(f"  ...AND doing a raw store      : {len(stf)}")
        print(f"  ...reaching within 16B of tgt : {len(near)}")
        for n,t,s in sf[:8]: print(f"     SIGNAL {n} {[hex(a) for a in t]} {s}")
    return 0
sys.exit(main())



