# Nondeterminism rate for the FH1 Switch port, same binary, back to back.
#
# Why: the same 126,185,528 B NRO on the same byte-identical SD-card data produced
# 300.2 s / 28.5 s / 120.2 s on 2026-10-05.  Every "cause" proposed so far was
# inference from a single pair of runs.  This measures the distribution instead.
#
# What counts, per run:
#   survived  - reached the timeout
#   FATAL     - trace log contains `indirect.unregistered` (the 0x88050388 wall)
#   budget    - the last `budget used` value, i.e. total bytes the bump allocator
#               handed out.  This is the one number that already differed between
#               the 28.5 s run and the two survivors, so it is the thing to
#               correlate against.
#
# A single 28.5 s run out of N is a rate, not a cause.  Report the rate.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$nro  = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\fh1-switch.nro'
$runner = Join-Path $Root 'eden-test\run-eden-nro.ps1'
$outRoot = Join-Path $Root 'eden-test\runs'

$Trials = 5
$TimeoutSec = 45
$fingerprint = (Get-FileHash -LiteralPath $nro -Algorithm SHA256).Hash
$size = (Get-Item -LiteralPath $nro).Length
Write-Output ("NRO {0:N0} B  sha256={1}" -f $size, $fingerprint.Substring(0,16))
Write-Output ("trials={0}  timeout={1}s" -f $Trials, $TimeoutSec)
Write-Output ''

$rows = @()
for ($i = 1; $i -le $Trials; $i++) {
  $tag = "nd{0:d2}" -f $i
  $t0 = Get-Date
  & powershell -NoProfile -ExecutionPolicy Bypass -File $runner `
      -Nro $nro -TimeoutSec $TimeoutSec -Tag $tag 2>&1 | Out-Null
  $wall = [int]((Get-Date) - $t0).TotalSeconds

  $dir = @(Get-ChildItem -LiteralPath $outRoot -Directory -Filter "$tag-*" -Force |
           Sort-Object LastWriteTime -Descending)[0]
  if (-not $dir) { $rows += [pscustomobject]@{trial=$i; survived='?'; fatal='?'; budget=''; wall=$wall; note='no run dir'}; continue }

  $tr = Join-Path $dir.FullName 'fh1_trace.log'
  $el = Join-Path $dir.FullName 'eden_log.RUN.txt'
  $fatal = 'no'
  $budget = ''
  if (Test-Path -LiteralPath $tr) {
    if (@(Select-String -LiteralPath $tr -Pattern 'indirect.unregistered' -SimpleMatch).Count -gt 0) { $fatal = 'YES' }
    $b = @(Select-String -LiteralPath $tr -Pattern 'budget used')
    if ($b.Count -gt 0) {
      if ($b[-1].Line -match 'budget used (0x[0-9a-fA-F]+)') { $budget = $Matches[1] }
    }
  }
  $ts = ''
  if (Test-Path -LiteralPath $el) {
    $last = Get-Content -LiteralPath $el | Select-Object -Last 1
    if ($last -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
  }
  $survived = if ([double]$ts -ge ($TimeoutSec - 2)) { 'YES' } else { 'no' }
  $rows += [pscustomobject]@{trial=$i; survived=$survived; fatal=$fatal; budget=$budget; wall=$wall; note="t=$ts"}
  Write-Output ("  trial {0}  survived={1,-3} FATAL={2,-3} budget={3,-10} guest_t={4}s wall={5}s" -f $i,$survived,$fatal,$budget,$ts,$wall)
}

Write-Output ''
$surv = @($rows | Where-Object { $_.survived -eq 'YES' }).Count
$fat  = @($rows | Where-Object { $_.fatal  -eq 'YES' }).Count
Write-Output ("SUMMARY  survived {0}/{1}   FATAL {2}/{1}" -f $surv, $Trials, $fat)
Write-Output ''
Write-Output 'budget used, grouped (the allocator total is the correlate to watch):'
$rows | Where-Object { $_.budget } | Group-Object budget |
  Sort-Object Count -Descending | ForEach-Object { "  {0,-12} x{1}" -f $_.Name, $_.Count }
Write-Output ''
Write-Output 'cross-tab: survived x FATAL'
$rows | Group-Object survived, fatal | ForEach-Object { "  {0,-16} x{1}" -f $_.Name, $_.Count }
