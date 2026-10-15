#!/usr/bin/env python3
"""Boot a traced NRO under Eden, then print the guest's own trace file.

The trace is the only guest-originated channel that survives both emulators
and real hardware, so this is the primary read-out after a run.  Everything
here is read-only apart from the run itself.
"""
import shutil
import subprocess
import sys
import time
from pathlib import Path

EDEN = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo")
SDMC = EDEN / "user" / "sdmc"
GAME = SDMC / "switch" / "fh1"
TRACE = SDMC / "fh1_trace.log"          # sdmc:/fh1_trace.log
EDEN_LOG = EDEN / "user" / "log" / "eden_log.txt"
RUNS = Path(r"E:\AI\FH1_SWITCH\eden-test\runs")


def kill_eden():
    subprocess.run(
        ["powershell", "-NoProfile", "-Command",
         "Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue "
         "| Stop-Process -Force -ErrorAction SilentlyContinue"],
        capture_output=True,
    )
    time.sleep(0.6)


def main() -> int:
    nro_src = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
        r"E:\AI\FH1_SWITCH\out\fh1-trace\fh1-switch.nro")
    timeout = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    tries = int(sys.argv[3]) if len(sys.argv) > 3 else 1

    if not nro_src.is_file():
        print(f"FAIL: no NRO at {nro_src}")
        return 2
    GAME.mkdir(parents=True, exist_ok=True)
    # the guest reads sdmc:/switch/fh1/ppc_func_mappings.bin at boot
    blob = nro_src.parent / "ppc_func_mappings.bin"
    if blob.is_file() and not (GAME / blob.name).is_file():
        shutil.copy2(blob, GAME / blob.name)
    target = GAME / nro_src.name
    if target.resolve() != nro_src.resolve():
        shutil.copy2(nro_src, target)
    print(f"SD card: {target}  ({target.stat().st_size/1048576:.2f} MiB)")
    print(f"        {(GAME/'ppc_func_mappings.bin').stat().st_size} B blob present: "
          f"{(GAME/'ppc_func_mappings.bin').is_file()}")

    RUNS.mkdir(parents=True, exist_ok=True)
    for t in range(1, tries + 1):
        kill_eden()
        if EDEN_LOG.is_file():
            EDEN_LOG.unlink()
        if TRACE.is_file():
            TRACE.unlink()

        stamp = time.strftime("%Y%m%d-%H%M%S")
        out = RUNS / f"traced-{stamp}-{t}"
        out.mkdir(parents=True, exist_ok=True)

        cmd = [
            str(EDEN / "eden-cli.exe"), "-g", str(target),
        ]
        print(f"\n--- try {t}/{tries} (timeout {timeout}s) ---")
        proc = subprocess.Popen(cmd, cwd=str(EDEN),
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        try:
            rc = proc.wait(timeout=timeout)
            verdict = f"EXIT={rc}"
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            verdict = "TIMEOUT (killed = still alive)"

        time.sleep(0.4)
        if EDEN_LOG.is_file():
            shutil.copy2(EDEN_LOG, out / "eden_log.RUN.txt")
        n = 0
        if TRACE.is_file():
            shutil.copy2(TRACE, out / "fh1_trace.log")
            n = len(TRACE.read_text(errors="replace").splitlines())

        unmapped = 0
        lg = out / "eden_log.RUN.txt"
        if lg.is_file():
            unmapped = lg.read_text(errors="replace").count("Unmapped")

        print(f"verdict={verdict}  trace_lines={n}  unmapped_reads={unmapped}")
        print("---- guest trace: sdmc:/fh1_trace.log ----")
        if n:
            print(TRACE.read_text(errors="replace").rstrip())
        else:
            print("(no trace file -- the guest never got as far as opening it)")
        print(f"\noutdir: {out}")

    kill_eden()
    return 0


if __name__ == "__main__":
    sys.exit(main())
