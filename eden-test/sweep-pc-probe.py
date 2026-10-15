#!/usr/bin/env python3
"""Read the host PC while the guest is doing the unmapped-memory sweep, and say
WHOSE code it is.

Why this is the measurement that settles it.  Everything so far has been inference
from the fault log.  The three candidate sources of the 32-bit reads are:

  A. recompiled guest code inside our NRO      -> PC in the NRO's address range
  B. JIT-compiled guest code in Eden's heap    -> PC in a JIT buffer (no ELF range)
  C. Eden's own HLE / host code                -> PC inside eden-cli.exe's image

A and B are "the guest is doing it".  C is "the host is doing it", and C would
mean every in-tree probe is structurally incapable of seeing it -- which is what
the log pattern (one guest read paired with one write to the same host offset
...FE0, holding an Eden code address) already suggests.

One number decides it: the PC at the moment of a sweep fault.

This script speaks the gdb remote protocol directly (no lldb, whose liblldb.dll is
missing dependencies on this machine), reads the register file, then:
  * classifies the PC against the known ranges,
  * walks the AArch64 x29 frame chain to recover return addresses,
  * walks x30 too, because a leaf frame often has no frame pointer set.
Everything is printed and dumped to JSON; nothing is symbolicated here, because
the NRO is not an ELF and Eden's image is a stripped PE.
"""
import binascii
import json
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gdb_remote import Gdb, REG_NAMES  # noqa: E402

# Guest address the sweep is known to be sitting at when it is not moving fast.
# Eden reports these as 0x100000000 + guest, so guest 0x30030xxx -> 0x130030xxx.
NRO_GUEST = (0x82000000, 0x83620000)   # recompiled main title, as guest vaddrs
JIT_HINT_LOW = 0x0000000100000000     # 64-bit heap: JIT code lands in the 4 GB region
EDEN_EXE = r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\eden-cli.exe"


def exe_image_range(path):
    """[lo, hi) of a PE image, so a PC can be tested against it."""
    try:
        with open(path, "rb") as fh:
            data = fh.read(0x1000)
        if data[:2] != b"MZ":
            return None
        pe = int.from_bytes(data[0x3C:0x40], "little")
        if data[pe:pe + 4] != b"PE\0\0":
            return None
        # Optional header: ImageBase at +0x18 (PE32) / +0x18 (PE32+ is +0x18 too),
        # SizeOfImage at +0x38.
        opt = pe + 4 + 20
        magic = int.from_bytes(data[opt:opt + 2], "little")
        image_base = int.from_bytes(data[opt + 24:opt + 32], "little")
        size_of_image = int.from_bytes(data[opt + 56:opt + 60], "little")
        del magic
        return (image_base, image_base + size_of_image)
    except OSError:
        return None


def classify(pc, eden_range):
    if eden_range and eden_range[0] <= pc < eden_range[1]:
        return "EDEN_IMAGE (host code inside eden-cli.exe)"
    if NRO_GUEST[0] <= pc < NRO_GUEST[1]:
        return "NRO_GUEST (recompiled guest code, main title range)"
    if JIT_HINT_LOW <= pc < (JIT_HINT_LOW + 0x10000000):
        return "LOW_4GB (JIT buffer or a low mapping -- not the NRO)"
    return "UNKNOWN (0x%016x is in no known image range)" % pc


def walk_x29(g, regs, max_frames=64):
    """AArch64 standard frame chain: [x29] = previous FP, [x29+8] = return address."""
    frames = []
    fp = regs.get("x29", 0)
    seen = set()
    for _ in range(max_frames):
        if not fp or fp in seen or fp < 0x1000 or fp > (1 << 47):
            break
        seen.add(fp)
        pair = g.read(fp, 16)
        if len(pair) < 16:
            break
        prev = int.from_bytes(pair[0:8], "little")
        ret = int.from_bytes(pair[8:16], "little")
        if ret:
            frames.append({"fp": f"0x{fp:016x}", "ret": f"0x{ret:016x}",
                           "ret_kind": classify(ret, EDEN)})
        if prev == fp or prev == 0:
            break
        fp = prev
    return frames


def main():
    outdir = Path(sys.argv[1] if len(sys.argv) > 1 else "gdb-out")
    outdir.mkdir(parents=True, exist_ok=True)
    eden_range = exe_image_range(EDEN_EXE)

    rep = {"eden_image_range": None if not eden_range else
           ["0x%016x" % eden_range[0], "0x%016x" % eden_range[1]]}

    g = Gdb(timeout=20.0)
    try:
        g._drain(0.5)
        rep["qSupported"] = g.query("multiprocess+;swbreak+;hwbreak+")[:200]
        rep["stop_reason"] = g.stop_reason()
        regs, nbytes = g.regs_dict()
        rep["reg_bytes"] = nbytes
        pc = regs.get("pc", 0)
        sp = regs.get("sp", 0)
        rep["pc"] = "0x%016x" % pc
        rep["sp"] = "0x%016x" % sp
        rep["lr_x30"] = "0x%016x" % regs.get("x30", 0)
        rep["PC_CLASS"] = classify(pc, eden_range)
        rep["LR_CLASS"] = classify(regs.get("x30", 0), eden_range)
        rep["regs"] = {k: "0x%016x" % v for k, v in regs.items()}
        (outdir / "code.bin").write_bytes(g.read(pc, 512))
        rep["x29_frames"] = walk_x29(g, regs)
        # a raw stack dump too: if x29 is not a real frame pointer, the return
        # addresses are still in there and llvm-nm can sort them out offline
        (outdir / "stack.bin").write_bytes(g.read(sp, 0x80000))
    except Exception as e:  # noqa: BLE001
        rep["error"] = "%s: %s" % (type(e).__name__, e)
    finally:
        g.close()

    (outdir / "gdb.json").write_text(json.dumps(rep, indent=2))
    for k in ("eden_image_range", "stop_reason", "pc", "PC_CLASS",
              "sp", "lr_x30", "LR_CLASS", "reg_bytes", "error"):
        if k in rep:
            print("%-18s %s" % (k, rep[k]))
    print("")
    print("x29 frame chain (%d frames):" % len(rep.get("x29_frames", [])))
    for i, f in enumerate(rep.get("x29_frames", [])[:24]):
        print("  #%-2d ret=%s  %s" % (i, f["ret"], f["ret_kind"]))
    print("")
    print("outdir: %s" % outdir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
