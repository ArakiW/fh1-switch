import collections
from capstone import *

P = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
d = open(P, "rb").read()
DELTA = 0x82000000
CODE_LO, CODE_HI = 0x3E0000, 0x3E0000 + 0xE0F59C

TARGETS = {0x832E6404: "waited semaphore slot",
           0x832E6450: "init object (r3 passed to the 4 init calls)"}
CONTROL = 0x82C01E88     # a known bl target: proves the scanner sees real references

md = Cs(CS_ARCH_PPC, CS_MODE_32 | CS_MODE_BIG_ENDIAN)
md.skipdata = True

def s32(v): return v - (1 << 32) if v & 0x80000000 else v

refs = collections.defaultdict(list)     # target -> [(addr, mnemonic, op)]
bls = collections.Counter()
reg = {}                                  # reg -> value
win = 64

def val(r):
    return reg.get(r)

for ins in md.disasm(d[CODE_LO:CODE_HI], CODE_LO + DELTA):
    m, o = ins.mnemonic, ins.op_str
    parts = [x.strip() for x in o.split(",")]
    if m in (".byte",):
        continue

    # function boundary: after a return, drop everything
    if m in ("blr", "bctrl"):
        reg.clear()

    if m == "bl":
        t = o.split(",")[-1].strip()
        if t.startswith("0x"):
            try:
                bls[int(t, 16)] += 1
            except ValueError:
                pass
        # Do NOT clear the whole map here.  r11 in particular is set up by a
        # `lis` BEFORE a call and reused by an `addi` AFTER it (sub_8255AE80 does
        # exactly that), so clearing on every bl loses precisely the addresses
        # we are hunting.  Only r0 is unconditionally clobbered by a call.
        reg.pop(0, None)
        continue

    # track the stack pointer so stw off(r1) cannot alias a data address
    if m == "stwu" and len(parts) == 2 and parts[1].startswith("r"):
        try:
            base = int(parts[1].lstrip("r")); imm = int(parts[2].split("(")[0], 0)
            if base == 1 and val(1) is not None:
                reg[1] = (val(1) + imm) & 0xFFFFFFFF
        except Exception:
            reg.pop(1, None)
        continue

    if m in ("addi", "addis", "ori", "oris") and len(parts) >= 3:
        try:
            r = int(parts[0].lstrip("r"))
            b = int(parts[1].lstrip("r"))
            imm = int(parts[2].split("(")[0], 0)
        except ValueError:
            continue
        bv = val(b)
        if m == "lis":
            # `lis rD, SIMM` -- the immediate is in parts[1], NOT a base register.
            # Parsing it as a register raised ValueError and silently dropped
            # every `lis`, which is why nothing downstream was ever tracked.
            try:
                r = int(parts[0].lstrip("r"))
                imm = int(parts[1], 0)
            except (ValueError, IndexError):
                continue
            reg[r] = (s32(imm & 0xFFFF) << 16) & 0xFFFFFFFF
            for t in list(TARGETS) + [CONTROL]:
                if reg[r] == t and r not in (0, 1):
                    refs[t].append((ins.address, m, o))
            continue
        elif bv is None:
            reg.pop(r, None)
        elif m == "addi":
            reg[r] = (bv + imm) & 0xFFFFFFFF
        elif m == "addis":
            reg[r] = (bv + (imm << 16)) & 0xFFFFFFFF
        elif m == "ori":
            reg[r] = (bv | imm) & 0xFFFFFFFF
        else:
            reg[r] = (bv | (imm << 16)) & 0xFFFFFFFF
        # a materialised address is itself a reference
        for t in list(TARGETS) + [CONTROL]:
            if reg.get(r) == t and r not in (0, 1):
                refs[t].append((ins.address, m, o))
        continue

    # loads and stores off a tracked register
    if m.startswith("st") or m.startswith("lw"):
        if len(parts) >= 2 and parts[1].startswith("r"):
            try:
                b = int(parts[1].lstrip("r"))
            except ValueError:
                continue
            bv = val(b)
            if bv is None:
                continue
            for t in list(TARGETS) + [CONTROL]:
                if bv == t and b not in (0, 1):
                    refs[t].append((ins.address, m, o))
            continue

    # any other instruction that clobbers a tracked register kills it
    if len(parts) >= 1 and parts[0].startswith("r"):
        try:
            reg.pop(int(parts[0].lstrip("r")), None)
        except ValueError:
            pass

print("POSITIVE CONTROL: sub_82C01E88 reached via bl %d time(s)" % bls[CONTROL])
print()
for t in list(TARGETS) + [CONTROL]:
    lst = refs[t]
    name = TARGETS.get(t, "CONTROL (known bl target)")
    print("=== %08X  %s : %d reference(s)" % (t, name, len(lst)))
    seen = set()
    for a, m, o in lst:
        k = (m, o)
        if k in seen:
            continue
        seen.add(k)
        print("   %08X  %-9s %s" % (a, m, o))
        if len(seen) > 18:
            print("   ..."); break
    print()