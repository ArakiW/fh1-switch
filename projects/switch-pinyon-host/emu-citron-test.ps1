# Run the known-good AC-SWITCH NRO under Citron on the Windows host, headless,
# and capture whatever it prints. This is the go/no-go for using an emulator as
# the primary test loop instead of the real Switch.
$ErrorActionPreference = 'Continue'

$citron  = 'E:\AI\AC-SWITCH\tools\citron'
$cmd     = Join-Path $citron 'citron-cmd.exe'
$keys    = Join-Path $citron 'user\keys\prod.keys'
$titleId = '0100000000010000'
$name    = if ($args.Count -gt 0) { $args[0] } else { 'actest' }
$secs    = if ($args.Count -gt 1) { [int]$args[1] } else { 25 }
$nroSrc  = if ($args.Count -gt 2) { $args[2] } else { Join-Path $citron 'ac_switch_v6_fpie.nro' }

Write-Host "=== prereqs ==="
foreach ($p in @($cmd, $keys, $nroSrc)) {
  if (Test-Path -LiteralPath $p) { Write-Host ("  OK   {0}  {1} B" -f $p, (Get-Item -LiteralPath $p).Length) }
  else { Write-Host ("  MISS {0}" -f $p) -ForegroundColor Red }
}
if (-not (Test-Path -LiteralPath $cmd)) { exit 1 }

Write-Host ""
Write-Host "=== install $name ==="
$dir = Join-Path $citron "user\nand\user\Contents\$titleId\$name"
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$dst = Join-Path $dir "$name.nro"
Copy-Item -LiteralPath $nroSrc -Destination $dst -Force
Write-Host ("  {0}  {1} B" -f $dst, (Get-Item -LiteralPath $dst).Length)

Write-Host ""
Write-Host "=== run headless (${secs}s budget) ==="
$out = Join-Path $citron 'fh1test_run.out'
$err = Join-Path $citron 'fh1test_run.err'
$env:Path = "$citron;$env:Path"

$p = Start-Process -FilePath $cmd `
        -ArgumentList @('-g', "`"$dst`"") `
        -WorkingDirectory $citron `
        -RedirectStandardOutput $out -RedirectStandardError $err `
        -PassThru -WindowStyle Hidden

if (-not $p.WaitForExit($secs * 1000)) {
  Write-Host "  still running after ${secs}s -> killing (that means it BOOTED and is looping)"
  try { $p.Kill() } catch {}
} else {
  Write-Host ("  exited with code {0}" -f $p.ExitCode)
}

Write-Host ""
Write-Host "=== stdout ==="
if (Test-Path -LiteralPath $out) { Get-Content -LiteralPath $out -Tail 50 } else { Write-Host "  (none)" }
Write-Host ""
Write-Host "=== stderr ==="
if (Test-Path -LiteralPath $err) { Get-Content -LiteralPath $err -Tail 30 } else { Write-Host "  (none)" }
