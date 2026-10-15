# Deploy the link-trace.sh build (which contains the reimplemented main) and run it.
# Source of truth for the run:
#   out\fh1-trace\fh1-switch.nro          104,423,480 B   built 2026-10-05 03:08
#   out\fh1-trace.control-20261005-024929  the previous working NRO, kept aside
# Compared against the 2026-10-04 17:05 original: 104,407,096 B -- within 0.016%.
$ErrorActionPreference = 'Continue'

$Root  = 'E:\AI\FH1_SWITCH'
$Src   = Join-Path $Root 'out\fh1-trace'
$SdmcF = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'

Write-Output '=== deploy: NRO + all three SD-card payloads ==='
foreach ($n in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
    $s = Join-Path $Src $n
    if (-not (Test-Path -LiteralPath $s)) { Write-Output "  (absent) $n"; continue }
    $d = Join-Path $SdmcF $n
    $a = (Get-Item -LiteralPath $s).Length
    Copy-Item -LiteralPath $s -Destination $d -Force
    $b = (Get-Item -LiteralPath $d).Length
    Write-Output ("  {0,-32} {1,12:N0} -> {2,12:N0}  {3}" -f $n,$a,$b,$(if($a -eq $b){'ok'}else{'MISMATCH'}))
}

Write-Output ''
Write-Output '=== run 120 s ==='
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro (Join-Path $SdmcF 'fh1-switch.nro') -TimeoutSec 120 -Tag 'reimpl2' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :|sizeMB  :' | ForEach-Object { $_.Line }

$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Force |
         Where-Object { $_.Name -like 'reimpl2-*' } | Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 1 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '=== did it get past Runtime::Setup? ==='
$t = Join-Path $dir.FullName 'fh1_trace.log'
if (Test-Path -LiteralPath $t) {
    $tl = [System.IO.File]::ReadAllLines($t)
    foreach ($m in @('opening facade dispatch tables','facades xmedia=','deko3d backend created','rex_gpu_create returned null',
                     'entering rex::Runtime::Setup','Setup ->','Setup returned','Unable to reserve',
                     'GUEST MAIN THREAD LAUNCHED','guest main thread launched','Guest memory arena mapped')) {
        $n = @($tl | Select-String -Pattern $m -SimpleMatch).Count
        Write-Output ("    {0,-34} {1}" -f $m,$n)
    }
    Write-Output '  --- first 26 trace lines ---'
    $tl[0..([Math]::Min(25,$tl.Count-1))] | ForEach-Object { Write-Output "    $_" }
}

Write-Output ''
Write-Output '=== census ==='
$cen = Join-Path $dir.FullName 'fh1_call_census.log'
if (Test-Path -LiteralPath $cen) {
    $cl = [System.IO.File]::ReadAllLines($cen)
    $hdr = @($cl | Select-String -Pattern 'PC-SAMPLE entries=' -SimpleMatch)
    Write-Output ("  lines {0}  reports {1}" -f $cl.Count, $hdr.Count)
    if ($hdr.Count -gt 0) { Write-Output "  first: $($hdr[0].Line.Trim())" }
    if ($hdr.Count -gt 1) { Write-Output "  last : $($hdr[-1].Line.Trim())" }
    $walk = @($cl | Select-String -Pattern 'lo=30026000' -SimpleMatch)
    Write-Output ("  gap-probe verdict lines: {0}" -f $walk.Count)
}
$e = Join-Path $dir.FullName 'eden_log.RUN.txt'
if (Test-Path -LiteralPath $e) {
    $el = [System.IO.File]::ReadAllLines($e)
    $un = @($el | Where-Object { $_ -like '*Unmapped*' })
    Write-Output ("  eden_log lines {0}  Unmapped {1}" -f $el.Count,$un.Count)
}
