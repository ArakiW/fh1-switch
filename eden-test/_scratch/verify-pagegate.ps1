# Relink-only round: ask the page table to prove itself.
#
# The contradiction this settles, measured on precommit-20261005-101909:
#   AR grant base=2E000000 size=02000000 pages=8192 asked_size=02000000
#   MMAN place addr=0x12e000000 want=0x2000000 got=0x2000000 rc=0
#   ...and then the FIRST page of that range, guest 0x02E00000, was read 22,590 times
#   in one contiguous +4 run, every one of them logged by Eden as an unmapped access.
#
# So either the page table claims memory that is not there, or the commit never took
# effect in the page table even though place() returned success.  Those need opposite
# fixes and no instrument so far has told them apart.
#
# fh1_guest_gap_probe.cpp now:
#   * watches 0x02E00000-0x02E20000 (where the sweep actually is) instead of the
#     0x30026000-0x3006A000 window measured from a truncated run,
#   * prints the page table every 5th pass rather than every 30th, because at 1 Hz the
#     30th pass lands at t=30 s -- exactly when the sweep starts -- while the only
#     table any run ever produced was the pass-1 one at t=1 s,
#   * READS BACK the first dword of every page the heap calls committed+readable and
#     reports claimed_committed / readback_ok / readback_null / non_zero / zero.
#
# The PCH did not change, so the 233 guest objects are already current and only a
# relink is needed -- but staleness is still CHECKED, never assumed.
#
# Acceptance:
#   1. objects are not stale w.r.t. the PCH
#   2. card hash == built hash
#   3. the READBACK line appears
#   4. DECISIVE: the run prints the readback numbers, and the report states which of
#      the two failures it is
#   5. a pass-30-or-later page table exists (proving the new cadence works)
#   6. the guest survives, and the facade registration is intact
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
$wait = {
  for ($i = 1; $i -le 40; $i++) {
    $null = & docker info 2>&1
    if ($LASTEXITCODE -eq 0) { return $true }
    Start-Sleep -Seconds 15
  }
  return $false
}

Write-Output '########## 1. guest objects still current? ##########'
$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$recomp = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force)
$stale  = @($recomp | Where-Object { $_.LastWriteTime -le $pchTime })
Write-Output ("  objects {0}  stale {1}  (pch {2})" -f $recomp.Count, $stale.Count, $pchTime)
Note ($stale.Count -eq 0) "criterion 1: no stale guest objects -- relink only is legitimate"
if ($fails.Count -gt 0) {
  Write-Output 'STOP: objects are stale, a full rebuild is required and this script will not do it'
  exit 3
}

Write-Output ''
Write-Output '########## 2. relink ##########'
if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 3 | ForEach-Object { $_.ToString() }
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
Write-Output ("  built NRO {0:N0} B {1}" -f (Get-Item -LiteralPath $built).Length, $builtHash.Substring(0,16))

Write-Output ''
Write-Output '########## 3. deploy + hash ##########'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($f in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (-not (Test-Path -LiteralPath $s)) { Write-Output "  (absent) $f"; continue }
  $d = Join-Path $sdmc $f
  if (Test-Path -LiteralPath $d) { Copy-Item -LiteralPath $d -Destination "$d.keep-$stamp" -Force }
  Copy-Item -LiteralPath $s -Destination $d -Force
}
$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Note ($builtHash -ne $prevHash) "criterion 2a: new NRO differs from the previous"
Note ($cardHash -eq $builtHash) "criterion 2b: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output ''
Write-Output '########## 4. run 150 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 150 -Tag 'pgate' 2>&1 |
    Select-String -Pattern 'verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'pgate-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.Name)"

Write-Output ''
Write-Output '########## 5. the readback ##########'
$gp = Join-Path $dir.FullName 'fh1_guest_gap.log'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$g = if (Test-Path -LiteralPath $gp) { [System.IO.File]::ReadAllLines($gp) } else { @() }
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }

$passes = @($g | Select-String -Pattern '^===== PASS' -SimpleMatch)
Write-Output "  page tables printed: $($passes.Count)  ($($passes[0].Line.Trim()) ... $($passes[-1].Line.Trim()))"
Note ($passes.Count -ge 3) "criterion 5: the new every-5 cadence produced multiple page tables"
Note (@($passes | Where-Object { $_.Line -match 'PASS (\d+)' -and [int]$Matches[1] -ge 30 }).Count -ge 1) `
     "criterion 5b: at least one page table from pass 30 or later (t~30s, when the sweep starts)"

$rb = @($g | Select-String -Pattern 'GAP-PAGETABLE READBACK' -SimpleMatch)
Note ($rb.Count -ge 1) "criterion 3: READBACK line present"
Write-Output ''
Write-Output '  ---- every READBACK line in the run ----'
$rb | ForEach-Object { "  $($_.Line.Trim())" }
Write-Output ''
Write-Output '  ---- TOTALS lines ----'
$g | Select-String -Pattern 'GAP-PAGETABLE TOTALS' -SimpleMatch | ForEach-Object { "  $($_.Line.Trim())" }
Write-Output ''
if ($rb.Count -ge 1 -and $rb[-1].Line -match 'claimed_committed=(\d+) readback_ok=(\d+)') {
  $claimed = [int]$Matches[1]; $rbok = [int]$Matches[2]
  Write-Output '  ---- VERDICT ----'
  if ($claimed -eq 0) {
    Write-Output '  CASE A: the page table says NONE of these pages is committed.'
    Write-Output '         => the 32 MB grant/place never reached the page table. The commit is'
    Write-Output '            being reported as successful by two instruments and recorded by neither.'
  } elseif ($rbok -eq 0) {
    Write-Output '  CASE B: the page table CLAIMS these pages are committed, and not one of them'
    Write-Output '         could be dereferenced. => the page table describes memory that is not there.'
  } else {
    Write-Output "  CASE C: claimed=$claimed readback_ok=$rbok -- the pages are there and readable."
    Write-Output '         => Eden''s unmapped lines are about something else; look at the addresses,'
    Write-Output '            not at the allocator.'
  }
}

Write-Output ''
Write-Output '########## 6. the rest ##########'
$fac = @($tl | Select-String -Pattern 'functions registered' -SimpleMatch)
$fac | ForEach-Object { "      $($_.Line.Trim())" }
Note (@($fac | Where-Object { $_.Line -match '0 rejected' }).Count -ge 2) "criterion 6a: both facades registered, 0 rejected (fh1_trace.log)"
$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output "  guest reached t=$ts s"
Note ([double]$ts -ge 140) "criterion 6b: guest survived the full 150 s"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'PGATE VERIFIED'; exit 0 }
Write-Output "$($fails.Count) FAILED:"
$fails | ForEach-Object { "  - $_" }
exit 1
