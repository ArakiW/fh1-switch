# Deploy the stub-linked NRO and run it as the BASELINE for the gap fix.
#
# Why a baseline run
# ------------------
# The build path was just restored: the lost fh1_switch_main_extdata.cpp is
# bypassed with the 2026-09-30 prebuilt object plus a 3-symbol no-op shim
# (fh1_pc_sample / fh1_walk_probe / fh1_watch::Count), and the link succeeded:
#   LINK OK, NRO 88449080 B
#
# That build has the title's own census instrumentation INERT, so fh1_call_census
# and the PC-SAMPLE block will be absent. That is acceptable for exactly one
# measurement and only that one: the number of unmapped guest accesses reported
# by EDEN in eden_log.txt. Eden is the emulator; it logs faults regardless of
# which title object is linked. So this run and any later fixed build are
# directly comparable on the decisive number, with nothing else varying.
#
# The baseline on record for comparison (run diskfix-20261004-192613, the
# 99.6 MB instrumented NRO, disk with 74 GB free):
#   eden_log lines          127,657
#   Unmapped lines          111,934   (88% of the log)
#   sweep 0x30024000..0x30060000    61,443 reads, 100.0% word coverage
#   null+small-offset reads           50,399
$ErrorActionPreference = 'Continue'

$Root   = 'E:\AI\FH1_SWITCH'
$Source = Join-Path $Root 'out\fh1-linktest-prebuilt\fh1-switch.nro'
$SdmcF  = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$Target = Join-Path $SdmcF 'fh1-switch.nro'

Write-Output '=== free space before ==='
Get-PSDrive E | ForEach-Object { Write-Output ("  E: free {0} MB" -f [math]::Round($_.Free/1MB,1)) }

if (-not (Test-Path -LiteralPath $Source)) { Write-Output "FAIL: no NRO at $Source"; exit 2 }
$sf = Get-Item -LiteralPath $Source
Write-Output ("  stub-linked NRO: {0} MB" -f [math]::Round($sf.Length/1MB,2))

# This NRO deliberately has NO census strings. Assert that, so nobody later
# mistakes its silence for "the guest emitted nothing" -- which is the exact
# inference trap that the 2026-10-02 stale deployment set earlier today.
$censusMarkers = @('PC-SAMPLE entries=','BOOTGATE table slots=','CALL-CENSUS all_indirect=')
$present = @()
foreach ($m in $censusMarkers) {
    if (@(Select-String -LiteralPath $Source -Pattern $m -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue).Count -gt 0) {
        $present += $m
    }
}
if ($present.Count -eq 0) {
    Write-Output '  census markers: NONE (expected -- the shim records nothing)'
    Write-Output '  => a silent fh1_call_census.log from this run is CORRECT, not a regression'
} else {
    Write-Output ("  WARNING: census markers unexpectedly present: {0}" -f ($present -join ', '))
}

Write-Output ''
Write-Output '=== deploy (keep the instrumented one aside, do not destroy it) ==='
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (Test-Path -LiteralPath $Target) {
    Copy-Item -LiteralPath $Target -Destination "$Target.instrumented-$stamp" -Force
    Write-Output ("  kept previous deployment as fh1-switch.nro.instrumented-{0}" -f $stamp)
}
Copy-Item -LiteralPath $Source -Destination $Target -Force
$tf = Get-Item -LiteralPath $Target
if ($tf.Length -ne $sf.Length) { Write-Output 'FAIL: size mismatch after copy'; exit 3 }
Write-Output ("  deployed {0} MB" -f [math]::Round($tf.Length/1MB,2))

Write-Output ''
Write-Output '=== run 300 s ==='
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $Target -TimeoutSec 300 -Tag 'gapbase' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :|sizeMB  :|archived fh1_call|archived eden' |
    ForEach-Object { $_.Line }
$rc = $LASTEXITCODE

Write-Output ''
Write-Output '=== the decisive number, measured out of the emulator log ==='
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Force |
         Where-Object { $_.Name -like 'gapbase-*' } | Sort-Object LastWriteTime -Descending)[0]
if ($dir) {
    $elog = Join-Path $dir.FullName 'eden_log.RUN.txt'
    if (Test-Path -LiteralPath $elog) {
        $all = [System.IO.File]::ReadAllLines($elog)
        $un  = @($all | Where-Object { $_ -like '*Unmapped*' })
        Write-Output ("  eden_log lines : {0}" -f $all.Count)
        Write-Output ("  Unmapped lines : {0}   BASELINE was 111934" -f $un.Count)
        $vals = @()
        foreach ($x in $un) { if ($x -match '@ (0x[0-9A-Fa-f]+)') { $vals += [Convert]::ToInt64($Matches[1].Substring(2),16) } }
        $sweep = @($vals | Where-Object { $_ -ge 0x130000000 -and $_ -lt 0x140000000 })
        $nullish = @($vals | Where-Object { $_ -lt 0x1000 })
        Write-Output ("  sweep-region   : {0}   BASELINE was 61443" -f $sweep.Count)
        Write-Output ("  null+offset    : {0}   BASELINE was 50399" -f $nullish.Count)
        if ($sweep.Count -gt 0) {
            $mn = ($sweep | Measure-Object -Minimum).Minimum
            $mx = ($sweep | Measure-Object -Maximum).Maximum
            Write-Output ("  sweep range    : 0x{0:X}..0x{1:X}  (guest 0x{2:X}..0x{3:X})" -f $mn,$mx,($mn-0x100000000),($mx-0x100000000))
        }
        Write-Output ("  run dir        : {0}" -f $dir.FullName)
    } else { Write-Output "  no eden_log.RUN.txt in $($dir.FullName)" }
} else { Write-Output '  no gapbase run dir found' }

Write-Output "=== rc=$rc ==="
exit $rc
