<#
  run-facade-acceptance.ps1 -- run the trace NRO under Eden and decide, from the
  captured logs alone, whether the two facades were actually wired in.

  The pass/fail question this exists to answer is narrow and was previously
  answered by eyeballing 600 lines: did the guest get past 0x88050388?

  Usage:
    powershell -ExecutionPolicy Bypass -File run-facade-acceptance.ps1 `
      -Nro <path> [-TimeoutSec 120] [-Tag name]

  Verdict logic, in order:
    BUILD-OK  the title reported both facades loaded
    WIRED-OK  both facades registered every one of their functions
    ADVANCED  the guest got past the facade and died somewhere new
    NO-CHANGE the facade never engaged; this is the old failure
#>
param(
  [Parameter(Mandatory = $true)][string]$Nro,
  [int]$TimeoutSec = 120,
  [string]$Tag = "facade-accept"
)

$ErrorActionPreference = 'Continue'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$run  = Join-Path $here 'run-eden-nro.ps1'

Write-Host "=== running Eden ==="
& powershell -ExecutionPolicy Bypass -File $run -Nro $Nro -TimeoutSec $TimeoutSec -Tag $Tag \
  2>&1 | Out-String -Width 400 | Write-Host

$runs = Join-Path $here 'runs'
$dir  = Get-ChildItem -LiteralPath $runs -Directory -Filter "$Tag-*" |
        Sort-Object Name -Descending | Select-Object -First 1
if (-not $dir) { Write-Host "FAIL: no run directory for tag $Tag"; exit 2 }
Write-Host ""
Write-Host "=== run dir: $($dir.FullName) ==="

# --- is this log even from ONE run? -----------------------------------------
# Eden keeps its log file open, so a rotation that silently fails makes the next
# run append to the previous one's lines. The symptom is a run that died after
# one second still showing twenty seconds of activity. Check the session banner
# count and the timestamp span before reading any progress number out of it.
$runLog = Join-Path $dir.FullName 'eden_log.RUN.txt'
if (Test-Path -LiteralPath $runLog) {
  $banners = @(Select-String -LiteralPath $runLog -Pattern 'Eden Version:' -SimpleMatch)
  $lines   = @(Get-Content -LiteralPath $runLog)
  $firstTs = if ($lines.Count -gt 0) { ([regex]::Match($lines[0], '^\[\s*([0-9.]+)\]')).Groups[1].Value } else { '?' }
  $lastTs  = if ($lines.Count -gt 0) { ([regex]::Match($lines[-1],  '^\[\s*([0-9.]+)\]')).Groups[1].Value } else { '?' }
  Write-Host ("--- 0. log sanity: {0} lines, {1} session banner(s), ts {2} -> {3} ---" -f `
              $lines.Count, $banners.Count, $firstTs, $lastTs)
  if ($banners.Count -ne 1) {
    Write-Host "    *** CONTAMINATED: $($banners.Count) session banners, expected exactly 1."
    Write-Host "    *** Progress numbers read from this log are NOT trustworthy."
  }
} else {
  Write-Host "--- 0. log sanity: eden_log.RUN.txt is MISSING ---"
}

# fh1_trace.log carries the title's own marks; the crash log carries the
# process-level verdicts; the import ring is exported at atexit.
$trace = 'E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_trace.log'
$crash = 'E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_crash.log'

function Get-Lines([string]$path, [string]$pattern) {
  if (-not (Test-Path -LiteralPath $path)) { return @() }
  return @(Select-String -LiteralPath $path -Pattern $pattern -ErrorAction SilentlyContinue |
           ForEach-Object { $_.Line })
}

Write-Host ""
Write-Host "--- 1. facade blobs loaded by the title ---"
Get-Lines $trace 'facade' | ForEach-Object { Write-Host "    $_" }

Write-Host ""
Write-Host "--- 2. recompiled-module registration ---"
Get-Lines $trace 'RegisterRecompiledModules|recompiled modules' | ForEach-Object { Write-Host "    $_" }

Write-Host ""
Write-Host "--- 3. did the guest get past 0x88050388? ---"
$trap = Get-Lines $trace 'indirect\.unregistered|function not in function table'
if ($trap.Count -eq 0) {
  Write-Host "    CLEAN - no indirect.unregistered / missing-table trap"
} else {
  Write-Host "    STILL TRAPPING ($($trap.Count) lines):"
  $trap | Select-Object -First 8 | ForEach-Object { Write-Host "      $_" }
}

Write-Host ""
Write-Host "--- 4. module load results ---"
Get-Lines $trace 'module\.load' | Select-Object -First 12 | ForEach-Object { Write-Host "    $_" }

Write-Host ""
Write-Host "--- 5. process-level verdict ---"
Get-Lines $crash '.' | Select-Object -First 20 | ForEach-Object { Write-Host "    $_" }

Write-Host ""
Write-Host "--- 6. import reach (the guest's progress proxy) ---"
$imp = 'E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_imports.log'
if (Test-Path -LiteralPath $imp) {
  # The ONLY valid progress number is the cumulative counter in the
  # "IMPORTS total=N" header. The file is a ring buffer: every heartbeat
  # appends another dump of the same rolling 257-entry tail, so the line count
  # grows with the number of heartbeats, not with guest progress, and counting
  # a name's line occurrences multiplies it by roughly the number of snapshots
  # it survives in the tail. That produced "ExCreateThread: 710 calls" for a
  # run that created seven threads, and a "188,898 vs 37,782 lines" comparison
  # between two runs that meant nothing.
  $lines = Get-Content -LiteralPath $imp
  $n = $lines.Count
  $totals = @(Select-String -LiteralPath $imp -Pattern '^IMPORTS total=(\d+)' -AllMatches |
             ForEach-Object { [int]$_.Matches[0].Groups[1].Value })
  Write-Host "    import log lines: $n  (heartbeat snapshots, NOT a progress number)"
  if ($totals.Count -ge 1) {
    $first = $totals[0]; $last = $totals[-1]
    Write-Host "    cumulative imports: first=$first  last=$last  (frozen if equal)"
    $tailTotals = $totals | Select-Object -Last 5
    Write-Host "    last 5 counters: $($tailTotals -join ', ')"
    if ($totals[-1] -eq $totals[-2]) {
      Write-Host "    >>> FROZEN: the guest stopped issuing imports."
    }
  } else {
    Write-Host "    *** no IMPORTS total= header: cannot tell progress"
  }

  # --- the actual progress signal: how many DIFFERENT calls the guest makes ---
  #
  # The cumulative counter alone cannot answer "is the guest getting anywhere".
  # A spin loop increments it forever. But the opposite trap is just as real and
  # I walked into it: the log is a RING, so when the guest stops calling imports
  # the file keeps re-emitting the same last 256 entries every heartbeat. Counting
  # distinct names in that stale ring reports a healthy-looking 44 forever.
  #
  # Measured on run hostptr-20261003-174548: 267 headers, the total changed in
  # only 11 of them (last change at header 11, ~t=12 s), and the final 256 ring
  # entries were byte-identical between the last two dumps. Every later "diverse"
  # reading was the same dead snapshot.
  #
  # So diversity is only meaningful while the total is moving. Report them
  # together and refuse to interpret a flat total as diversity.
  $hdrIdx = @(Select-String -LiteralPath $imp -Pattern '^IMPORTS total=' |
              ForEach-Object { $_.LineNumber })
  if ($hdrIdx.Count -ge 2) {
    $div = @()
    foreach ($li in $hdrIdx) {
      $end = [Math]::Min($n, $li + 256)
      $seg = if ($end -gt $li) { $lines[($li)..($end-1)] } else { @() }
      $names = @($seg | ForEach-Object { ($_ -replace '^\s*IMP\s+','').Trim() } |
                 Where-Object { $_ -and $_ -notmatch '^IMPORTS' } | Sort-Object -Unique)
      $div += $names.Count
    }
    $headAvg = if ($div.Count -ge 20) {
                  [Math]::Round((($div | Select-Object -First 20) | Measure-Object -Average).Average, 1)
                } else { 'n/a' }
    $tailAvg = if ($div.Count -ge 20) {
                  [Math]::Round((($div | Select-Object -Last 20)  | Measure-Object -Average).Average, 1)
                } else { 'n/a' }
    $moves = 0; $lastMove = -1
    for ($i = 1; $i -lt $totals.Count; $i++) {
      if ($totals[$i] -ne $totals[$i-1]) { $moves++; $lastMove = $i }
    }
    Write-Host "    distinct calls per heartbeat: first20=$headAvg  last20=$tailAvg"
    Write-Host "    headers whose total changed: $moves / $($totals.Count - 1)  (last at index $lastMove)"

    if ($moves -eq 0) {
      Write-Host "    >>> NO IMPORTS AT ALL: the guest never reached the ring."
    } elseif ($moves -le ($totals.Count - 1) * 0.25) {
      Write-Host "    >>> STOPPED CALLING: the counter moved in only $moves of"
      Write-Host "        $($totals.Count - 1) heartbeats, last at index $lastMove."
      Write-Host "        Everything after that is the SAME 256-entry ring re-emitted."
      Write-Host "        The diversity numbers above are a dead snapshot -- ignore them."
    } else {
      $last20 = @($div | Select-Object -Last 20)
      if ($last20.Count -ge 10 -and ($last20 | Where-Object { $_ -gt 2 }).Count -eq 0) {
        Write-Host "    >>> SPINNING: the last 20 heartbeats call only 2 distinct"
        Write-Host "        kernel functions, and the counter IS still moving."
        Write-Host "        (Not a deadlock: check whether enter/leave pairs balance"
        Write-Host "        and whether a thread LR still moves.)"
      }
    }
  }

  $lastHdr = ($lines | Select-String -Pattern '^IMPORTS total=' | Select-Object -Last 1).LineNumber
  if ($lastHdr) {
    Write-Host "    --- the final kernel calls, oldest to newest ---"
    $lines[$lastHdr..($lines.Count-1)] |
      ForEach-Object { $_.Trim() -replace '^IMP __imp__','' } |
      Select-Object -First 60 | ForEach-Object { Write-Host "      $_" }
  }
} else { Write-Host "    (no import ring exported)" }

Write-Host ""
Write-Host "--- 7. last 25 trace lines (where it ended) ---"
if (Test-Path -LiteralPath $trace) {
  Get-Content -LiteralPath $trace | Select-Object -Last 25 | ForEach-Object { Write-Host "    $_" }
}
