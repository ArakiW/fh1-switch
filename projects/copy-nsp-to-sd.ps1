# copy-nsp-to-sd.ps1 - find your Switch SD card and copy the 3 NSPs to it
#
# Run from a normal PowerShell (NOT -NoProfile so System.IO.Ports etc.
# are available). If Windows SmartScreen asks, choose "More info" →
# "Run anyway". The script only READS from $Eden\user\sdmc\switch
# and WRITES to the detected SD card.

$ErrorActionPreference = 'Stop'

$NspDir = 'E:\Eden\user\sdmc\switch'
$Names  = @('hello.nsp', 'pinyon_host.nsp', 'm3-c-fh1-shader-test.nsp')

# Find SD card: any volume that contains Nintendo\ (the Switch FAT32 user partition)
$sd = Get-Volume |
    Where-Object { $_.DriveLetter -and (Test-Path ($_.DriveLetter + '\Nintendo')) } |
    Select-Object -First 1

if (-not $sd) {
    Write-Host "ERROR: No SD card found." -ForegroundColor Red
    Write-Host "Insert the SD card into your PC and re-run this script."
    Write-Host "Currently visible volumes:"
    Get-Volume | Where-Object { $_.DriveLetter } |
        Format-Table DriveLetter, FileSystemLabel, Size, DriveType -AutoSize
    exit 1
}

$root = $sd.DriveLetter + '\'
Write-Host "SD card detected: ${root}  ($($sd.FileSystemLabel) $($sd.Size))" -ForegroundColor Green
Write-Host "NSP source: $NspDir"
Write-Host ""

New-Item -ItemType Directory -Force -Path ($root + 'switch') | Out-Null

foreach ($n in $Names) {
    $src = Join-Path $NspDir $n
    $dst = $root + 'switch\' + $n
    if (-not (Test-Path $src)) {
        Write-Host "  skip: source missing $src" -ForegroundColor Yellow
        continue
    }
    Copy-Item -Path $src -Destination $dst -Force
    $size = (Get-Item $dst).Length
    Write-Host "  copied: $dst  ($size bytes)" -ForegroundColor Green
}

Write-Host ""
Write-Host "Done. Remove SD card from PC and put it in the Switch." -ForegroundColor Cyan
Write-Host "Then: Hekate -> atmosphere -> DBI -> 'Install title from SD' ->"
Write-Host "      pick each NSP one at a time. After install, exit to Home menu."
Write-Host "      You should see 3 new apps in Album:" -ForegroundColor Cyan
Write-Host "        - Switch Hello Demo"
Write-Host "        - Pinyon Switch Host"
Write-Host "        - FH1 Shader Demo"
Write-Host ""
Write-Host "Tap 'Switch Hello Demo' first. If it shows 'hello from"
Write-Host "switch-pinyon-host demo' on the screen, that proves the nro"
Write-Host "builds and loads correctly on your Switch."
Write-Host ""
Write-Host "If install fails with 'Invalid title_id' or similar, the most"
Write-Host "likely cause is your atmosphere < 1.8.0 (which doesn't understand"
Write-Host "the HOS 22.5.0 NRO2 format these NSPs use). Update atmosphere via"
Write-Host "DBI's 'Update lates atmosphere' (under the 'Choose paylods' menu)."