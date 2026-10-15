# auto-test-eden.ps1 - 自动启动 Eden + 触发 HBL + 截屏
#
# 流程:
#   1. Kill 所有 eden 残留
#   2. Copy v3 nro 到 Eden sdmc
#   3. Start eden.exe (background)
#   4. Wait 25s 让 Eden 完整 boot 到 MainWindow
#   5. Find Eden window + SetForegroundWindow
#   6. SendKeys: 按 R 启动 HBL
#   7. Wait 5s, capture screen
#   8. SendKeys: 按 Down + A 选第一个 nro (v3)
#   9. Wait 15s 让 nro 跑 + capture screen
#  10. Kill eden, read eden_log.txt, save captures

[CmdletBinding()]
param()

$ErrorActionPreference = 'SilentlyContinue'

# Win32 helpers
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win32 {
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll", CharSet=CharSet.Auto)]
    public static extern int GetWindowText(IntPtr hWnd, System.Text.StringBuilder lpString, int nMaxCount);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr FindWindow(string lpClassName, string lpWindowName);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern int EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);
}
"@ -ErrorAction SilentlyContinue

# 1. Kill residual eden
Get-Process -Name eden -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 1000

# 2. Copy v3 nro
$src = 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v3\m3-c-fh1-shader-test-v3.nro'
$dst = 'E:\Eden\user\sdmc\switch\m3-c-fh1-shader-test-v3.nro'
Copy-Item -LiteralPath $src -Destination $dst -Force
"Copied: $((Get-Item $dst).Length) B"

# Capture helper
function Capture-Screen {
    param([string]$Path)
    Add-Type -AssemblyName System.Drawing
    Add-Type -AssemblyName System.Windows.Forms
    $bounds = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $bmp = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
    $bmp.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    "  capture: $((Get-Item $Path).Length) B -> $Path"
}

# 3. Start Eden
$out = 'E:\Eden\user\log\autoeden_out.log'
$err = 'E:\Eden\user\log\autoeden_err.log'
"" | Set-Content -LiteralPath $out
"" | Set-Content -LiteralPath $err

$proc = Start-Process -FilePath 'E:\Eden\eden.exe' -NoNewWindow `
    -RedirectStandardOutput $out -RedirectStandardError $err -PassThru
"Started eden PID=$($proc.Id)"

# 4. Wait for boot to MainWindow (Eden window title contains "Eden |")
Start-Sleep -Seconds 15
$edenWindow = Get-Process -Id $proc.Id -ErrorAction SilentlyContinue
if ($edenWindow -and $edenWindow.MainWindowTitle -match 'Eden') {
    "Eden MainWindow: '$($edenWindow.MainWindowTitle)'"
} else {
    "Eden MainWindow NOT yet visible"
}

# capture 1: after boot
Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v3\auto-cap-1-after-boot.png'

# 5. Find Eden window + foreground
$edenWindows = Get-Process -Name eden -ErrorAction SilentlyContinue
foreach ($w in $edenWindows) {
    Write-Host "  eden PID=$($w.Id) Title='$($w.MainWindowTitle)' HWND=$($w.MainWindowHandle)"
    if ($w.MainWindowHandle -ne [IntPtr]::Zero) {
        [Win32]::ShowWindow($w.MainWindowHandle, 9) | Out-Null  # SW_RESTORE
        [Win32]::BringWindowToTop($w.MainWindowHandle) | Out-Null
        [Win32]::SetForegroundWindow($w.MainWindowHandle) | Out-Null
    }
}
Start-Sleep -Milliseconds 1000

# 6. SendKeys: press R (HBL trigger in Eden)
"=== press R to trigger HBL ==="
Add-Type -AssemblyName System.Windows.Forms
[System.Windows.Forms.SendKeys]::SendWait('r')
Start-Sleep -Seconds 6
Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v3\auto-cap-2-after-hbl-r.png'

# 7. Navigate: Down arrow + Enter to select first nro
"=== navigate to first nro (Down + A) ==="
[System.Windows.Forms.SendKeys]::SendWait('{DOWN}')
Start-Sleep -Milliseconds 800
[System.Windows.Forms.SendKeys]::SendWait('{ENTER}')
Start-Sleep -Seconds 15
Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v3\auto-cap-3-after-select-nro.png'

# 8. Wait for nro run + final capture
Start-Sleep -Seconds 5
Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v3\auto-cap-4-final.png'

# 9. Read eden_log.txt
$el = 'E:\Eden\user\log\eden_log.txt'
"=== eden_log.txt ==="
if (Test-Path -LiteralPath $el) {
    "  size: $((Get-Item $el).Length) B"
    Get-Content -LiteralPath $el -Tail 20
} else { "(missing)" }

# 10. Cleanup
"=== alive after test: $($proc.HasExited) ==="
if (-not $proc.HasExited) {
    Stop-Process -Id $proc.Id -Force
}
Get-Process -Name eden -ErrorAction SilentlyContinue | ForEach-Object { Stop-Process -Id $_.Id -Force }
"Done"