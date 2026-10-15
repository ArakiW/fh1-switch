# Headless Switch homebrew test loop (Citron).
# Self-contained on purpose: no positional-parameter binding, so it behaves the
# same whether it is invoked with -File, &, or dot-sourced.
#
# WHAT IT ANSWERS
#   Does this NRO boot? A crash-free homebrew is still running when the time
#   budget expires; an early fault exits fast with a non-zero code. That one bit
#   separates "loads and runs" from "dies at startup" for most bug classes, in
#   seconds instead of an SD-card round trip.
#
# WHAT IT CANNOT ANSWER
#   Citron does not emulate NVN, so a deko3d NRO cannot rasterise here. This
#   validates CONTAINER + BOOT + STARTUP ORDERING. Pixels still need the device.
#
# USAGE
#   .\emu-test.ps1                       list what is installed
#   .\emu-test.ps1 -Nro <file> [-Name x]  install + run + classify
#   .\emu-test.ps1 -Name <name> [-Secs 20] re-run an installed one

param(
  [string]$Nro  = '',
  [string]$Name = '',
  [int]   $Secs = 20
)
$ErrorActionPreference = 'Continue'

$citron  = 'E:\AI\AC-SWITCH\tools\citron'
$cmdExe  = Join-Path $citron 'citron-cmd.exe'
$keys    = Join-Path $citron 'user\keys\prod.keys'
$titleId = '0100000000010000'
$logDir  = Join-Path $citron 'fh1emu'

if (-not (Test-Path -LiteralPath $cmdExe)) { Write-Host "missing $cmdExe" -ForegroundColor Red; exit 1 }
if (-not (Test-Path -LiteralPath $keys))   { Write-Host "missing $keys"   -ForegroundColor Red; exit 1 }
New-Item -ItemType Directory -Force -Path $logDir | Out-Null

function Show-Installed {
  $root = Join-Path $citron "user\nand\user\Contents\$titleId"
  if (-not (Test-Path -LiteralPath $root)) { Write-Host '  (nothing installed)'; return }
  $items = Get-ChildItem -LiteralPath $root -Recurse -Filter '*.nro'
  if (-not $items) { Write-Host '  (nothing installed)'; return }
  $items | Select-Object @{n='Name';e={Split-Path $_.DirectoryName -Leaf}}, Length, LastWriteTime |
    Format-Table -AutoSize | Out-String | Write-Host
}

function Install-Nro([string]$src, [string]$name) {
  if (-not (Test-Path -LiteralPath $src)) {
    Write-Host "no such NRO: $src" -ForegroundColor Red
    return $null
  }
  $dir = Join-Path $citron "user\nand\user\Contents\$titleId\$name"
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  $dst = Join-Path $dir "$name.nro"
  Copy-Item -LiteralPath $src -Destination $dst -Force
  Write-Host ("  installed {0}  {1} B" -f $name, (Get-Item -LiteralPath $dst).Length) -ForegroundColor DarkGray
  return $dst
}

function Invoke-Nro([string]$path, [int]$budget) {
  $out = Join-Path $logDir 'run.out'
  $err = Join-Path $logDir 'run.err'
  $env:Path = "$citron;$env:Path"
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $p = Start-Process -FilePath $cmdExe -ArgumentList @('-g', "`"$path`"") `
         -WorkingDirectory $citron -RedirectStandardOutput $out `
         -RedirectStandardError $err -PassThru -WindowStyle Hidden
  $booted = -not $p.WaitForExit($budget * 1000)
  if ($booted) { try { $p.Kill(); $p.WaitForExit(5000) } catch {} }
  $sw.Stop()
  [pscustomobject]@{
    Booted    = $booted
    ExitCode  = if ($booted) { $null } else { $p.ExitCode }
    Seconds   = [math]::Round($sw.Elapsed.TotalSeconds, 1)
    Stdout    = if (Test-Path -LiteralPath $out) { Get-Content -LiteralPath $out -Raw } else { '' }
    Stderr    = if (Test-Path -LiteralPath $err) { Get-Content -LiteralPath $err -Raw } else { '' }
  }
}

function Report([object]$r) {
  Write-Host ''
  if ($r.Booted) {
    Write-Host "VERDICT: BOOTED (survived $($r.Seconds)s) - container + startup OK" -ForegroundColor Green
  } else {
    Write-Host "VERDICT: EXITED after $($r.Seconds)s, code $($r.ExitCode) - fault during startup" -ForegroundColor Red
  }
  if ($r.Stderr -and $r.Stderr.Trim()) {
    Write-Host "`n--- stderr ---"
    ($r.Stderr.Trim() -split "`r?`n") | Select-Object -Last 15 | ForEach-Object { Write-Host "  $_" }
  }
  if ($r.Stdout -and $r.Stdout.Trim()) {
    Write-Host "`n--- stdout ---"
    ($r.Stdout.Trim() -split "`r?`n") | Select-Object -Last 15 | ForEach-Object { Write-Host "  $_" }
  }
}

if ($Nro) {
  if (-not $Name) { $Name = [IO.Path]::GetFileNameWithoutExtension($Nro) }
  $path = Install-Nro $Nro $Name
  if ($path) { Report (Invoke-Nro $path $Secs) }
} elseif ($Name) {
  $path = Join-Path $citron "user\nand\user\Contents\$titleId\$Name\$Name.nro"
  if (-not (Test-Path -LiteralPath $path)) { Write-Host "not installed: $Name" -ForegroundColor Red; exit 1 }
  Report (Invoke-Nro $path $Secs)
} else {
  Show-Installed
}
