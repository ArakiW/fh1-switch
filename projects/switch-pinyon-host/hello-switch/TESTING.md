# hello-switch.nro — Real-Switch HBL Testing Troubleshooting Guide

> Your Switch is hacked with atmosphere + HBL ready. Four common failure
> modes when launching a custom `.nro` from HBL.

## Launch

1. Power off Switch, remove SD card.
2. Insert SD card into PC.
3. Copy `E:\AI\FH1_SWITCH\projects\switch-pinyon-host\hello-switch\build\hello.nro`
   to `<SD>:\hbmenu\hello-switch.nro` (or `<SD>:\switch\hello-switch.nro`).
4. Re-insert SD card, boot Switch into atmosphere, launch HBL.
5. In HBL menu, select `hello-switch.nro` and press A.
6. **Press HOME to exit** (not +; + is reserved for game-start).

## Expected output

Console should display:
```
hello from switch-pinyon-host demo
press HOME to exit (PLUS is reserved for game start)
argv[0] = /hbmenu/hello-switch.nro
```

> Pressing + does not exit (by design). HOME returns to HBL/HOS.

---

## Four failure modes + diagnosis

### 1. HBL doesn't show `hello-switch.nro` in the menu

**Symptom**: HBL menu lists other nros but not hello-switch.

**Diagnosis**:
- Wrong directory. HBL scans both `sdmc:/hbmenu/` and `sdmc:/switch/`.
- File extension not `.nro`.
- SD card write-protected.

**Fix**:
```bash
# PC command: SD card drive letter is e.g. D:, E:, F:
copy E:\AI\FH1_SWITCH\projects\switch-pinyon-host\hello-switch\build\hello.nro D:\hbmenu\hello-switch.nro
# Try both paths if needed:
copy E:\AI\FH1_SWITCH\projects\switch-pinyon-host\hello-switch\build\hello.nro D:\switch\hello-switch.nro
```

### 2. Black screen / instant exit / Switch reboot

**Symptom**: nro selected, black screen for 1-2 seconds, then back to HBL or atmosphere.

**Diagnosis**: 99% the case is **outdated atmosphere**. Our nro is built with devkitPro gcc 15.2.0 + libnx latest, requiring atmosphere >= 1.7.0.

**Fix**: Update atmosphere.
- Download from https://github.com/Atmosphere-NX/Atmosphere/releases
- Extract and overwrite `sdmc:/atmosphere/` and `sdmc:/bootloader/`
- Or run Daybreak from Switch home menu to update CFW in place

### 3. Crash dump generated

**Symptom**: Black screen + 1-2 seconds, back to HBL, AND a new file appears at:
`atmosphere/crash_reports/<title_id>/<timestamp>.dmp`

**Diagnosis**: Crash dump contains thread + register state + call stack.

**Fix**:
1. Copy the latest `.dmp` from `atmosphere/crash_reports/` to PC
2. Send to me; I will run `aarch64-none-elf-addr2line` + `aarch64-none-elf-objdump` on the stack frames
3. 100% of the time this is a libnx link issue:
   - Missing `--no-dynamic-linker` flag
   - Wrong `-L` path order
   - Missing `libdeko3d` link
4. Compare against `build-loop.sh` — three `-L` flags must be exactly as shown

### 4. Black screen with no output, no crash dump

**Diagnosis**: nro file itself is corrupt, or libnx link is missing symbols.

**Fix**:
```bash
# Re-run the build to confirm the nro is fresh
docker run --rm -v 'E:\AI\FH1_SWITCH:/work' \
  -w /work/projects/switch-pinyon-host/hello-switch \
  ac-switch-builder:latest \
  bash /work/projects/switch-pinyon-host/hello-switch/build-loop.sh

# Verify SHA256 matches between source and SD card copy
Get-FileHash 'E:\AI\FH1_SWITCH\projects\switch-pinyon-host\hello-switch\build\hello.nro' -Algorithm SHA256
Get-FileHash '<SD>:\hbmenu\hello-switch.nro' -Algorithm SHA256
```
The two hashes must match exactly.

---

## Success path quick reference

| Symptom | Status |
|---|---|
| "hello from switch-pinyon-host demo" + HOME exits to HBL | ✅ A-path Switch demo PASS complete |
| Console shows output but + button does not exit | ✅ Expected (+ reserved for game-start) |
| Instant black screen on launch | ❌ atmosphere too old, upgrade |
| `crash_reports/*.dmp` file appears | ❌ Send me the dmp, I'll read the stack |
| Launches but no console output, no crash | ❌ devkitPro too old, or nro file is corrupt |

## Information to send back if it fails

Send me:
- Console screenshot (if any text shows up)
- Latest `.dmp` file in `atmosphere/crash_reports/`
- `Eden/user/log/eden_log.txt` (if you tested via Eden)
- `Eden/user/sdmc/atmosphere/bootlog.txt` (if it exists)
- atmosphere version (open hbmenu -> About to see it)
- A description of what you saw on the Switch screen