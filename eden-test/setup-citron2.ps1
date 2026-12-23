<#
  setup-citron2.ps1 -- put ONLY the small game files on Citron's SD card.

  WHY NOT THE WHOLE TREE: Eden's sdmc\switch\fh1\media is 7.47 GB / 2,404 files
  (tracks, cars, audio, vo ...).  The stall we are chasing happens during module
  init, long before any asset is touched, so copying 7.5 GB would cost minutes
  per attempt and change nothing about the measurement.

  WHAT IS COPIED (all small, all required for init):
    default.XEX                    20,856,832 B   the title the guest loads
    SpeechFacade_default.xex         2,138,112 B   the speech module
    XMediaFacade_default.xex         2,662,400 B   the xmedia module
    ppc_func_mappings*.bin                          guest function maps
    cache\  update\                  (empty dirs, kept for layout fidelity)

  NOT COPIED: media\, the fh1-switch.nro* files, ppc_func_mappings are copied.
#>
param(
  [string]$Eden = 'E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo',
  [string]$Dst  = 'E:\AI\FH1_SWITCH\tools\citron'
)
$ErrorActionPreference = 'Stop'
function Say($m) { Write-Output $m }

$src = Join-Path $Eden 'user\sdmc\switch\fh1'
$dst = Join-Path $Dst  'user\sdmc\switch\fh1'
New-Item -ItemType Directory -Force -Path $dst | Out-Null

Say "=== selective SD-card copy: $src  ->  $dst ==="

$files = @('default.XEX','SpeechFacade_default.xex','XMediaFacade_default.xex',
           'ppc_func_mappings.bin','ppc_func_mappings_speech.bin',
           'ppc_func_mappings_xmedia.bin')
foreach ($f in $files) {
  $s = Join-Path $src $f
  if (Test-Path -LiteralPath $s) {
    Copy-Item -LiteralPath $s -Destination (Join-Path $dst $f) -Force
    Say ("  copied {0,-32} {1,12:N0} B" -f $f, (Get-Item -LiteralPath $s).Length)
  } else {
    Say "  MISSING $f"
  }
}
foreach ($d in @('cache','update')) {
  $s = Join-Path $src $d
  if (Test-Path -LiteralPath $s) {
    New-Item -ItemType Directory -Force -Path (Join-Path $dst $d) | Out-Null
    Say "  created $d\"
  }
}

Say ""
Say "--- destination switch\fh1 ---"
Get-ChildItem -LiteralPath $dst | Select-Object Mode,Name,Length | Format-Table -AutoSize | Out-String -Width 120 | Write-Output

Say "--- where does Citron put its own log? ---"
$logDir = Join-Path $Dst 'user\log'
if (Test-Path -LiteralPath $logDir) {
  Get-ChildItem -LiteralPath $logDir -ErrorAction SilentlyContinue |
    Select-Object Name,Length,LastWriteTime | Format-Table -AutoSize | Out-String -Width 120 | Write-Output
} else {
  Say "  (no user\log yet)"
}
Say "DONE"
