# Deploy the instrumented NRO, then run it for 300 s with a clean disk.
#
# WHY THIS SCRIPT EXISTS (measured, do not skip the deploy step):
#   The NRO currently deployed at user\sdmc\switch\fh1\fh1-switch.nro is
#   92.9 MB, dated 2026-10-02, and contains NONE of the instrument strings
#   (PC-SAMPLE entries=, BOOTGATE table slots=, POINTERS-TOTALS pass=,
#   HOSTPTR-SCAN seq=, WAITER-SEARCH pass=, CALL-CENSUS all_indirect=,
#   HANDLE-CENSUS-HB pass=, JOB-QUEUE pass=, IMPORT-TOTALS seq=).
#   The instrumented build is out\fh1-trace\fh1-switch.nro, 99.6 MB,
#   2026-10-04 17:05, which contains all nine.
#   Running without the deploy produces a run with zero instruments, and
#   "the guest emitted no census output at all" would then be a false
#   conclusion rather than a measurement.
#
# WHAT THIS RUN IS FOR:
#   The 2026-10-04 17:06 run had only ~16 heartbeats out of a ~300 s process,
#   and the E: volume was 100% full during it. Two readings are currently in
#   play and this run separates them:
#     (a) the heartbeat genuinely stopped after beat 16, or
#     (b) the heartbeat kept running and its log WRITES were failing silently
#         because the SD-card backing store had no space. The tell for (b) is
#         a partially-written dump line, which is exactly what
#         fh1_waiter_search.log shows (it stops at "+60" while its loop runs
#         d=-64..+64, and neither the "contributed" nor "total hits:" trailer
#         was written).
#   With 74 GB free, a stop at beat 16 again means (a). A full 300 s of
#   heartbeats means (b).
$ErrorActionPreference = 'Continue'

$Root    = 'E:\AI\FH1_SWITCH'
$Source  = Join-Path $Root 'out\fh1-trace\fh1-switch.nro'
$SdmcDir = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$Target  = Join-Path $SdmcDir 'fh1-switch.nro'

Write-Output '=== free space before ==='
Get-PSDrive E | ForEach-Object { Write-Output ("  E: free {0} MB" -f [math]::Round($_.Free/1MB,1)) }

if (-not (Test-Path -LiteralPath $Source)) { Write-Output "FAIL: no source NRO at $Source"; exit 2 }
if (-not (Test-Path -LiteralPath $SdmcDir)) { Write-Output "FAIL: no sdmc dir at $SdmcDir"; exit 2 }

Write-Output ''
Write-Output '=== deploy ==='
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (Test-Path -LiteralPath $Target) {
    $bak = "$Target.stale-$stamp"
    Copy-Item -LiteralPath $Target -Destination $bak -Force
    Write-Output ("  kept previous deployment as {0}" -f (Split-Path -Leaf $bak))
}
Copy-Item -LiteralPath $Source -Destination $Target -Force
$sf = Get-Item -LiteralPath $Source
$tf = Get-Item -LiteralPath $Target
Write-Output ("  source {0} MB -> target {1} MB" -f [math]::Round($sf.Length/1MB,1), [math]::Round($tf.Length/1MB,1))
if ($sf.Length -ne $tf.Length) { Write-Output 'FAIL: size mismatch after copy'; exit 3 }

Write-Output ''
Write-Output '=== confirm the deployed NRO really carries the instruments ==='
$required = @('PC-SAMPLE entries=','BOOTGATE table slots=','POINTERS-TOTALS pass=',
              'HOSTPTR-SCAN seq=','WAITER-SEARCH pass=','CALL-CENSUS all_indirect=',
              'HANDLE-CENSUS-HB pass=','JOB-QUEUE pass=','IMPORT-TOTALS seq=')
$missing = @()
foreach ($m in $required) {
    $h = @(Select-String -LiteralPath $Target -Pattern $m -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue)
    if ($h.Count -eq 0) { $missing += $m }
}
if ($missing.Count -gt 0) {
    Write-Output ("FAIL: deployed NRO is missing {0} marker(s): {1}" -f $missing.Count, ($missing -join ', '))
    Write-Output '      Running now would produce a run with no instruments.'
    exit 4
}
Write-Output '  all 9 instrument markers present in the deployed NRO'

Write-Output ''
Write-Output '=== run (300 s) ==='
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $Target -TimeoutSec 300 -Tag 'diskfix' 2>&1 | Write-Output
$rc = $LASTEXITCODE

Write-Output ''
Write-Output '=== free space after ==='
Get-PSDrive E | ForEach-Object { Write-Output ("  E: free {0} MB" -f [math]::Round($_.Free/1MB,1)) }
Write-Output "=== run-eden-nro.ps1 rc=$rc ==="
exit $rc
