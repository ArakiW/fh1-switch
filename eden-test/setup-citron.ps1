<#
  setup-citron.ps1 -- copy the Citron emulator from the AC-SWITCH project into
  FH1_SWITCH, and give it FH1's own SD-card layout and console keys.

  WHY
  * The user asked to test FH1 with the emulator that lives in E:\AI\AC-SWITCH.
    That project uses Citron (Ryujinx fork); FH1 has been using Eden v0.2.1-pgo.
    Two emulators, same AArch64 guest -> a difference in behaviour between them
    is evidence about the emulator, not about the port.
  * Citron's own prod.keys (14,503 B) is NOT the one FH1's XEX was built against.
    FH1's Eden has a different prod.keys (15,834 B) that does decrypt it, so that
    is the one that gets installed.  AC-SWITCH's keys are kept aside as
    prod.keys.ac-switch so nothing is lost.

  WHAT GETS COPIED
  * citron.exe / citron-cmd.exe / *.dll / qt.conf          (the emulator)
  * user\keys\prod.keys        <- FH1's Eden copy
  * user\firmware\            <- FH1's Eden copy (a symlink there; real files here)
  * user\config\              <- FH1's Eden copy, so the same log_filter etc.
  * user\sdmc\                <- FH1's Eden copy (the SD card: switch\fh1\...)

  NOT COPIED: AC-SWITCH's user\sdmc, user\nand, user\cache, and the *.log files
  (they are AC-SWITCH's own run artifacts, not ours).
#>
param(
  [string]$Src = 'E:\AI\AC-SWITCH\tools\citron',
  [string]$Dst = 'E:\AI\FH1_SWITCH\tools\citron',
  [string]$Eden = 'E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo'
)
$ErrorActionPreference = 'Stop'

function Say($m) { Write-Output $m }

Say "=== Citron import: $Src  ->  $Dst ==="

if (-not (Test-Path -LiteralPath $Src)) { Say "FAIL: source missing"; exit 2 }

# --- 1. the emulator itself -------------------------------------------------
New-Item -ItemType Directory -Force -Path $Dst | Out-Null
$rc = robocopy $Src $Dst /E /NFL /NDL /NJH /NJS /NP `
       /XD 'user' /XF '*.log' '*.out' '*.err'
if ($rc -ge 8) { Say "FAIL: robocopy returned $rc"; exit 3 }
Say "emulator files copied (robocopy rc=$rc)"

# --- 2. keys: use FH1's own --------------------------------------------------
$dstKeys = Join-Path $Dst 'user\keys'
New-Item -ItemType Directory -Force -Path $dstKeys | Out-Null
$acKeys = Join-Path $Src 'user\keys\prod.keys'
if (Test-Path -LiteralPath $acKeys) {
  Copy-Item -LiteralPath $acKeys -Destination (Join-Path $dstKeys 'prod.keys.ac-switch') -Force
  Say "kept AC-SWITCH keys as prod.keys.ac-switch"
}
$fh1Keys = Join-Path $Eden 'user\keys\prod.keys'
if (Test-Path -LiteralPath $fh1Keys) {
  Copy-Item -LiteralPath $fh1Keys -Destination (Join-Path $dstKeys 'prod.keys') -Force
  Say "installed FH1 prod.keys ($((Get-Item -LiteralPath $fh1Keys).Length) B) -- the one Eden uses"
} else {
  Say "WARN: FH1 prod.keys not found at $fh1Keys"
}

# --- 3. firmware (Eden keeps it as a symlink; copy the real tree) -----------
$srcFw = Join-Path $Eden 'user\firmware'
$dstFw = Join-Path $Dst 'user\firmware'
if (Test-Path -LiteralPath $srcFw) {
  New-Item -ItemType Directory -Force -Path $dstFw | Out-Null
  $rc2 = robocopy $srcFw $dstFw /E /NFL /NDL /NJH /NJS /NP /SL
  if ($rc2 -ge 8) { Say "WARN: firmware robocopy rc=$rc2" } else { Say "firmware copied (rc=$rc2)" }
}

# --- 4. config --------------------------------------------------------------
$srcCfg = Join-Path $Eden 'user\config'
$dstCfg = Join-Path $Dst 'user\config'
if (Test-Path -LiteralPath $srcCfg) {
  New-Item -ItemType Directory -Force -Path $dstCfg | Out-Null
  $rc3 = robocopy $srcCfg $dstCfg /E /NFL /NDL /NJH /NJS /NP
  if ($rc3 -ge 8) { Say "WARN: config robocopy rc=$rc3" } else { Say "config copied (rc=$rc3)" }
}

# --- 5. the SD card ---------------------------------------------------------
$srcSdmc = Join-Path $Eden 'user\sdmc'
$dstSdmc = Join-Path $Dst 'user\sdmc'
New-Item -ItemType Directory -Force -Path $dstSdmc | Out-Null
# only the game's own data; the fh1_*.log files are run artifacts and are
# re-created by the guest on every launch
$rc4 = robocopy $srcSdmc $dstSdmc 'switch' /E /NFL /NDL /NJH /NJS /NP
if ($rc4 -ge 8) { Say "FAIL: sdmc robocopy rc=$rc4"; exit 4 }
Say "SD card 'switch' tree copied (rc=$rc4)"

Say ""
Say "--- resulting layout ---"
Get-ChildItem -LiteralPath $Dst | Select-Object Mode,Name,Length | Format-Table -AutoSize | Out-String -Width 120 | Write-Output
Say "user\keys:"
Get-ChildItem -LiteralPath (Join-Path $Dst 'user\keys') | Select-Object Name,Length | Format-Table -AutoSize | Out-String -Width 120 | Write-Output
Say "user\sdmc:"
Get-ChildItem -LiteralPath (Join-Path $Dst 'user\sdmc') | Select-Object Mode,Name,Length | Format-Table -AutoSize | Out-String -Width 120 | Write-Output
Say "user\sdmc\switch\fh1:"
$fh1 = Join-Path $Dst 'user\sdmc\switch\fh1'
if (Test-Path -LiteralPath $fh1) {
  Get-ChildItem -LiteralPath $fh1 | Select-Object Mode,Name,Length,LastWriteTime | Format-Table -AutoSize | Out-String -Width 140 | Write-Output
} else {
  Say "  (no switch\fh1 -- the XEX is not there!)"
}
Say "DONE"
