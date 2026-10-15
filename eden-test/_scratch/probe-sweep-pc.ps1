# Boot the NRO under Eden with the gdbstub on, wait until the guest is provably in
# the unmapped-memory sweep, then read the host PC and say whose code it is.
#
# Why a separate driver: eden-test/run-eden-gdb.ps1 hangs lldb on the stub, and
# lldb does not run on this machine (liblldb.dll is missing dependencies; 0xC0000135,
# which is why eden-test/gdb-runs has nothing newer than 2026-09-30).  eden-test/
# gdb_remote.py speaks the same protocol in pure Python with no native deps, so this
# driver uses that instead.
#
# The settle time matters.  Four separate runs put the start of the sweep at t=23.4,
# 36.4, 42.6 and ~60 s depending on how much the guest managed before reaching it, so
# attaching at the old default of 12 s would sample the boot, not the sweep.  This
# checks the Eden log for an actual sweep fault before attaching, and only then reads
# the PC -- so the number reported is provably taken while the sweep is running rather
# than at some arbitrary moment.
$ErrorActionPreference = 'Continue'
$Root   = 'E:\AI\FH1_SWITCH'
$Eden   = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo'
$Cli    = Join-Path $Eden 'eden-cli.exe'
$Conf   = Join-Path $Eden 'user\config\sdl2-config.ini'
$Log    = Join-Path $Eden 'user\log\eden_log.txt'
$Out    = Join-Path $Root 'eden-test\gdb-runs'
$Nro    = Join-Path $Eden 'user\sdmc\switch\fh1\fh1-switch.nro'

# What counts as "the guest is sweeping": an Unmapped Read32 whose address has the
# 0x1... form (host base 0x100000000 + guest) and whose guest part is above
# 0x30024000, i.e. past the last page the host ever granted.
$SWEEP_LO = 0x30024000
$SWEEP_HI = 0x30080000

if (-not (Test-Path -LiteralPath $Nro)) { Write-Output "FAIL: no NRO at $Nro"; exit 2 }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dir   = Join-Path $Out "sweeppc-$stamp"
New-Item -ItemType Directory -Force -Path $dir | Out-Null

# --- turn the stub on -------------------------------------------------------
# Use the tree's own tool.  A previous session already worked out which switches
# matter and encoded the section-aware byte-level patching in
# eden-test/patch_eden_debug.py; an earlier revision of this script rolled its own
# inline regex, printed "config: gdbstub enabled", and then got ConnectionRefused --
# the write never took.  The lesson is the same one 0W.3 records about build paths:
# "symbol X does not exist" is a statement about the path you just used.
& 'C:\Users\L\AppData\Local\Microsoft\WindowsApps\python.exe' `
    (Join-Path $Root 'eden-test\patch_eden_debug.py')

# Read it back and print the two lines that decide whether this run is worth doing.
# A patcher that reports success and does not take is indistinguishable from one that
# was never run, so the value is verified, not assumed.
$raw = [System.IO.File]::ReadAllText($Conf)
foreach ($k in 'use_gdbstub','gdbstub_port','cpuopt_ignore_memory_aborts') {
  $m = [regex]::Match($raw, "(?m)^$([regex]::Escape($k))=(?!default=)([^\r\n]*)")
  Write-Output ("  readback {0,-28} = {1}" -f $k, $(if ($m.Success) { $m.Groups[1].Value } else { '<ABSENT>' }))
}
if ($raw -notmatch '(?m)^use_gdbstub=(?!default=)true') {
  Write-Output 'STOP: use_gdbstub did not take -- attaching would just be refused again'
  exit 4
}

# --- clean slate ------------------------------------------------------------
Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue |
  ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 600
if (Test-Path -LiteralPath $Log) { Remove-Item -LiteralPath $Log -Force -ErrorAction SilentlyContinue }

$proc = Start-Process -FilePath $Cli -ArgumentList "`"$Nro`"" -WorkingDirectory $Eden `
        -RedirectStandardOutput (Join-Path $dir 'eden_stdout.txt') `
        -RedirectStandardError  (Join-Path $dir 'eden_stderr.txt') `
        -PassThru -WindowStyle Hidden
Write-Output "eden-cli pid=$($proc.Id)"

# --- wait for the sweep to actually be happening ----------------------------
$deadline = (Get-Date).AddSeconds(240)
$seenAt = $null
$guestAddr = $null
while ((Get-Date) -lt $deadline) {
  Start-Sleep -Seconds 5
  if ($proc.HasExited) { Write-Output "eden-cli exited rc=$($proc.ExitCode)"; break }
  if (-not (Test-Path -LiteralPath $Log)) { continue }
  $hits = @(Select-String -LiteralPath $Log -Pattern 'Unmapped Read32 @ 0x00000001' -SimpleMatch |
            Select-Object -Last 400)
  foreach ($h in $hits) {
    if ($h.Line -match 'Unmapped Read32 @ 0x([0-9A-Fa-f]{16})') {
      $addr = [convert]::ToUInt64($Matches[1], 16)
      $g = $addr - 0x100000000
      if ($g -ge $SWEEP_LO -and $g -lt $SWEEP_HI) { $guestAddr = $g; break }
    }
  }
  if ($guestAddr -ne $null) { $seenAt = (Get-Date); break }
}
if ($guestAddr -eq $null) {
  Write-Output 'FAIL: no sweep fault seen within 240 s -- not attaching, because a PC'
  Write-Output '      sampled outside the sweep would answer a different question'
  Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue |
    ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
  exit 3
}
Write-Output ("sweep confirmed: guest 0x{0:X8} is being read (seen after {1:N0}s of wall)" -f `
              $guestAddr, ((Get-Date) - $proc.StartTime).TotalSeconds)

# --- read the host PC -------------------------------------------------------
& 'C:\Users\L\AppData\Local\Microsoft\WindowsApps\python.exe' `
    (Join-Path $Root 'eden-test\sweep-pc-probe.py') $dir 2>&1

Start-Sleep -Seconds 1
if (Test-Path -LiteralPath $Log) {
  Copy-Item -LiteralPath $Log -Destination (Join-Path $dir 'eden_log.RUN.txt') -Force
}
Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue |
  ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
Write-Output ""
Write-Output "outdir: $dir"
