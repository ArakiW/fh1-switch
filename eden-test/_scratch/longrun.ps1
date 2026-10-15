# Long run on the already-deployed fixed NRO.  No rebuild.
#
# The 150 s run proved the guest executes (549,879 calls, 700 distinct functions,
# 118 heartbeats) rather than being wedged.  What it did NOT answer:
#   1. does the guest get PAST startup, or is the per-frame job loop a livelock?
#   2. does the one non-fatal fault (Backtrace @ PC=0x4, t=29.7 s) recur and become fatal?
#   3. does the BOOTGATE counter keep climbing (0 -> 18,959) or plateau?
#   4. do new unmapped regions appear that the pre-commit does not cover?
#
# Acceptance is stated as observations, not as a pass/fail the run cannot decide:
# a longer run cannot "fail" by itself, it can only report.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$card = Join-Path $sdmc 'fh1-switch.nro'
$outRoot = Join-Path $Root 'eden-test\runs'
$TimeoutSec = 600

Write-Output ("NRO {0:N0} B  {1}  {2}" -f (Get-Item -LiteralPath $card).Length,
              (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash.Substring(0,16),
              (Get-Item -LiteralPath $card).LastWriteTime)
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec $TimeoutSec -Tag 'longrun' 2>&1 |
    Select-String -Pattern 'verdict :|outdir  :|sizeMB  :' | ForEach-Object { $_.Line }

$dir = @(Get-ChildItem -LiteralPath $outRoot -Directory -Filter 'longrun-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 3 }
Write-Output ""
Write-Output "================ $($dir.Name) ================"
Get-ChildItem -LiteralPath $dir.FullName -File | Sort-Object Length -Descending |
  Select-Object -First 6 | ForEach-Object { "  {0,12:N0}  {1}" -f $_.Length, $_.Name }

$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$cen = Join-Path $dir.FullName 'fh1_call_census.log'
$tl = if (Test-Path -LiteralPath $tr)  { [System.IO.File]::ReadAllLines($tr) }  else { @() }
$el2 = if (Test-Path -LiteralPath $el)  { [System.IO.File]::ReadAllLines($el) }  else { @() }
$cl  = if (Test-Path -LiteralPath $cen) { [System.IO.File]::ReadAllLines($cen) } else { @() }

Write-Output ''
Write-Output '--- 1. did the guest keep executing? (PC-SAMPLE, last reported) ---'
$cl | Select-String -Pattern 'PC-SAMPLE entries=' -SimpleMatch | Select-Object -Last 1 | ForEach-Object { "  $($_.Line.Trim())" }

Write-Output ''
Write-Output '--- 2. faults and backtraces ---'
$bt = @($el2 | Select-String -Pattern 'LogBacktrace' -SimpleMatch)
Write-Output "  backtraces: $($bt.Count)"
$bt | ForEach-Object { "    $($_.Line.Trim())" }
$un = @($el2 | Select-String -Pattern 'Unmapped ' -SimpleMatch)
Write-Output "  HW.Memory unmapped lines: $($un.Count)"
$pc4 = @($bt | Where-Object { $_.Line -match 'PC=0{14}4' })
Write-Output "  of which PC=0x4: $($pc4.Count)"

Write-Output ''
Write-Output '--- 3. BOOTGATE counter over time (first / last) ---'
$bg = @($cl | Select-String -Pattern 'BOOTGATE counter@' -SimpleMatch)
if ($bg.Count -gt 0) { "  first: $($bg[0].Line.Trim())"; "  last : $($bg[-1].Line.Trim())" }

Write-Output ''
Write-Output '--- 4. which guest ranges still fault (64 KiB buckets) ---'
$h = @{}
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $a = [convert]::ToUInt64($Matches[2], 16)
    if ($a -ge 0x100000000 -and $a -lt 0x1000400000) {
      $g = $a - 0x100000000
      $k = '{0:X8}' -f ($g -band 0xFFFF)
      if ($h.ContainsKey($k)) { $h[$k]++ } else { $h[$k] = 1 }
    }
  }
}
if ($h.Count -eq 0) { Write-Output '  none -- no guest-arena faults at all' }
else { $h.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 10 | ForEach-Object { "  page-bucket {0}  {1,7} events" -f $_.Key, $_.Value } }

Write-Output ''
Write-Output '--- 5. heartbeat trace: what did the guest log, over the run? ---'
Write-Output "  trace log lines: $($tl.Count)"
$marks = @($tl | Select-String -Pattern 'MARK ' -SimpleMatch)
Write-Output "  MARK lines: $($marks.Count)"
$marks | Select-Object -First 4 | ForEach-Object { "    $($_.Line.Trim())" }
$marks | Select-Object -Last 4 | ForEach-Object { "    $($_.Line.Trim())" }
Write-Output '  --- last 12 non-"alive" trace lines ---'
$tl | Where-Object { $_ -notmatch '^alive ' } | Select-Object -Last 12 | ForEach-Object { "    $($_.Trim())" }
Write-Output ''
Write-Output "outdir: $($dir.FullName)"
