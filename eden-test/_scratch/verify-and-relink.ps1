# Re-verify the guest rebuild against the CORRECT criterion, then relink.
#
# My previous assertion flagged pinyon_shift_register.o as "stale" and that was a
# false positive: build-all-aarch64.sh deliberately does not build it, and
# documents three independent reasons (nm finds no reference to
# pinyon_shift_RegisterFunctions anywhere in the link). So the 233
# pinyon_shift_recomp.*.o are what must be fresh; register.o is a leftover and
# the linker never pulls it.
#
# Correct criterion:
#   1. zero .err files contain "error:"
#   2. all 233 pinyon_shift_recomp.*.o are newer than the probe-carrying PCH
#   3. recomp.0.o references fh1_sweep_probe
$ErrorActionPreference = 'Continue'

$Root = 'E:\AI\FH1_SWITCH'
$obj  = Join-Path $Root '.local\pinyon-shift\.local\generated\obj-aarch64'
$pch  = Join-Path $Root '.local\pinyon-shift\.local\generated\default\pinyon_shift_pch.h'
$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime

$recomp = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force)
Write-Output ("=== recompiled guest objects: {0} (probe PCH mtime {1}) ===" -f $recomp.Count, $pchTime.ToString('HH:mm:ss'))
$stale = @($recomp | Where-Object { $_.LastWriteTime -le $pchTime })
Write-Output ("  older than the PCH : {0}" -f $stale.Count)
$stale | Select-Object -First 5 | ForEach-Object { Write-Output "    $($_.Name) $($_.LastWriteTime.ToString('HH:mm:ss'))" }

$bad = @()
foreach ($e in @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.err' -Force)) {
    if ($e.Length -eq 0) { continue }
    if (@(Select-String -LiteralPath $e.FullName -Pattern 'error:' -SimpleMatch -ErrorAction SilentlyContinue).Count -gt 0) { $bad += $e }
}
Write-Output ("  .err with 'error:'  : {0}" -f $bad.Count)

$bytes = [System.IO.File]::ReadAllBytes((Join-Path $obj 'pinyon_shift_recomp.0.o'))
$hasSym = [System.Text.Encoding]::ASCII.GetString($bytes).Contains('fh1_sweep_probe')
Write-Output ("  recomp.0.o has probe: {0}" -f $hasSym)

if ($bad.Count -gt 0 -or $stale.Count -gt 0 -or -not $hasSym) {
    Write-Output 'VERIFY FAILED'; exit 3
}
Write-Output 'VERIFY OK: all 233 recompiled, zero errors, probe present'
Write-Output ''
Write-Output '=== relink with link-trace.sh ==='
$null = & docker info 2>&1
if ($LASTEXITCODE -ne 0) { for ($i=1;$i -le 40;$i++){ $null = & docker info 2>&1; if ($LASTEXITCODE -eq 0){break}; Start-Sleep -Seconds 15 } }
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 | Select-Object -Last 24 | ForEach-Object { $_.ToString() }
$rc = $LASTEXITCODE
Write-Output "=== link rc=$rc ==="
$nro = Join-Path $Root 'out\fh1-trace\fh1-switch.nro'
if (Test-Path -LiteralPath $nro) {
    Write-Output ("NRO {0:N0} B  {1}" -f (Get-Item -LiteralPath $nro).Length, (Get-Item -LiteralPath $nro).LastWriteTime)
    Write-Output 'does the NRO carry the probe symbols?'
    foreach ($m in @('SWEEP n=','window=30000000-30FFFFFF','PC-SAMPLE entries=')) {
        $n = @(Select-String -LiteralPath $nro -Pattern $m -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue).Count
        Write-Output ("  {0,-28} {1}" -f $m, $(if ($n -gt 0) { 'yes' } else { 'no' }))
    }
}
exit $rc
