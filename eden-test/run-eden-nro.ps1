<#
  run-eden-nro.ps1 -- launch an NRO under Eden's headless CLI, capture all output.

  Usage:
    powershell -ExecutionPolicy Bypass -File run-eden-nro.ps1 -Nro <path> [-TimeoutSec 90] [-Tag name]

  Notes
  * Pure ASCII on purpose: PowerShell 5.1 decodes .ps1 as GBK, so any CJK here
    would corrupt paths.
  * Rotates user\log\eden_log.txt before each run so the guest's own startup
    output is not buried in the previous run's tail.
  * Kills any leftover eden process first; two instances fight over the
    config dir and the second one silently dies.
#>
param(
  [Parameter(Mandatory = $true)][string]$Nro,
  [int]$TimeoutSec = 90,
  [string]$Tag = "",
  # Pass -LogFilter to widen what the emulator itself records. The default keeps
  # HW.Memory quiet because an unbacked guest page makes the emulator log one
  # line per access (2.5 MB in one run, which buries everything else). That
  # default is also a trap when hunting for something the emulator only reports
  # at Debug: a filtered-out line looks exactly like a line nobody wrote.
  [string]$LogFilter = '*:Info,HW.Memory:Critical',
  # Set to $false to make the emulator log a host backtrace for every access to
  # an unbacked guest page.
  #
  # MEASURED 2026-10-07, and it does NOT do what this comment used to claim.
  # The old text said "This is the only channel that names the responsible
  # code."  Run bt-20261007-174832 with -IgnoreMemoryAborts false produced
  # 9,378 log lines containing ZERO backtrace lines.  The flag changes which
  # unmapped accesses get reported -- the reported address family changed from
  # base+{0x00..0x48} to a startup-only Read64/Write64=1 pair at 0x1113DDD70 --
  # but it emits no stack on this Eden build (v0.2.1-pgo, binary distribution).
  #
  # So: do NOT plan a hunt around this parameter.  The premise below was
  # inherited from an earlier session and never re-measured; a comment that
  # promises a capability the tool does not have is worse than no comment,
  # because the next reader spends a full run discovering it does not work.
  # If you re-test it, record the result here with the run name.
  [string]$IgnoreMemoryAborts = 'true'
)

$ErrorActionPreference = 'Continue'
$Eden = 'E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo'
$Cli  = Join-Path $Eden 'eden-cli.exe'
$Out  = 'E:\AI\FH1_SWITCH\eden-test\runs'
$Log  = Join-Path $Eden 'user\log\eden_log.txt'
$Conf = Join-Path $Eden 'user\config\sdl2-config.ini'

if (-not (Test-Path -LiteralPath $Nro)) { Write-Output "FAIL: no NRO at $Nro"; exit 2 }
if (-not (Test-Path -LiteralPath $Cli))  { Write-Output "FAIL: no eden-cli at $Cli";  exit 2 }
New-Item -ItemType Directory -Force -Path $Out | Out-Null

# Eden rewrites sdl2-config.ini on exit and drops log_filter back to "*:Info",
# so it is re-applied here rather than by hand, every run.
if (Test-Path -LiteralPath $Conf) {
  $text = [System.IO.File]::ReadAllText($Conf)
  $want = 'log_filter="' + $LogFilter + '"'
  if ($text -notmatch [regex]::Escape($want)) {
    $text = [regex]::Replace($text, 'log_filter=(?:"[^"]*"|[^\r\n]*)', $want)
    [System.IO.File]::WriteAllText($Conf, $text)
    Write-Output "config: log_filter set -> $want"
  }
  $want2 = 'cpuopt_ignore_memory_aborts=' + $IgnoreMemoryAborts
  if ($text -notmatch [regex]::Escape($want2)) {
    $text = [regex]::Replace($text, 'cpuopt_ignore_memory_aborts=(true|false)', $want2)
    [System.IO.File]::WriteAllText($Conf, $text)
    Write-Output "config: cpuopt_ignore_memory_aborts set -> $want2"
  }
}

if ($Tag -eq "") { $Tag = [System.IO.Path]::GetFileNameWithoutExtension($Nro) }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dir   = Join-Path $Out "$Tag-$stamp"
New-Item -ItemType Directory -Force -Path $dir | Out-Null

# --- clean slate ---------------------------------------------------------
Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue | ForEach-Object {
  Write-Output "killing stale pid $($_.Id) $($_.ProcessName)"
  Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 400
if (Test-Path -LiteralPath $Log) {
  Copy-Item -LiteralPath $Log -Destination (Join-Path $dir 'eden_log.PRIOR.txt') -Force
  # Rotation must be LOUD. Eden holds its log open, and a Remove-Item that
  # quietly fails leaves the next run appending to the previous one's lines --
  # which then makes a run that died after one second look like it ran for
  # twenty, because the old tail is still in the file. That is not a cosmetic
  # problem: every progress number read out of this log is wrong.
  Remove-Item -LiteralPath $Log -Force -ErrorAction Stop
}
if (Test-Path -LiteralPath $Log) {
  Write-Output "FAIL: could not remove $Log -- the next run's log would be"
  Write-Output "      contaminated with this one's lines. Close any eden process and retry."
  exit 3
}
# A marker written before launch. After the run, exactly ONE session banner may
# appear in eden_log.RUN.txt; more than one means the rotation failed anyway.
$rotationMarker = Join-Path $dir 'ROTATION-OK.txt'
"rotated at $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')" | Set-Content -LiteralPath $rotationMarker

$so = Join-Path $dir 'stdout.txt'
$se = Join-Path $dir 'stderr.txt'

# --- launch --------------------------------------------------------------
# Redirect through cmd rather than BeginOutputReadLine. The event-based version
# reported 0 chars for every run, including the title's own console prints, so
# stderr was invisible -- and stderr is the only channel rex::FatalError writes
# the assertion text to. A capture that silently returns nothing is worse than
# no capture, because it looks like the program printed nothing.
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName         = $env:ComSpec
$psi.Arguments        = '/c ""' + $Cli + '" "' + $Nro + '" 1>"' + $so + '" 2>"' + $se + '""'
$psi.WorkingDirectory = $Eden
$psi.UseShellExecute  = $false
$proc = [System.Diagnostics.Process]::Start($psi)

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$exited = $proc.WaitForExit($TimeoutSec * 1000)
$sw.Stop()

if (-not $exited) {
  Write-Output "TIMEOUT after ${TimeoutSec}s -- killing"
  # $proc is the cmd wrapper, and killing cmd does NOT kill eden-cli. The
  # emulator then survives the run, keeps the guest alive, and holds its log
  # open -- which silently breaks the next run's rotation. Kill the tree and
  # then sweep by name, which is the only thing that actually works here.
  try { & taskkill /PID $proc.Id /T /F 2>&1 | Out-Null } catch {}
  try { $proc.Kill() } catch {}
  $null = $proc.WaitForExit(5000)
  Start-Sleep -Milliseconds 500
  $left = Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue
  if ($left) {
    $left | ForEach-Object { Write-Output "  still alive: $($_.ProcessName) pid=$($_.Id) - killing" }
    $left | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
    Start-Sleep -Milliseconds 800
  }
  $still = Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue
  if ($still) {
    Write-Output "  WARNING: emulator processes survived: $($still.ProcessName -join ',')"
    Write-Output "           the next run's log rotation will fail until they exit"
  } else {
    Write-Output "  emulator process tree is gone"
  }
  $verdict = 'TIMEOUT'
} else {
  $verdict = "EXIT=$($proc.ExitCode)"
}

Start-Sleep -Milliseconds 500

# --- collect -------------------------------------------------------------
$outText = ''
$errText = ''
if (Test-Path -LiteralPath $so) { $outText = [System.IO.File]::ReadAllText($so) }
if (Test-Path -LiteralPath $se) { $errText = [System.IO.File]::ReadAllText($se) }
if (Test-Path -LiteralPath $Log) {
  Copy-Item -LiteralPath $Log -Destination (Join-Path $dir 'eden_log.RUN.txt') -Force
}

# Archive the title's own logs too, and this is not optional bookkeeping.
#
# fh1_switch_main_extdata.cpp opens sdmc:/fh1_imports.log with "w", so every run
# DESTROYS the previous run's import record, and nothing here used to copy it
# aside. The consequence is not a lost convenience: it is that every number this
# harness ever produced became permanently unre-checkable. An audit of the
# "imports froze at 74,345" claim had to conclude "not obtainable" -- not because
# the log was wrong, but because the artifact that would settle it had been
# overwritten roughly a hundred times and never saved. A measurement you cannot
# re-derive is indistinguishable from a measurement that was wrong.
foreach ($name in @('fh1_imports.log','fh1_crash.log','fh1_trace.log','fh1_deko3d.log','fh1_hostptr_scan.log','fh1_critsec.log','fh1_handle_census.log','fh1_waiter_search.log','fh1_guest_gap.log','fh1_call_census.log')) {
  $src = Join-Path "$Eden\user\sdmc" $name
  if (Test-Path -LiteralPath $src) {
    $sz = (Get-Item -LiteralPath $src).Length
    Copy-Item -LiteralPath $src -Destination (Join-Path $dir $name) -Force
    Write-Output "archived $name ($sz B)"
  }
}

Write-Output "=================================================="
Write-Output "tag     : $Tag"
Write-Output "nro     : $Nro"
Write-Output "sizeMB  : $([math]::Round((Get-Item -LiteralPath $Nro).Length/1MB,2))"
Write-Output "verdict : $verdict   (elapsed $([math]::Round($sw.Elapsed.TotalSeconds,1))s)"
Write-Output "stdout  : $($outText.Length) chars   stderr: $($errText.Length) chars"
Write-Output "outdir  : $dir"
Write-Output "=================================================="
Write-Output "---- stdout ----"
Write-Output $outText
Write-Output "---- stderr ----"
Write-Output $errText
Write-Output "---- eden_log ----"
if (Test-Path -LiteralPath (Join-Path $dir 'eden_log.RUN.txt')) {
  Get-Content -LiteralPath (Join-Path $dir 'eden_log.RUN.txt') | Select-Object -Last 60
} else {
  Write-Output "(no eden_log.txt was written)"
}
