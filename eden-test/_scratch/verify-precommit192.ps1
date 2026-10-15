# Pre-commit extended to 0x08000000-0x14000000.  HOST-ONLY round.
#
# WHY NO RECOMP REBUILD.  Only xmemory.cpp changed.  The PCH has not been touched since the
# previous round, which rebuilt all 234 TUs, so the 233 objects on disk already match it.
# Skipping the recomp stage here is the point: it turns a ~20 minute round into ~8.
#
# WHAT IS BEING ASKED.  Not "which code faults" -- every in-process channel for that is
# closed with a mechanism, not a guess (see the note in xmemory.cpp above
# AccessViolationCallback).  Instead: "do the accesses stop if the pages are backed?"
# That needs no attribution at all.
#
# Acceptance criteria, written before the run:
#   A. link succeeds and the card hash matches the build.
#   B. FOUR "Pre-committed guest" lines, including "08000000-14000000 (192 MiB)", none
#      saying FAILED.  Three lines here would mean the range never made it into the binary.
#   C. THE POINT: unmapped accesses inside guest 0x0F000000-0x14000000 drop from 102 to 0.
#      102 is not a guess: six independent runs each logged EXACTLY 102, at six different
#      addresses spread over 0x0FB50000-0x13DEC000.  A run that still shows 102 means the
#      pre-commit did not cover the region that run chose.
#   D. reported for context, NOT asserted: how far the guest got and the storm's size.
#      Those vary run to run (5 runs gave t = 32.7 / 34.2 / 37.0 / 100.3 / 150.2 s) and the
#      page set is not reproducible, so asserting them would be asserting noise.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$prevHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$prevLen  = (Get-Item -LiteralPath $card).Length
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}

Write-Output ("########## 0. pre-state: card NRO {0:N0} B ##########" -f $prevLen)

Write-Output ''
Write-Output '########## 1. relink (host TUs only) ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 4 | ForEach-Object { $_.ToString() }
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
$builtLen  = (Get-Item -LiteralPath $built).Length
Write-Output ("  built NRO {0:N0} B {1}   (delta {2:+#,##0;-#,##0} B)" -f $builtLen, $builtHash.Substring(0,16), ($builtLen - $prevLen))

Write-Output ''
Write-Output '########## 2. deploy + hash ##########'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($f in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (-not (Test-Path -LiteralPath $s)) { continue }
  $d = Join-Path $sdmc $f
  if (Test-Path -LiteralPath $d) { Copy-Item -LiteralPath $d -Destination "$d.keep-$stamp" -Force }
  Copy-Item -LiteralPath $s -Destination $d -Force
}
$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Note ($cardHash -eq $builtHash) "criterion A: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output ''
Write-Output '########## 3. run 100 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 100 -Tag 'pre192' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'pre192-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 4. the answer ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }

$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
$pc | ForEach-Object { "      $($_.Line.Trim())" }
Note ($pc.Count -ge 4) "criterion B1: four pre-commit lines present (got $($pc.Count))"
Note (@($pc | Where-Object { $_.Line -match '08000000-14000000 \(192 MiB\)' }).Count -ge 1) "criterion B2: the 192 MiB range is in the binary"
Note (@($pc | Where-Object { $_.Line -notmatch 'FAILED' }).Count -eq $pc.Count) "criterion B3: no pre-commit line says FAILED"

# The band this change targets: guest 0x0F000000-0x14000000 == host 0x10F000000-0x114000000.
$band = 0
$bandPages = @{}
$storm = 0
$nullHits = 0
$total = 0
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)(\d+) @ 0x([0-9A-Fa-f]{16})') {
    $total++
    $a = [convert]::ToUInt64($Matches[2], 16)
    if ($a -lt 0x100000000) { $nullHits++ }
    if ($a -ge 0x10F000000 -and $a -lt 0x114000000) {
      $band++
      $pg = '{0:X8}' -f ($a - 0x100000000)
      if ($bandPages.ContainsKey($pg)) { $bandPages[$pg]++ } else { $bandPages[$pg] = 1 }
    }
    if ($a -ge 0x200000000 -and $a -lt 0x220000000) { $storm++ }
  }
}
Write-Output ("  unmapped total {0}   inside the 192 MiB band: {1}   physical arena: {2}   below virtual_membase_: {3}" -f $total, $band, $storm, $nullHits)
if ($bandPages.Count -gt 0) {
  Write-Output ("    band pages: {0}" -f (($bandPages.GetEnumerator() | Sort-Object Value -Descending |
    ForEach-Object { "0x$($_.Key)x$($_.Value)" }) -join ' '))
}
Note ($band -eq 0) "criterion C: the 102 cluster is gone from the pre-committed band (was 102 in every prior run)"

Write-Output ''
Write-Output '########## 5. context, not asserted ##########'
$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output ("  guest reached t={0}s   (prior runs: 32.7 / 34.2 / 37.0 / 100.3 / 150.2)" -f $ts)
Write-Output ("  physical-arena faults: {0}   (this is the storm; it moves every run)" -f $storm)

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'PRE-COMMIT-192 ROUND COMPLETE' } else { Write-Output "$($fails.Count) FAILED:"; $fails | ForEach-Object { "  - $_" } }
