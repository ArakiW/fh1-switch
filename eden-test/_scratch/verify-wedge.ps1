# Extend the pre-commit to 0x02E00000, end to end.  Relink only (PCH unchanged).
#
# Where this comes from.  The last three runs each stopped at EXACTLY 794 guest function
# calls, in 60 s and in 150 s alike, so the guest is wedged rather than slow.  It is
# wedged on guest 0x02E00000: one contiguous +4 Read32 run of 22,590 reads over
# 0x02E00000-0x02E16000, 1024 per 4 KiB page.  Meanwhile the page table for that range
# reports in_heap=32 committed=0 readable=0 -- despite two instruments reporting the
# 32 MB block placed with rc=0 got=0x2000000, and despite the guest asking for it
# explicitly through NtAlloc with path=fixed.
#
# Pre-committing 0x30000000 already moved the guest past an identical sweep once
# (22,689 unmapped accesses inside it -> 0), so the same lever at the new address is
# the obvious next move.
#
# Acceptance:
#   1. guest objects not stale (relink only is legitimate)
#   2. card hash == built hash
#   3. TWO pre-commit lines, both "ok" (0x02E00000-0x03000000 and 0x30000000-0x31000000)
#   4. DECISIVE: zero unmapped guest accesses inside 0x02E00000-0x03000000
#   5. DECISIVE: guest function calls rise above 794 -- the guest got further
#   6. guest survives, facade registration intact
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$obj  = Join-Path $Root '.local\pinyon-shift\.local\generated\obj-aarch64'
$pch  = Join-Path $Root '.local\pinyon-shift\.local\generated\default\pinyon_shift_pch.h'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$prevHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}
$wait = { for ($i=1; $i -le 40; $i++) { $null = & docker info 2>&1; if ($LASTEXITCODE -eq 0) { return $true }; Start-Sleep 15 }; return $false }

$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$stale = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force |
           Where-Object { $_.LastWriteTime -le $pchTime })
Write-Output ("guest objects {0}  stale {1}" -f 233, $stale.Count)
Note ($stale.Count -eq 0) "criterion 1: no stale guest objects -- relink only is legitimate"
if ($fails.Count -gt 0) { Write-Output 'STOP: a full rebuild is required'; exit 3 }

if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }
Write-Output 'relinking...'
& docker run --rm -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 2 | ForEach-Object { $_.ToString() }
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
Write-Output ("built NRO {0:N0} B {1}" -f (Get-Item -LiteralPath $built).Length, $builtHash.Substring(0,16))

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($f in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (-not (Test-Path -LiteralPath $s)) { continue }
  $d = Join-Path $sdmc $f
  if (Test-Path -LiteralPath $d) { Copy-Item -LiteralPath $d -Destination "$d.keep-$stamp" -Force }
  Copy-Item -LiteralPath $s -Destination $d -Force
}
$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Note ($builtHash -ne $prevHash) "criterion 2a: new NRO differs from the previous"
Note ($cardHash -eq $builtHash) "criterion 2b: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output 'running 150 s...'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 150 -Tag 'wedge' 2>&1 |
    Select-String -Pattern 'verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'wedge-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }

$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }
$cl  = if (Test-Path -LiteralPath (Join-Path $dir.FullName 'fh1_call_census.log')) { [System.IO.File]::ReadAllLines((Join-Path $dir.FullName 'fh1_call_census.log')) } else { @() }

Write-Output ''
$pcLines = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
$pcLines | ForEach-Object { "  $($_.Line.Trim())" }
Note ($pcLines.Count -eq 2 -and (@($pcLines | Where-Object { $_.Line -notmatch 'FAILED' }).Count -eq 2)) `
     "criterion 3: two pre-commit lines, both ok"

$inside = 0; $total = 0; $last = ''
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $a = [convert]::ToUInt64($Matches[2], 16)
    if ($a -ge 0x100000000 -and $a -lt 0x1000400000) {
      $g = $a - 0x100000000; $total++
      if ($g -ge 0x02E00000 -and $g -lt 0x03000000) { $inside++ }
      $last = ('{0:X8}' -f $g)
    }
  }
}
Write-Output ("guest-arena unmapped: {0} total, {1} inside 0x02E00000-0x03000000, last guest 0x{2}" -f $total, $inside, $last)
Note ($inside -eq 0) "criterion 4: no unmapped guest access in the range the guest is wedged on"

$pc = @($tl + $cl | Select-String -Pattern 'PC-SAMPLE entries=' -SimpleMatch)
$pc | Select-Object -First 1 | ForEach-Object { "  $($_.Line.Trim())" }
$entries = 0
if ($pc.Count -gt 0 -and $pc[-1].Line -match 'entries=(\d+)') { $entries = [int]$Matches[1] }
Write-Output ("guest function calls: {0}   (three previous runs all stopped at exactly 794)" -f $entries)
Note ($entries -gt 794) "criterion 5: guest function calls rose above 794 -- it got further"

$fac = @($tl | Select-String -Pattern 'functions registered' -SimpleMatch)
Note (@($fac | Where-Object { $_.Line -match '0 rejected' }).Count -ge 2) "criterion 6a: both facades registered, 0 rejected"
$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output "  guest reached t=$ts s"
Note ([double]$ts -ge 140) "criterion 6b: guest survived the full 150 s"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'WEDGE EXPANDED -- the guest advanced'; exit 0 }
Write-Output "$($fails.Count) FAILED:"
$fails | ForEach-Object { "  - $_" }
exit 1
