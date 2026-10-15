# Rebuild the 233 guest TUs so the REX_LOAD_U32 sweep probe reaches them.
#
# Why this is the only remaining route
# -----------------------------------
# The sweep performs ~110,000 unmapped reads per run. A probe placed in
# rexglue's Memory::AccessViolationCallback sees NONE of them -- verified: that
# callback's own REXSYS_ERROR line ("Unhandled guest access violation") appears
# 0 times in the trace log, so the callback is never entered. The reason is that
# REX_LOAD_U32 is a bare HOST dereference:
#     __builtin_bswap32(*(volatile u32*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))
# When the host page is not mapped that is a hardware fault on the host side,
# caught by the emulator, not a guest access routed through the SDK. The only
# code in the NRO that sees the address is the dereference itself, which lives in
# pinyon_shift_pch.h and therefore in all 233 recompiled guest TUs.
#
# The probe
# ---------
# pinyon_shift_pch.h: REX_LOAD_U32 now calls FH1_SWEEP(x) first, which is a
# two-instruction window test:
#     if (addr >= 0x30000000 && addr < 0x31000000) fh1_sweep_probe(addr);
# The host backs 0x30000000-0x30025FFF, so everything above that inside the
# window is unbacked by construction. 1 MiB of headroom past the observed climb
# start. Outside the window the branch is not taken and the expression reduces to
# the original one, so with FH1_CALL_CENSUS=0 this is a no-op.
#
# fh1_sweep_probe lives in the main TU, counts every hit, prints the first 32 and
# then every 2,000th (the walk is tens of thousands of reads and an unthrottled
# probe would flood the log being read), and tallies per-function in 8 rotating
# slots. The function name comes from a thread_local set by fh1_pc_sample, which
# the DEFINE_REX_FUNC forwarder already calls on every entry with the compile-time
# name -- no extra call added to the hot path.
$ErrorActionPreference = 'Continue'

$Root = 'E:\AI\FH1_SWITCH'
$obj  = Join-Path $Root '.local\pinyon-shift\.local\generated\obj-aarch64'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$bak  = Join-Path $Root ("out\obj-aarch64.backup-" + $stamp)

Write-Output '=== back up obj-aarch64 (no git in this workspace) ==='
$ob = @(Get-ChildItem -LiteralPath $obj -Filter '*.o' -Force -ErrorAction SilentlyContinue)
Write-Output ("  {0} objects, {1:N1} MB" -f $ob.Count, (($ob|Measure-Object Length -Sum).Sum/1MB))
New-Item -ItemType Directory -Force -Path $bak | Out-Null
# -Path, not -LiteralPath: -LiteralPath does NOT expand the *.o wildcard, and a
# zero-object "backup" would look like a success while guaranteeing data loss.
Copy-Item -Path (Join-Path $obj '*.o') -Destination $bak -Force
$bb = @(Get-ChildItem -LiteralPath $bak -Filter '*.o' -Force)
Write-Output ("  backed up {0} objects -> {1}" -f $bb.Count, $bak)
if ($bb.Count -ne $ob.Count) { Write-Output 'FAIL: backup incomplete'; exit 2 }

for ($i = 1; $i -le 40; $i++) {
    $null = & docker info 2>&1
    if ($LASTEXITCODE -eq 0) { Write-Output "=== docker up on attempt $i ==="; break }
    if ($i % 4 -eq 0) { Write-Output "  docker: attempt $i/40 not ready" }
    Start-Sleep -Seconds 15
}
$null = & docker info 2>&1
if ($LASTEXITCODE -ne 0) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
Write-Output '=== rebuild (this is the ~45 minute step) ==='
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh 2>&1 |
    Select-Object -Last 40 | ForEach-Object { $_.ToString() }
$rc = $LASTEXITCODE
$sw.Stop()
Write-Output "=== build-all-aarch64.sh rc=$rc  elapsed=$([math]::Round($sw.Elapsed.TotalMinutes,1)) min ==="

Write-Output ''
$now = @(Get-ChildItem -LiteralPath $obj -Filter '*.o' -Force -ErrorAction SilentlyContinue)
Write-Output ("obj-aarch64 now: {0} objects, {1:N1} MB" -f $now.Count, (($now|Measure-Object Length -Sum).Sum/1MB))

# The build script's own comments record TWICE that it reports success while the
# directory it measures is not the directory that gets linked, and once that the
# census compiles out and "reads zero while reporting no fault". It also exits 0
# even when every unit fails, because compile_one runs under xargs and a failed
# unit leaves the PREVIOUS .o in place -- so the object count and byte total are
# unchanged and look like success. That is exactly what happened on the first
# attempt with this probe: 233/233 units failed on `expected primary-expression
# before 'do'` and the script still said rc=0.
#
# So: judge the BUILD BY ITS CONTENT, not by its exit code. Any .err containing
# an "error:" is a hard failure, and the object mtimes must all be newer than the
# PCH that carries the probe.
Write-Output ''
Write-Output '=== CONTENT-BASED VERIFICATION (the build script exit code is not evidence) ==='
$errs = @(Get-ChildItem -LiteralPath $obj -Filter '*.err' -Force -ErrorAction SilentlyContinue)
$bad = @()
foreach ($e in $errs) {
    if ($e.Length -eq 0) { continue }
    $hit = @(Select-String -LiteralPath $e.FullName -Pattern 'error:' -SimpleMatch -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($hit.Count -gt 0) { $bad += $e }
}
Write-Output ("  .err files: {0}   with 'error:': {1}" -f $errs.Count, $bad.Count)
$bad | Select-Object -First 5 | ForEach-Object {
    $first = @(Select-String -LiteralPath $_.FullName -Pattern 'error:' -SimpleMatch -ErrorAction SilentlyContinue | Select-Object -First 1)
    Write-Output ("    {0}: {1}" -f $_.Name, $first[0].Line.Trim())
}

$pch = Join-Path $Root '.local\pinyon-shift\.local\generated\default\pinyon_shift_pch.h'
$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$stale = @($now | Where-Object { $_.LastWriteTime -le $pchTime })
Write-Output ("  objects older than the probe-carrying PCH ({0}): {1}" -f $pchTime.ToString('HH:mm:ss'), $stale.Count)
$stale | Select-Object -First 5 | ForEach-Object { Write-Output "    $($_.Name)  $($_.LastWriteTime.ToString('HH:mm:ss'))" }

$probeIn = @(Select-String -LiteralPath (Join-Path $obj 'pinyon_shift_recomp.0.err') -Pattern 'fh1_sweep_probe' -SimpleMatch -ErrorAction SilentlyContinue)
$hasSym = $false
if (Test-Path -LiteralPath (Join-Path $obj 'pinyon_shift_recomp.0.o')) {
    # The .o is aarch64; a crude byte scan is enough to prove the symbol name is in it.
    $bytes = [System.IO.File]::ReadAllBytes((Join-Path $obj 'pinyon_shift_recomp.0.o'))
    $txt = [System.Text.Encoding]::ASCII.GetString($bytes)
    $hasSym = $txt.Contains('fh1_sweep_probe')
}
Write-Output ("  recomp.0.o references fh1_sweep_probe: {0}" -f $hasSym)

if ($bad.Count -gt 0) { Write-Output "FAIL: $($bad.Count) unit(s) failed to compile"; exit 3 }
if ($stale.Count -gt 0) { Write-Output "FAIL: $($stale.Count) object(s) are older than the PCH"; exit 4 }
if (-not $hasSym) { Write-Output 'FAIL: recomp.0.o does not reference the probe'; exit 5 }
Write-Output 'OK: every unit recompiled, no errors, probe present in the guest objects'
exit 0
