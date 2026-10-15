# Deploy the reimplemented NRO and its SD-card payload, then run 120 s.
#
# What this proves, and what it does not:
#   PROVES  the reimplemented fh1_switch_main_extdata.cpp links into a working NRO with
#          all five census/probe instruments present, the guest boots, and the census
#          log is produced in the same format the existing analysis tooling reads.
#   DOES NOT prove the reimplementation is equivalent to the lost original. Five regions
#          of it are new code (see the REIMPLEMENTED REGION banners in the source), and
#          dump_thread_states no longer enumerates threads because
#          KernelState::SnapshotThreads is absent from the prebuilt sdk-obj.
$ErrorActionPreference = 'Continue'

$Root   = 'E:\AI\FH1_SWITCH'
$SrcDir = Join-Path $Root 'out\fh1-reimpl'
$SdmcF  = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'

$nro  = Join-Path $SrcDir 'fh1-switch.nro'
$blob = Join-Path $SrcDir 'ppc_func_mappings.bin'
foreach ($p in @($nro, $blob)) { if (-not (Test-Path -LiteralPath $p)) { Write-Output "FAIL: missing $p"; exit 2 } }

Write-Output '=== free space ==='
$d = [System.IO.DriveInfo]::new('E')
Write-Output ("  E: free {0:N1} GB" -f ($d.AvailableFreeSpace/1GB))

Write-Output ''
Write-Output '=== instrument check on the SOURCE nro (before deploying) ==='
$need = @('PC-SAMPLE entries=','CALL-CENSUS all_indirect=','BOOTGATE table slots=','WALK calls=','THREADS (')
foreach ($m in $need) {
    $n = @(Select-String -LiteralPath $nro -Pattern $m -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue).Count
    Write-Output ("  {0,-26} {1}" -f $m, $(if ($n -gt 0) { 'present' } else { 'MISSING - refusing to deploy' }))
    if ($n -eq 0) { exit 3 }
}

Write-Output ''
Write-Output '=== deploy (keep the instrumented 2026-10-04 NRO aside) ==='
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($pair in @(@($nro,'fh1-switch.nro'), @($blob,'ppc_func_mappings.bin'))) {
    $src = $pair[0]; $name = $pair[1]; $dst = Join-Path $SdmcF $name
    if (Test-Path -LiteralPath $dst) { Copy-Item -LiteralPath $dst -Destination "$dst.keep-$stamp" -Force }
    Copy-Item -LiteralPath $src -Destination $dst -Force
    $a = (Get-Item -LiteralPath $src).Length; $b = (Get-Item -LiteralPath $dst).Length
    Write-Output ("  {0,-26} {1,12:N0} -> {2,12:N0}  {3}" -f $name, $a, $b, $(if ($a -eq $b) { 'ok' } else { 'SIZE MISMATCH' }))
    if ($a -ne $b) { exit 4 }
}

Write-Output ''
Write-Output '=== run 120 s (the walk starts at ~t=31 s, so this window contains it) ==='
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro (Join-Path $SdmcF 'fh1-switch.nro') -TimeoutSec 120 -Tag 'reimpl' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :|sizeMB  :|archived fh1_call|archived eden|TIMEOUT' |
    ForEach-Object { $_.Line }
$rc = $LASTEXITCODE

Write-Output ''
Write-Output '=== did the reimplemented NRO actually produce census output? ==='
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Force |
         Where-Object { $_.Name -like 'reimpl-*' } | Sort-Object LastWriteTime -Descending)[0]
if ($dir) {
    Write-Output "  run dir: $($dir.FullName)"
    $cen = Join-Path $dir.FullName 'fh1_call_census.log'
    if (Test-Path -LiteralPath $cen) {
        $cl = [System.IO.File]::ReadAllLines($cen)
        $hdr = @($cl | Select-String -Pattern 'PC-SAMPLE entries=' -SimpleMatch)
        Write-Output ("  census lines: {0}   PC-SAMPLE reports: {1}" -f $cl.Count, $hdr.Count)
        if ($hdr.Count -gt 0) { Write-Output "  first header: $($hdr[0].Line.Trim())" }
        Write-Output '  distinct instrument lines seen:'
        foreach ($p in @('CALL-CENSUS all_indirect=','watched_total=','WALK calls=','BOOTGATE table slots=')) {
            $n = @($cl | Select-String -Pattern $p -SimpleMatch).Count
            Write-Output ("    {0,-28} {1}" -f $p, $n)
        }
    } else { Write-Output '  NO fh1_call_census.log -- the NRO did not run far enough' }
    $elog = Join-Path $dir.FullName 'eden_log.RUN.txt'
    if (Test-Path -LiteralPath $elog) {
        $el = [System.IO.File]::ReadAllLines($elog)
        $un = @($el | Where-Object { $_ -like '*Unmapped*' })
        Write-Output ("  eden_log lines: {0}   Unmapped: {1}" -f $el.Count, $un.Count)
    }
}
Write-Output "=== rc=$rc ==="
exit $rc
