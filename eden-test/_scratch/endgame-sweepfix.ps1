# The endgame, end to end, unattended:
#   1. rebuild the 233 guest TUs with the corrected, non-invasive sweep probe
#   2. verify the build BY CONTENT (the build script's exit code is not evidence)
#   3. relink with ladder/link-trace.sh
#   4. deploy the NRO + all three SD-card payloads
#   5. run 300 s
#   6. read the sweep ring out of the census log
#
# The acceptance test for step 5 is the one that matters: THE GUEST MUST SURVIVE.
# The previous probe wrote to the SD card from inside REX_LOAD_U32 and the guest died
# at t=32.7 s, exactly where the walk begins, while the identical build without that
# write ran the full 120 s. If this run dies at ~32 s again the probe is still too
# invasive and that is the finding.
$ErrorActionPreference = 'Continue'

$Root = 'E:\AI\FH1_SWITCH'
$obj  = Join-Path $Root '.local\pinyon-shift\.local\generated\obj-aarch64'
$pch  = Join-Path $Root '.local\pinyon-shift\.local\generated\default\pinyon_shift_pch.h'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'

$wait = {
    for ($i = 1; $i -le 40; $i++) {
        $null = & docker info 2>&1
        if ($LASTEXITCODE -eq 0) { return $true }
        if ($i % 4 -eq 0) { Write-Output "  docker: attempt $i/40 not ready" }
        Start-Sleep -Seconds 15
    }
    return $false
}
if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
Write-Output '########## 1. rebuild 233 guest TUs ##########'
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh 2>&1 |
    Select-Object -Last 4 | ForEach-Object { $_.ToString() }
$sw.Stop()
Write-Output ("  elapsed {0:N1} min (script rc={1}, which is NOT evidence)" -f $sw.Elapsed.TotalMinutes, $LASTEXITCODE)

Write-Output ''
Write-Output '########## 2. CONTENT VERIFICATION ##########'
$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$recomp = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force)
$stale = @($recomp | Where-Object { $_.LastWriteTime -le $pchTime })
$bad = @()
foreach ($e in @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.err' -Force)) {
    if ($e.Length -eq 0) { continue }
    if (@(Select-String -LiteralPath $e.FullName -Pattern 'error:' -SimpleMatch -ErrorAction SilentlyContinue).Count -gt 0) { $bad += $e }
}
$bytes = [System.IO.File]::ReadAllBytes((Join-Path $obj 'pinyon_shift_recomp.0.o'))
$hasSym = [System.Text.Encoding]::ASCII.GetString($bytes).Contains('fh1_sweep_probe')
Write-Output ("  recompiled {0}  stale {1}  .err-with-error {2}  probe-present {3}" -f $recomp.Count, $stale.Count, $bad.Count, $hasSym)
$bad | Select-Object -First 3 | ForEach-Object { Write-Output "    $($_.Name)" }
if ($bad.Count -gt 0 -or $stale.Count -gt 0 -or -not $hasSym) { Write-Output 'STOP: build is not good'; exit 3 }
Write-Output '  build OK'

Write-Output ''
Write-Output '########## 3. relink ##########'
if (-not (& $wait)) { Write-Output 'docker gone'; exit 1 }
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 8 | ForEach-Object { $_.ToString() }
$nro = Join-Path $Root 'out\fh1-trace\fh1-switch.nro'
if (-not (Test-Path -LiteralPath $nro)) { Write-Output 'STOP: no NRO'; exit 4 }
$n = Get-Item -LiteralPath $nro
Write-Output ("  NRO {0:N0} B  {1}" -f $n.Length, $n.LastWriteTime)

Write-Output ''
Write-Output '########## 4. deploy ##########'
foreach ($f in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
    $s = Join-Path $Root "out\fh1-trace\$f"
    if (-not (Test-Path -LiteralPath $s)) { Write-Output "  (absent) $f"; continue }
    $d = Join-Path $sdmc $f
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    if (Test-Path -LiteralPath $d) { Copy-Item -LiteralPath $d -Destination "$d.keep-$stamp" -Force }
    Copy-Item -LiteralPath $s -Destination $d -Force
    Write-Output ("  {0,-32} {1,12:N0}" -f $f, (Get-Item -LiteralPath $d).Length)
}

Write-Output ''
Write-Output '########## 5. run 300 s (the guest MUST survive) ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro (Join-Path $sdmc 'fh1-switch.nro') -TimeoutSec 300 -Tag 'sweepfix' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :|sizeMB  :' | ForEach-Object { $_.Line }

$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Force |
         Where-Object { $_.Name -like 'sweepfix-*' } | Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 5 }
$cen = Join-Path $dir.FullName 'fh1_call_census.log'
$elog = Join-Path $dir.FullName 'eden_log.RUN.txt'
$eLines = 0; $uLines = 0
if (Test-Path -LiteralPath $elog) {
    $el = [System.IO.File]::ReadAllLines($elog)
    $eLines = $el.Count
    $uLines = @($el | Where-Object { $_ -like '*Unmapped*' }).Count
}
Write-Output ("  eden_log lines {0}   Unmapped {1}" -f $eLines, $uLines)

Write-Output ''
Write-Output '########## 6. THE ANSWER: which guest function is walking? ##########'
if (Test-Path -LiteralPath $cen) {
    $cl = [System.IO.File]::ReadAllLines($cen)
    Write-Output ("  census lines: {0}" -f $cl.Count)
    $tot = @(Select-String -LiteralPath $cen -Pattern 'SWEEP-TOTAL' -SimpleMatch)
    $tot | Select-Object -Last 2 | ForEach-Object { Write-Output "  $($_.Line.Trim())" }
    $sl = @(Select-String -LiteralPath $cen -Pattern 'SWEEP-SLOT' -SimpleMatch)
    $sl | Select-Object -Last 10 | ForEach-Object { Write-Output "  $($_.Line.Trim())" }
    $h = @{}
    foreach ($x in @(Select-String -LiteralPath $cen -Pattern 'SWEEP seq=' -SimpleMatch)) {
        if ($x.Line -match 'fn=(\S+)') { $k = $Matches[1]; if ($h.ContainsKey($k)) { $h[$k]++ } else { $h[$k] = 1 } }
    }
    Write-Output '  per-function hit counts inside the dumped ring:'
    $h.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 10 |
        ForEach-Object { Write-Output ("    {0,5}  {1}" -f $_.Value, $_.Key) }
    Write-Output '  first 12 ring entries in order:'
    Select-String -LiteralPath $cen -Pattern 'SWEEP seq=' -SimpleMatch | Select-Object -First 12 |
        ForEach-Object { Write-Output "    $($_.Line.Trim())" }
} else { Write-Output '  no census log' }
