# Is the fault storm self-inflicted by Eden's own logging?
#
# Measured on pgate-20261005-104920, a 150 s run:
#   BOOTGATE table lines (= one per heartbeat) : 0
#   POINTERS-TOTALS lines                      : 1
#   PC-SAMPLE entries                          : 794   guest function calls in 150 s
# One heartbeat in 150 seconds.  The guest is not slowly grinding, it is nearly frozen,
# and every instrument on the heartbeat therefore only ever sees the first second --
# which is the handover's old 0.1 lesson ("our instruments covered ~16 s of 300 s"),
# still true.
#
# The suspect is Eden's own log, not the guest.  The run emits ~265
# "Unmapped Read32" lines per second, and run-eden-nro.ps1 has always passed
# -LogFilter '*:Info,HW.Memory:Critical' to suppress them -- yet every run log still
# contains them, because Eden REWRITES its own ini at startup (config.cpp:77
# WriteToIni, t=0.010868) before honouring anything set in the file.  So that
# parameter has never worked, and every run has been paying for ~265 line writes a
# second.
#
# The ini being READ-ONLY does stick -- proven during the gdbstub attempt, where
# use_gdbstub=true survived until the process was killed while every other value did
# not.  So: patch the filter, mark the file read-only, run.
#
# Acceptance (this is a hypothesis test, not a build):
#   A. heartbeats in 60 s must go UP, by a lot.  The claim being tested is that the
#      logging cost is what's starving the heartbeat.
#   B. HW.Memory lines in the run log must be ~0, i.e. the filter actually took.
#   C. guest function calls (PC-SAMPLE entries) must go up by a similar factor.
#   D. the SD-card data files (which the guest writes) must still appear, so we are
#      not merely running a shorter or crashed session.
# If B fails the filter is not taking and nothing else here means anything.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$Eden = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo'
$Conf = Join-Path $Eden 'user\config\sdl2-config.ini'
$Nro  = Join-Path $Eden 'user\sdmc\switch\fh1\fh1-switch.nro'
$outRoot = Join-Path $Root 'eden-test\runs'
$LogFilter = '*:Info,HW.Memory:Critical'
$TimeoutSec = 60
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}

Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue |
  ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 600

# --- patch, then make it stick ---------------------------------------------
& 'C:\Users\L\AppData\Local\Microsoft\WindowsApps\python.exe' (Join-Path $Root 'eden-test\patch_eden_debug.py') | Out-Null
$text = [System.IO.File]::ReadAllText($Conf)
$text = [regex]::Replace($text, 'log_filter=(?:"[^"]*"|[^\r\n]*)', 'log_filter="' + $LogFilter + '"')
[System.IO.File]::WriteAllText($Conf, $text)
attrib -R $Conf 2>$null
attrib +R $Conf
$check = [regex]::Match([System.IO.File]::ReadAllText($Conf), '(?m)^log_filter=(?!default=)([^\r\n]*)')
Write-Output ("log_filter now = {0}   read-only = {1}" -f $check.Groups[1].Value, (Get-Item -LiteralPath $Conf).IsReadOnly)
if ($check.Groups[1].Value -notmatch [regex]::Escape($LogFilter)) {
  Write-Output 'STOP: the filter did not take; running would answer nothing'
  attrib -R $Conf 2>$null
  exit 2
}

& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $Nro -TimeoutSec $TimeoutSec -Tag 'nofaultlog' 2>&1 |
    Select-String -Pattern 'verdict :|outdir  :' | ForEach-Object { $_.Line }
attrib -R $Conf 2>$null

$dir = @(Get-ChildItem -LiteralPath $outRoot -Directory -Filter 'nofaultlog-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 3 }
Write-Output "  run dir: $($dir.Name)"

$el  = Join-Path $dir.FullName 'eden_log.RUN.txt'
$cen = Join-Path $dir.FullName 'fh1_call_census.log'
$gp  = Join-Path $dir.FullName 'fh1_guest_gap.log'
$el2 = if (Test-Path -LiteralPath $el)  { [System.IO.File]::ReadAllLines($el) }  else { @() }
$cl  = if (Test-Path -LiteralPath $cen) { [System.IO.File]::ReadAllLines($cen) } else { @() }
$gl  = if (Test-Path -LiteralPath $gp)  { [System.IO.File]::ReadAllLines($gp) }  else { @() }

$hw = @($el2 | Select-String -Pattern 'Unmapped ' -SimpleMatch)
$beats = @($gl | Select-String -Pattern 'POINTERS-TOTALS' -SimpleMatch)
$pc = @($cl | Select-String -Pattern 'PC-SAMPLE entries=' -SimpleMatch)
$tables = @($gl | Select-String -Pattern 'GAP-PAGETABLE TOTALS' -SimpleMatch)
Write-Output ''
Write-Output "  HW.Memory lines in run log : $($hw.Count)   (was ~22,689 in 150 s)"
Write-Output "  heartbeats (POINTERS-TOTALS): $($beats.Count)"
Write-Output "  page tables printed         : $($tables.Count)"
$pc | Select-Object -First 1 | ForEach-Object { "  $($_.Line.Trim())" }

# Baseline: pgate-20261005-104920, 150 s -> 1 beat, 794 calls, 22689 HW.Memory lines.
Note ($beats.Count -ge 10) "A: heartbeats in ${TimeoutSec}s >= 10 (baseline: 1 beat in 150 s)"
Note ($hw.Count -le 50) "B: HW.Memory lines in the run log are ~0 (got $($hw.Count)) -- the filter took"
$entries = 0
if ($pc.Count -gt 0 -and $pc[0].Line -match 'entries=(\d+)') { $entries = [int]$Matches[1] }
Note ($entries -gt 794) "C: guest function calls rose above the 794 baseline (got $entries)"
Note ((Test-Path -LiteralPath $gp)) "D: the SD-card gap log exists, so the guest really ran"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'FAULT-LOG HYPOTHESIS CONFIRMED'; exit 0 }
Write-Output "$($fails.Count) FAILED -- the logging cost is not what starved the heartbeat"
$fails | ForEach-Object { "  - $_" }
exit 1
