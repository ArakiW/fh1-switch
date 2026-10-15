$ErrorActionPreference = 'Continue'
$W   = 'E:\AI\FH1_SWITCH'
$EXE = "$W\.local\pinyon-shift\out\build\win-amd64-release\pinyon_shift.exe"
$OUT = "$W\projects\m1-d-host-launch\shot"
$GameRoot = if ($env:PS_GAMEROOT) { $env:PS_GAMEROOT } else { "$W\.local\game\base2" }
New-Item -ItemType Directory -Force -Path $OUT | Out-Null

$env:PINYON_SHIFT_GAME_ROOT  = $GameRoot
$env:PINYON_SHIFT_STATE_ROOT = "$W\.local\pinyon-shift"
Write-Output ("GAME_ROOT = " + $GameRoot)
Write-Output ("  Transmissions.fev = " + (Test-Path -LiteralPath (Join-Path $GameRoot 'media\audio\cars\Transmissions\Transmissions.fev')))

$so = "$OUT\stdout.log"
$se = "$OUT\stderr.log"
Remove-Item -LiteralPath $so,$se -ErrorAction SilentlyContinue

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
Write-Output ("screen = {0}x{1}" -f $bounds.Width, $bounds.Height)

function Shot([string]$name) {
  $bi = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
  $g  = [System.Drawing.Graphics]::FromImage($bi)
  $g.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
  $g.Dispose()
  $path = Join-Path $OUT $name
  $bi.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bi.Dispose()
  Write-Output "shot: $path  ($((Get-Item -LiteralPath $path).Length) B)"
}

if (-not (Test-Path -LiteralPath $EXE)) { Write-Output "MISSING EXE"; exit 1 }

Write-Output "launching..."
$p = Start-Process -FilePath $EXE -WorkingDirectory (Split-Path $EXE) `
        -PassThru -RedirectStandardOutput $so -RedirectStandardError $se
Write-Output ("PID = " + $p.Id)

# timed screenshot sequence
$marks = @(20, 45, 75, 110, 150)
$last = 0
foreach ($m in $marks) {
  Start-Sleep -Seconds ($m - $last)
  $last = $m
  $alive = -not $p.HasExited
  Write-Output ("t={0,3}s  alive={1}" -f $m, $alive)
  Shot ("t{0:d3}.png" -f $m)
  if (-not $alive) { Write-Output "process exited"; break }
}

if (-not $p.HasExited) {
  Write-Output "still running at end; leaving it up"
} else {
  Write-Output ("exit code = " + $p.ExitCode)
}

Write-Output '--- stdout tail ---'
Get-Content -LiteralPath $so -Tail 25 -ErrorAction SilentlyContinue
Write-Output '--- stderr tail ---'
Get-Content -LiteralPath $se -Tail 25 -ErrorAction SilentlyContinue
Write-Output '--- runtime.log tail ---'
Get-Content -LiteralPath "$W\.local\pinyon-shift\logs\runtime.log" -Tail 30 -ErrorAction SilentlyContinue
