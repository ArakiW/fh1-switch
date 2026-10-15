#!/usr/bin/env python3
"""Minimal GDB remote-protocol client for Eden's gdbstub.

No gdb or working lldb exists on this machine, and the protocol is small
enough to speak directly. Packet form is  $<payload>#<2-hex-csum>, and the
stub ACKs with '+'.

What we want out of a guest that faulted and is now spinning: the register
file, the stack, and enough memory around the program counter to disassemble.
Addresses are written out verbatim for offline symbolication against the
pre-elf2nro ELF with llvm-nm / llvm-objdump.
"""
import binascii
import json
import socket
import sys
import time
from pathlib import Path

HOST, PORT = "127.0.0.1", 6543

# AArch64 gdb register file: x0..x30, sp, pc, cpsr (8 bytes each).
REG_NAMES = [f"x{i}" for i in range(31)] + ["sp", "pc", "cpsr"]


class Gdb:
    def __init__(self, host=HOST, port=PORT, timeout=10.0):
        self.s = socket.create_connection((host, port), timeout=timeout)
        self.s.settimeout(timeout)
        self.buf = b""

    def close(self):
        try:
            self.s.close()
        except OSError:
            pass

    def _recv(self, want):
        while len(self.buf) < want:
            chunk = self.s.recv(65536)
            if not chunk:
                raise ConnectionError("stub closed the connection")
            self.buf += chunk
        out, self.buf = self.buf[:want], self.buf[want:]
        return out

    def _drain(self, seconds=0.3):
        """Read whatever is already pending, KEEPING it in self.buf.

        Never discard here: the stub can answer a packet faster than the
        round-trip below expects, and throwing those bytes away makes every
        packet look like it timed out.
        """
        self.s.settimeout(seconds)
        try:
            while True:
                chunk = self.s.recv(65536)
                if not chunk:
                    break
                self.buf += chunk
        except (socket.timeout, TimeoutError):
            pass
        except OSError:
            pass
        finally:
            self.s.settimeout(10.0)

    def send(self, payload: str) -> str:
        body = payload.encode()
        csum = sum(body) & 0xFF
        pkt = b"$" + body + b"#" + b"%02x" % csum
        self.s.sendall(pkt)

        # reply: optional '+' ack, then $<data>#cc.  Anything that is not
        # '$' (and not a NUL, which some stubs use as an empty reply) is
        # skipped rather than treated as data.
        deadline = time.time() + 8.0
        while time.time() < deadline:
            try:
                b = self._recv(1)
            except socket.timeout:
                continue
            if b == b"$":
                break
            if b == b"-":
                raise RuntimeError(f"stub rejected packet {payload!r}")
            if b == b"\x03":
                raise InterruptedError("stub sent Ctrl-C")
        else:
            raise TimeoutError(f"no reply to {payload!r}")

        data = b""
        while True:
            c = self._recv(1)
            if c == b"#":
                self._recv(2)
                break
            data += c
        self.s.sendall(b"+")
        return data.decode(errors="replace")

    # --- typed helpers ---------------------------------------------------
    def query(self, feature: str) -> str:
        return self.send("qSupported:" + feature)

    def stop_reason(self) -> str:
        return self.send("?")

    def regs_hex(self) -> str:
        return self.send("g")

    def read(self, addr: int, length: int) -> bytes:
        out = b""
        # some stubs cap a single read; chunk defensively
        while len(out) < length:
            n = min(0x400, length - len(out))
            r = self.send("m%x,%x" % (addr + len(out), n))
            if not r or r.startswith("E"):
                break
            try:
                chunk = binascii.unhexlify(r)
            except binascii.Error:
                break
            if not chunk:
                break
            out += chunk
        return out

    def regs_dict(self) -> dict:
        h = self.regs_hex()
        nbytes = len(h) // 2
        vals = [
            int.from_bytes(binascii.unhexlify(h[i * 16:(i + 1) * 16]), "little")
            for i in range(nbytes // 8)
        ]
        return dict(zip(REG_NAMES, vals)), nbytes


def main() -> int:
    outdir = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(".")
    outdir.mkdir(parents=True, exist_ok=True)

    g = Gdb()
    report = {}
    try:
        g._drain(0.5)
        report["qSupported"] = g.query("multiprocess+;swbreak+;hwbreak+")
        report["stop_reason"] = g.stop_reason()

        regs, nbytes = g.regs_dict()
        report["reg_bytes"] = nbytes
        report["regs"] = {k: f"0x{v:016x}" for k, v in regs.items()}

        pc = regs.get("pc", 0)
        sp = regs.get("sp", 0)

        # 512 bytes of code around the pc, and 256 KB of stack
        code = g.read(pc, 512)
        stack = g.read(sp, 0x40000)

        (outdir / "code.bin").write_bytes(code)
        (outdir / "stack.bin").write_bytes(stack)
        report["pc"] = f"0x{pc:016x}"
        report["sp"] = f"0x{sp:016x}"
        report["code_len"] = len(code)
        report["stack_len"] = len(stack)

        # 8-byte words on the stack that look like they could be in .text
        cands = []
        for i in range(0, len(stack) - 7, 8):
            v = int.from_bytes(stack[i:i + 8], "little")
            if v and 0x1000 <= v < (1 << 40):
                cands.append({"slot": i, "sp_off": sp + i, "value": f"0x{v:016x}"})
        report["stack_ptr_candidates"] = cands[:256]

        report["detach"] = g.send("D")
    except Exception as e:  # noqa: BLE001 - diagnostics tool, report whatever
        report["error"] = f"{type(e).__name__}: {e}"
    finally:
        g.close()

    (outdir / "gdb.json").write_text(json.dumps(report, indent=2))
    print(json.dumps({k: v for k, v in report.items() if k != "stack_ptr_candidates"},
                     indent=2)[:4000])
    n = len(report.get("stack_ptr_candidates", []))
    print(f"\nstack pointer-like values: {n} (written to gdb.json)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
