<#
  run-citron-nro.ps1 -- launch the FH1 NRO under Citron (Ryujinx fork) headless,
  capture everything, and archive the guest's own logs.

  Mirrors run-eden-nro.ps1 so the two emulators can be compared run-for-run on
  the same NRO.

  Usage:
    powershell -ExecutionPolicy Bypass -File run-citron-nro.ps1 -Nro <path> [-TimeoutSec 90] [-Tag name]

  Notes
  * Pure ASCII on purpose: PowerShell 5.1 decodes .ps1 as GBK.
  * Citron needs its own directory on PATH (Qt6/SDL2/ffmpeg DLLs live beside
    citron-cmd.exe) -- without that it dies with a loader error and no output.
  * A second instance cannot share the user dir, so any leftover process is
    killed first, exactly like the Eden runner does.
#>
param(
  [Parameter(Mandatory = $true)][string]$Nro,
  [int]$TimeoutSec = 90,
  [string]$Tag = "",
  [string]$Citron = 'E:\AI\FH1_SWITCH\tools\citron',
  # Citron's own verbosity. Ryujinx accepts --log-level=<trace|debug|info|...>
  [string]$LogLevel = 'info'
)
$ErrorActionPreference = 'Continue'

$Cli  = Join-Path $Citron 'citron-cmd.exe'
$Out  = 'E:\AI\FH1_SWITCH\eden-test\runs'
$Sdmc = Join-Path $Citron 'user\sdmc'

if (-not (Test-Path -LiteralPath $Nro)) { Write-Output "FAIL: no NRO at $Nro"; exit 2 }
if (-not (Test-Path -LiteralPath $Cli)) { Write-Output "FAIL: no citron-cmd at $Cli"; exit 2 }
New-Item -ItemType Directory -Force -Path $Out | Out-Null

if ($Tag -eq "") { $Tag = [System.IO.Path]::GetFileNameWithoutExtension($Nro) }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dir   = Join-Path $Out "cit-$Tag-$stamp"
New-Item -ItemType Directory -Force -Path $dir | Out-Null

# --- clean slate -----------------------------------------------------------
Get-Process -Name 'citron','citron-cmd' -ErrorAction SilentlyContinue | ForEach-Object {
  Write-Output "killing stale pid $($_.Id) $($_.ProcessName)"
  Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 400

# The guest opens its own logs with "w", so clear the previous run's copies
# first, otherwise a run that dies in the first second leaves the previous
# run's numbers on disk and they read as this run's.
Get-ChildItem -LiteralPath $Sdmc -Filter 'fh1_*.log' -ErrorAction SilentlyContinue |
  ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force -ErrorAction SilentlyContinue }

$so = Join-Path $dir 'stdout.txt'
$se = Join-Path $dir 'stderr.txt'

# --- launch ----------------------------------------------------------------
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName         = $Cli
$psi.Arguments        = '--log-level=' + $LogLevel + ' -g "' + $Nro + '"'
$psi.WorkingDirectory = $Citron
$psi.UseShellExecute  = $false
$psi.RedirectStandardOutput = $true
$psi.RedirectStandardError  = $true
# Citron's DLLs are beside the exe
$psi.EnvironmentVariables['PATH'] = $Citron + ';' + $env:PATH

$proc = [System.Diagnostics.Process]::Start($psi)
# Drain both pipes asynchronously; a full pipe buffer would deadlock the child.
$outTask = $proc.StandardOutput.ReadToEndAsync()
$errTask = $proc.StandardError.ReadToEndAsync()

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$exited = $proc.WaitForExit($TimeoutSec * 1000)
$sw.Stop()

if (-not $exited) {
  Write-Output "TIMEOUT after ${TimeoutSec}s -- killing"
  try { & taskkill /PID $proc.Id /T /F 2>&1 | Out-Null } catch {}
  try { $proc.Kill() } catch {}
  $null = $proc.WaitForExit(5000)
  Start-Sleep -Milliseconds 600
  $left = Get-Process -Name 'citron','citron-cmd' -ErrorAction SilentlyContinue
  if ($left) {
    $left | ForEach-Object { Write-Output "  still alive: $($_.ProcessName) pid=$($_.Id) - killing" }
    $left | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
  }
  $verdict = 'TIMEOUT'
} else {
  $verdict = "EXIT=$($proc.ExitCode)"
}

$outText = ''
$errText = ''
try { $outText = $outTask.GetAwaiter().GetResult() } catch {}
try { $errText = $errTask.GetAwaiter().GetResult() } catch {}
[System.IO.File]::WriteAllText($so, $outText)
[System.IO.File]::WriteAllText($se, $errText)

# --- archive the guest's own logs ------------------------------------------
foreach ($name in @('fh1_imports.log','fh1_crash.log','fh1_trace.log','fh1_deko3d.log',
                    'fh1_hostptr_scan.log','fh1_critsec.log','fh1_handle_census.log',
                    'fh1_waiter_search.log','fh1_guest_gap.log','fh1_call_census.log',
                    'fh1_image_82000000.bin','fh1_image.bin')) {
  $src = Join-Path $Sdmc $name
  if (Test-Path -LiteralPath $src) {
    $sz = (Get-Item -LiteralPath $src).Length
    Copy-Item -LiteralPath $src -Destination (Join-Path $dir $name) -Force
    Write-Output "archived $name ($sz B)"
  }
}

# Citron's own log, if it wrote one
$clog = Join-Path $Citron 'user\log\citron_log.txt'
if (Test-Path -LiteralPath $clog) {
  Copy-Item -LiteralPath $clog -Destination (Join-Path $dir 'citron_log.txt') -Force
  Write-Output "archived citron_log.txt"
}

Write-Output "=================================================="
Write-Output "tag     : cit-$Tag"
Write-Output "nro     : $Nro"
Write-Output "sizeMB  : $([math]::Round((Get-Item -LiteralPath $Nro).Length/1MB,2))"
Write-Output "verdict : $verdict   (elapsed $([math]::Round($sw.Elapsed.TotalSeconds,1))s)"
Write-Output "stdout  : $($outText.Length) chars   stderr: $($errText.Length) chars"
Write-Output "outdir  : $dir"
Write-Output "=================================================="
Write-Output "---- stdout (last 40) ----"
($outText -split "`r?`n") | Select-Object -Last 40 | ForEach-Object { Write-Output $_ }
Write-Output "---- stderr (last 40) ----"
($errText -split "`r?`n") | Select-Object -Last 40 | ForEach-Object { Write-Output $_ }
