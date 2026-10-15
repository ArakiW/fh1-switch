$errLog = 'E:\Eden\user\log\m3-eden-test.err.log'
$outLog = 'E:\Eden\user\log\m3-eden-test.out.log'

# start eden if not running
$eden = Get-Process -Name eden -ErrorAction SilentlyContinue
if (-not $eden) {
    if (Test-Path $outLog) { Remove-Item $outLog -Force -ErrorAction SilentlyContinue }
    if (Test-Path $errLog) { Remove-Item $errLog -Force -ErrorAction SilentlyContinue }
    $p = Start-Process -FilePath 'E:\Eden\eden.exe' -NoNewWindow -RedirectStandardOutput $outLog -RedirectStandardError $errLog -PassThru
    Start-Sleep -Seconds 15
    "Eden started PID=$($p.Id)"
} else {
    "Eden already running PID=$($eden.Id)"
}

# install m3 nro to sdmc
Copy-Item 'E:\Eden\user\sdmc\switch\m3-c-fh1-shader-test.nro' -Force
'nro copied to sdmc'

# navigate to HBL + select nro
Add-Type -AssemblyName System.Windows.Forms
[System.Windows.Forms.SendKeys]::SendWait('r')
Start-Sleep -Seconds 3
[System.Windows.Forms.SendKeys]::SendWait('a')
Start-Sleep -Seconds 8

# wait + check
Start-Sleep -Seconds 10
"=== out log tail ==="
if (Test-Path $outLog) {
    "  size: $((Get-Item $outLog).Length) B"
    Get-Content $outLog -Tail 20
}
"=== err log tail ==="
if (Test-Path $errLog) {
    "  size: $((Get-Item $errLog).Length) B"
    Get-Content $errLog -Tail 20
}

# capture screen
Add-Type -AssemblyName System.Drawing
$bounds = [System.Windows.Forms.SystemInformation]::VirtualScreen
$bmp = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
$cap = 'E:\AI\FH1_SWITCH\projects\m3-c-fh1-shader-test\Eden-m3-test.png'
$bmp.Save($cap, [System.Drawing.Imaging.ImageFormat]::Png)
"  captured: $((Get-Item $cap).Length) B"
$g.Dispose(); $bmp.Dispose()

# cleanup
Get-Process -Name eden -ErrorAction SilentlyContinue | Stop-Process -Force
'done'