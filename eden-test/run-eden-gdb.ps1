# run-eden-gdb.ps1
#   Boot an NRO under Eden with the gdbstub enabled, then hang lldb on it to
#   capture the instruction pointer at the fault.
#
#   Usage:
#     powershell -ExecutionPolicy Bypass -File run-eden-gdb.ps1 -Nro <path> [-SettleSec 12] [-N 1]
#
#   Why lldb and not gdb: no gdb exists on this machine or in the docker
#   builder image, but llvm-20.1.8 ships lldb and lldb speaks the gdb remote
#   protocol, which is exactly what Eden's gdbstub offers.
#
#   The NRO is not an ELF, so no symbols are loaded; we dump registers, the
#   instruction stream at $pc, and a chunk of the stack, then symbolicate the
#   raw addresses offline against the pre-elf2nro ELF with llvm-nm.

param(
  [Parameter(Mandatory = $true)][string]$Nro,
  [int]$SettleSec = 12,
  [int]$TimeoutSec = 180
)

$ErrorActionPreference = 'Continue'
$Eden   = 'E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo'
$Cli    = Join-Path $Eden 'eden-cli.exe'
$Lldb   = 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\toolchain\llvm-20.1.8\bin\lldb.exe'
$Out    = 'E:\AI\FH1_SWITCH\eden-test\gdb-runs'
$EdenLog= Join-Path $Eden 'user\log\eden_log.txt'

if (-not (Test-Path -LiteralPath $Nro)) { Write-Output "FAIL: no NRO at $Nro"; exit 2 }
if (-not (Test-Path -LiteralPath $Lldb)) { Write-Output "FAIL: no lldb at $Lldb"; exit 2 }
New-Item -ItemType Directory -Force -Path $Out | Out-Null

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$tag   = [System.IO.Path]::GetFileNameWithoutExtension($Nro)
$dir   = Join-Path $Out "$tag-$stamp"
New-Item -ItemType Directory -Force -Path $dir | Out-Null

# enable the stub and friends
& python 'E:\AI\FH1_SWITCH\eden-test\patch_eden_debug.py' | Out-Null

# --- clean slate ---------------------------------------------------------
Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue |
  ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 500
if (Test-Path -LiteralPath $EdenLog) { Remove-Item -LiteralPath $EdenLog -Force -ErrorAction SilentlyContinue }

# --- launch the guest, fully detached so it survives this script ---------
$so = Join-Path $dir 'eden_stdout.txt'
$se = Join-Path $dir 'eden_stderr.txt'
$proc = Start-Process -FilePath $Cli -ArgumentList "`"$Nro`"" -WorkingDirectory $Eden `
        -RedirectStandardOutput $so -RedirectStandardError $se -PassThru -WindowStyle Hidden
Write-Output "eden-cli pid=$($proc.Id)  settling ${SettleSec}s before attach..."
Start-Sleep -Seconds $SettleSec

if ($proc.HasExited) {
  Write-Output "NOTE: eden-cli already exited (rc=$($proc.ExitCode)) -- gdbstub window closed"
}

# --- attach lldb ---------------------------------------------------------
$cmds = Join-Path $dir 'lldb-cmds.txt'
$got  = Join-Path $dir 'lldb-out.txt'
$script = @"
gdb-remote localhost:6543
info registers
x/8i `$pc
x/64gx `$sp
bt all
detach
quit
"@
[System.IO.File]::WriteAllText($cmds, $script)

Write-Output "attaching lldb to localhost:6543 ..."
$p = Start-Process -FilePath $Lldb -ArgumentList @('-b', '-s', $cmds) `
        -RedirectStandardOutput $got -RedirectStandardError (Join-Path $dir 'lldb-err.txt') `
        -PassThru -WindowStyle Hidden
$null = $p.WaitForExit(90000)
if (-not $p.HasExited) { try { $p.Kill() } catch {} }

Write-Output ""
Write-Output "================ lldb output ================"
if (Test-Path -LiteralPath $got) { Get-Content -LiteralPath $got }
$le = Join-Path $dir 'lldb-err.txt'
if ((Test-Path -LiteralPath $le) -and (Get-Item -LiteralPath $le).Length -gt 0) {
  Write-Output "---- lldb stderr ----"; Get-Content -LiteralPath $le
}

# --- leave the emulator alive a bit so it can flush, then reap -----------
Start-Sleep -Seconds 2
if (Test-Path -LiteralPath $EdenLog) { Copy-Item -LiteralPath $EdenLog -Destination (Join-Path $dir 'eden_log.RUN.txt') -Force }
Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue |
  ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }

Write-Output ""
Write-Output "outdir: $dir"
if (Test-Path -LiteralPath (Join-Path $dir 'eden_log.RUN.txt')) {
  Write-Output "---- last 25 eden log lines ----"
  Get-Content -LiteralPath (Join-Path $dir 'eden_log.RUN.txt') | Select-Object -Last 25
}
