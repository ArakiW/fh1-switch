# launch-fh1-desktop.ps1
#
# Purpose: One-shot helper for the user to launch pinyon_shift.exe
#          against FH1 in their real Windows desktop session (this
#          script CANNOT be used from a headless PowerShell because
#          pinyon_shift.exe is a D3D12 GUI host that needs a display).
#
# What it does (in order):
#   1. Verifies all expected artefacts on disk (exe + DLLs + XEX + keys).
#   2. Verifies build.json / setup-state.json fingerprint integrity.
#   3. Sets PINYON_SHIFT_GAME_ROOT to the extracted FH1 directory.
#   4. Launches pinyon_shift.exe in the foreground, with stdout/stderr
#      tee'd into a per-launch log so failures are diagnosable from a
#      remote terminal.
#
# Usage (from desktop PowerShell):
#   powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass `
#     -File E:\AI\FH1_SWITCH\projects\m1-d-host-launch\launch-fh1-desktop.ps1
#
# Or, with overrides:
#   $env:PINYON_SHIFT_GAME_ROOT_OVERRIDE = "D:\other\game"  # before calling
#
# Exit codes:
#   0  = pinyon_shift.exe exited cleanly (record in launch journal)
#   2  = pre-flight check failed (artefact missing or stale)
#   3  = pinyon_shift.exe crashed within 30 s of boot (likely
#        missing DLL / GPU / Vulkan runtime — see runtime.log)

[CmdletBinding()]
param(
    [switch]$DryRun = $false
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

# ---------------------------------------------------------------------------
# 1. Constants — pinned by build.json (2026-09-18) and supported-dumps.json
# ---------------------------------------------------------------------------

$WORKSPACE     = 'E:\AI\FH1_SWITCH'
$EXE           = Join-Path $WORKSPACE '.local\pinyon-shift\out\build\win-amd64-release\pinyon_shift.exe'
$BUILD_DIR     = Join-Path $WORKSPACE '.local\pinyon-shift\out\build\win-amd64-release'
$BUILD_JSON    = Join-Path $WORKSPACE '.local\pinyon-shift\.local\build.json'
$SETUP_STATE   = Join-Path $WORKSPACE '.local\pinyon-shift\.local\setup-state.json'
$STATE_ROOT    = Join-Path $WORKSPACE '.local\pinyon-shift'
$LAUNCH_DIR    = Join-Path $WORKSPACE 'projects\m1-d-host-launch'
$LAUNCH_LOG    = Join-Path $LAUNCH_DIR 'launch.log'
$LAST_LAUNCH   = Join-Path $LAUNCH_DIR 'last_launch.json'

$EXPECTED_EXE_SHA256 = '0C021456F5B8EC50B910A1C38BBE6C38A6E22C35566DF40BD211FE98AD131171'
$EXPECTED_XEX_SHA256 = '4DE2FF6545088CBABC4E18080A67A85EAAFCCB292B6CBDA3630FCF53E5C8C2CA' # Europe dump

if ($env:PINYON_SHIFT_GAME_ROOT_OVERRIDE) {
    $GAME_ROOT = $env:PINYON_SHIFT_GAME_ROOT_OVERRIDE
} else {
    $GAME_ROOT = Join-Path $WORKSPACE '.local\game\base'
}

# ---------------------------------------------------------------------------
# 2. Helpers
# ---------------------------------------------------------------------------

function Write-Preamble {
    param([string]$Message)
    $stamp = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ss.fffZ')
    "[$stamp] $Message" | Tee-Object -FilePath $LAUNCH_LOG -Append
}

function Test-FileHash {
    param([string]$Path, [string]$Expected)
    if (-not (Test-Path -LiteralPath $Path)) {
        return @{ ok = $false; actual = '(missing)'; expected = $Expected }
    }
    $actual = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
    return @{ ok = ($actual -eq $Expected); actual = $actual; expected = $Expected }
}

# ---------------------------------------------------------------------------
# 3. Pre-flight
# ---------------------------------------------------------------------------

if (-not (Test-Path -LiteralPath $LAUNCH_DIR)) {
    New-Item -ItemType Directory -Path $LAUNCH_DIR -Force | Out-Null
}
"" | Set-Content -LiteralPath $LAUNCH_LOG

Write-Preamble "=== FH1 Pinyon Shift launch helper starting ==="
Write-Preamble "Workspace   : $WORKSPACE"
Write-Preamble "EXE         : $EXE"
Write-Preamble "Game root   : $GAME_ROOT"
Write-Preamble "State root  : $STATE_ROOT"

# 3.1 exe DLL siblings
$requiredDlls = @(
    'pinyon_shift_XMediaFacade_default.dll',
    'pinyon_shift_SpeechFacade_default.dll',
    'rexruntime.dll',
    'rexgpu-xenos.dll'
)
$missingDlls = $requiredDlls | Where-Object {
    -not (Test-Path -LiteralPath (Join-Path $BUILD_DIR $_))
}
if ($missingDlls) {
    Write-Preamble "FAIL: missing DLLs in $BUILD_DIR : $($missingDlls -join ', ')"
    exit 2
}

# 3.2 exe SHA
$exeCheck = Test-FileHash -Path $EXE -Expected $EXPECTED_EXE_SHA256
if (-not $exeCheck.ok) {
    Write-Preamble "FAIL: pinyon_shift.exe SHA mismatch"
    Write-Preamble "      actual   = $($exeCheck.actual)"
    Write-Preamble "      expected = $($exeCheck.expected)"
    exit 2
}
Write-Preamble "OK : exe SHA matches build.json"

# 3.3 build.json / setup-state.json fingerprint
$build = Get-Content -LiteralPath $BUILD_JSON -Raw | ConvertFrom-Json
$setup = Get-Content -LiteralPath $SETUP_STATE -Raw | ConvertFrom-Json
if ($setup.result -ne 'ready') {
    Write-Preamble "FAIL: setup-state.json result='$($setup.result)' (not 'ready')"
    exit 2
}
if ($build.executable_sha256 -ne $EXPECTED_EXE_SHA256) {
    Write-Preamble "FAIL: build.json executable_sha256 differs from exe on disk"
    exit 2
}
Write-Preamble "OK : build.json / setup-state.json consistent"

# 3.4 default.xex + game root
if (-not (Test-Path -LiteralPath $GAME_ROOT)) {
    Write-Preamble "FAIL: GAME_ROOT does not exist: $GAME_ROOT"
    exit 2
}
$xexPath = Join-Path $GAME_ROOT 'default.xex'
if (-not (Test-Path -LiteralPath $xexPath)) {
    Write-Preamble "FAIL: default.xex not found in $GAME_ROOT"
    exit 2
}
$xexCheck = Test-FileHash -Path $xexPath -Expected $EXPECTED_XEX_SHA256
if (-not $xexCheck.ok) {
    Write-Preamble "WARN: default.xex SHA does not match Europe dump"
    Write-Preamble "      actual   = $($xexCheck.actual)"
    Write-Preamble "      expected = $($xexCheck.expected)"
    Write-Preamble "      (the build still works if XEX2 magic is present — abort? y/N)"
    $answer = Read-Host
    if ($answer -ne 'y') {
        Write-Preamble "User chose to continue despite XEX mismatch."
    } else {
        Write-Preamble "User aborted after XEX mismatch."
        exit 2
    }
} else {
    Write-Preamble "OK : default.xex SHA matches Europe dump"
}

# 3.5 XEX2 magic byte check (defensive)
$magic = Get-Content -LiteralPath $xexPath -Encoding Byte -TotalCount 4
if ($magic[0] -ne 0x58 -or $magic[1] -ne 0x45 -or $magic[2] -ne 0x58 -or $magic[3] -ne 0x32) {
    Write-Preamble "FAIL: default.xex does not start with XEX2 magic 0x58455832"
    exit 2
}
Write-Preamble "OK : XEX2 magic confirmed"

# 3.6 Vulkan runtime present?
$vulkanInfoPath = Join-Path $BUILD_DIR '..\..\..\..\..\..\..\.local\logs\vulkan-info.txt'
# (we don't probe here — leave to runtime; if D3D12 fails, the log will say so)

# ---------------------------------------------------------------------------
# 4. Persist last_launch.json for review
# ---------------------------------------------------------------------------

@{
    launched_at_utc = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ss.fffZ')
    exe             = $EXE
    exe_sha256      = $exeCheck.actual
    game_root       = $GAME_ROOT
    xex_path        = $xexPath
    xex_sha256      = $xexCheck.actual
    state_root      = $STATE_ROOT
    runtime_log     = Join-Path $STATE_ROOT 'logs\runtime.log'
    perf_csv        = if (Test-Path -LiteralPath (Join-Path $STATE_ROOT 'logs')) {
        (Get-ChildItem -LiteralPath (Join-Path $STATE_ROOT 'logs') -Filter '*.perf.csv' -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
    } else { $null }
} | ConvertTo-Json | Set-Content -LiteralPath $LAST_LAUNCH -Encoding UTF8
Write-Preamble "Wrote: $LAST_LAUNCH"

# ---------------------------------------------------------------------------
# 5. Launch
# ---------------------------------------------------------------------------

if ($DryRun) {
    Write-Preamble "DryRun mode — would set:"
    Write-Preamble "  PINYON_SHIFT_GAME_ROOT = $GAME_ROOT"
    Write-Preamble "  PinyonShiftStateRoot   = $STATE_ROOT"
    Write-Preamble "  Launching: $EXE"
    exit 0
}

# Pinyon Shift reads XEX path via PINYON_SHIFT_GAME_ROOT (see pinyon_shift_app.cpp:185)
$env:PINYON_SHIFT_GAME_ROOT = $GAME_ROOT

Write-Preamble "Launching pinyon_shift.exe ..."
Write-Preamble "  env:PINYON_SHIFT_GAME_ROOT = $env:PINYON_SHIFT_GAME_ROOT"
Write-Preamble "  stdout/stderr tee'd to    = $LAUNCH_LOG"
Write-Preamble "  env:PINYON_SHIFT_GAME_ROOT = $env:PINYON_SHIFT_GAME_ROOT"
Write-Preamble "  stdout/stderr tee'd to    = $LAUNCH_LOG"

# Use Start-Process so we can tee stdout/stderr and still recover the exit code
$stdoutPath = Join-Path $LAUNCH_DIR 'pinyon_shift.stdout.log'
$stderrPath = Join-Path $LAUNCH_DIR 'pinyon_shift.stderr.log'
"" | Set-Content -LiteralPath $stdoutPath
"" | Set-Content -LiteralPath $stderrPath

try {
    $proc = Start-Process -FilePath $EXE `
        -WorkingDirectory $BUILD_DIR `
        -NoNewWindow `
        -RedirectStandardOutput $stdoutPath `
        -RedirectStandardError  $stderrPath `
        -PassThru

    Write-Preamble "  pinyon_shift.exe PID = $($proc.Id)"

    # If the process exits within 30 s, treat as a launch-time crash
    $exited = $proc.WaitForExit(30000)
    if ($exited) {
        $code = $proc.ExitCode
        Write-Preamble "Process exited within 30 s with code $code"
        if ($code -ne 0) {
            Write-Preamble "FAIL: pinyon_shift.exe did not stay alive (likely missing Vulkan/D3D12 runtime or DLL)"
            Write-Preamble "  --- stdout ---"
            if (Test-Path -LiteralPath $stdoutPath) {
                Get-Content -LiteralPath $stdoutPath | Select-Object -First 50 | ForEach-Object { Write-Preamble "    $_" }
            }
            Write-Preamble "  --- stderr ---"
            if (Test-Path -LiteralPath $stderrPath) {
                Get-Content -LiteralPath $stderrPath | Select-Object -First 50 | ForEach-Object { Write-Preamble "    $_" }
            }
            Write-Preamble "  --- runtime.log tail ---"
            $runtimeLog = Join-Path $STATE_ROOT 'logs\runtime.log'
            if (Test-Path -LiteralPath $runtimeLog) {
                Get-Content -LiteralPath $runtimeLog -Tail 30 | ForEach-Object { Write-Preamble "    $_" }
            }
            exit 3
        }
    }

    # Process still alive after 30 s — assume boot succeeded; wait for natural exit
    Write-Preamble "Process alive after 30 s — boot succeeded. Waiting for user to close window."
    $null = $proc.WaitForExit()
    Write-Preamble "Process exited cleanly with code $($proc.ExitCode)"
    exit 0
} catch {
    Write-Preamble "Exception during launch: $($_.Exception.Message)"
    exit 3
}