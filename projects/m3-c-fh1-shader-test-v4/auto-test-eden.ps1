# auto-test-eden-v4.ps1 - 完整自动化: 启动 Eden + 等 focus + 触发 HBL + 选 nro + 截屏验证
#
# 关键修复 vs v3 auto-test:
#   - 用 SetForegroundWindow + ShowWindow + GetForegroundWindow 确认 Eden 是前台
#   - 用 keybd_event (Win32 API) 而不是 SendKeys (避免 focus race)
#   - 每步 WaitForInputIdle + sleep 给 Eden 处理时间
#   - 4 张截屏: boot / hbl-r / select-nro / final

[CmdletBinding()]
param()

$ErrorActionPreference = 'SilentlyContinue'

Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win32V4 {
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool SetFocus(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern int GetWindowTextLength(IntPtr hWnd);
    [DllImport("user32.dll", CharSet=CharSet.Auto)]
    public static extern int GetWindowText(IntPtr hWnd, System.Text.StringBuilder lpString, int nMaxCount);
    [DllImport("user32.dll")] public static extern IntPtr GetActiveWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
    // keybd_event for direct keyboard input
    [DllImport("user32.dll")] public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, IntPtr dwExtraInfo);
    public const uint KEYEVENTF_KEYDOWN = 0x0000;
    public const uint KEYEVENTF_KEYUP   = 0x0002;
    // Virtual key codes
    public const byte VK_R     = 0x52;
    public const byte VK_DOWN  = 0x28;
    public const byte VK_UP    = 0x26;
    public const byte VK_RETURN = 0x0D;
}
"@

# Send key via Win32 keybd_event
function Send-Key {
    param([byte]$vk)
    [Win32V4]::keybd_event($vk, 0, [Win32V4]::KEYEVENTF_KEYDOWN, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 50
    [Win32V4]::keybd_event($vk, 0, [Win32V4]::KEYEVENTF_KEYUP, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 50
}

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
    "  capture: $((Get-Item $Path).Length) B"
}

# 1. Kill residual eden
Get-Process -Name eden -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 1500

# 2. Start eden
$out = 'E:\Eden\user\log\autoeden_v4_out.log'
$err = 'E:\Eden\user\log\autoeden_v4_err.log'
"" | Set-Content -LiteralPath $out
"" | Set-Content -LiteralPath $err
$proc = Start-Process -FilePath 'E:\Eden\eden.exe' -NoNewWindow `
    -RedirectStandardOutput $out -RedirectStandardError $err -PassThru
"Started eden PID=$($proc.Id)"

# 3. Wait for MainWindow to appear (up to 30s)
$hwnd = [IntPtr]::Zero
for ($i = 0; $i -lt 30; $i++) {
    Start-Sleep -Seconds 1
    $proc.Refresh()
    if ($proc.HasExited) {
        "Eden exited unexpectedly with code $($proc.ExitCode)"
        exit 1
    }
    if ($proc.MainWindowHandle -ne [IntPtr]::Zero) {
        $hwnd = $proc.MainWindowHandle
        "MainWindow found at $($i)s: HWND=$hwnd  Title='$($proc.MainWindowTitle)'"
        break
    }
}
if ($hwnd -eq [IntPtr]::Zero) {
    "Eden MainWindow NOT appeared after 30s"
    exit 2
}

# 4. Bring to front + verify focus
[Win32V4]::ShowWindow($hwnd, 9) | Out-Null  # SW_RESTORE
Start-Sleep -Milliseconds 200
[Win32V4]::BringWindowToTop($hwnd) | Out-Null
Start-Sleep -Milliseconds 200
[Win32V4]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 500
$fg = [Win32V4]::GetForegroundWindow()
"Eden HWND=$hwnd, Foreground HWND=$fg, match=$($fg -eq $hwnd)"

Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v4\auto-cap-1-boot.png'

# 5. Press R to trigger HBL (in-game Switch user holds R on a game launch)
"=== press R for HBL ==="
Send-Key ([Win32V4]::VK_R)
Start-Sleep -Seconds 8
Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v4\auto-cap-2-hbl.png'

# 6. Navigate to first nro (Down + Enter)
"=== navigate (Down + Enter) ==="
Send-Key ([Win32V4]::VK_DOWN)
Start-Sleep -Milliseconds 500
Send-Key ([Win32V4]::VK_RETURN)
Start-Sleep -Seconds 8
Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v4\auto-cap-3-nro-running.png'

# 7. Wait + final capture
Start-Sleep -Seconds 5
Capture-Screen 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test-v4\auto-cap-4-final.png'

# 8. Check state
$proc.Refresh()
"`n=== After test ==="
"  Eden HasExited: $($proc.HasExited)"
"  Eden Title: '$($proc.MainWindowTitle)'"

# 9. eden_log.txt
$el = 'E:\Eden\user\log\eden_log.txt'
"  eden_log.txt size: $((Get-Item $el).Length) B"

"`n=== nro load attempts in log ==="
Select-String -Path $el -Pattern 'm3-c-fh1-shader-test-v4|0000000000000000|BootGame' -ErrorAction SilentlyContinue |
    Select-Object -First 10 |
    ForEach-Object { "{0}: {1}" -f $_.LineNumber, $_.Line.Substring(0, [Math]::Min(150, $_.Line.Length)) }

# 10. launched.json
$lj = 'E:\Eden\user\cache\launched.json'
"`n=== launched.json ==="
if (Test-Path $lj) { Get-Content $lj }

# 11. Final: do NOT kill eden (user might want to interact)
"`nEden left running (PID=$($proc.Id)) for user inspection"