# OOR-IMAGE indirect-target ring, end to end.  HOST-ONLY round (PCH untouched).
#
# WHAT IS BEING ASKED.  The import census says the guest makes ZERO graphics calls in a
# 100 s run while 86% of its kernel calls are RtlEnter/LeaveCriticalSection.  The guest
# boots fine: all 14 startup marks are present and GUEST MAIN THREAD LAUNCHED is at
# t=0.287 s.  So the guest starts and then never reaches graphics.  The loaders own log
# gives the image bounds, and the values the guest was writing into the wild-pointer
# region sit outside them:
#     "code=823E0000-831EF59C, image=82000000-83620000"
#     written values: 0x872F1200 / 0x872E5470 / 0x872382A8
#
# fh1_watch::Count already runs on EVERY indirect dispatch and used to return immediately
# for anything outside 0x82A7xx, so the run recorded HOW MANY and never WHERE.  This round
# records the out-of-image ones into a 32-entry ring, in that existing hook, so the PCH is
# untouched and the 234 recomp TUs do not need rebuilding.
#
# Acceptance:
#   A. link succeeds; card hash == built hash.
#   B. the NRO does not grow materially -- a 32-entry ring must not cost 36 MB the way the
#      PCH-level window probe did.
#   C. THE POINT: an "OOR-IMAGE indirect targets: total=" line appears -- in
#      fh1_call_census.log, which is where WatchEmit writes, not fh1_trace.log.
#   D. if total > 0, the first targets are outside 0x82000000-0x83620000, which is direct
#      evidence that indirect dispatch is calling out of the loaded image.
#   E. no regression: all 14 startup marks still present, and GUEST MAIN THREAD LAUNCHED
#      among them.  A previous round of this session concluded from a HEAD-OF-FILE view
#      that those marks were missing and built a whole causal chain on it, so the mark
#      count is now asserted explicitly rather than eyeballed.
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
Write-Output '########## 1. relink (host TUs only; PCH untouched) ##########'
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
$delta = $builtLen - $prevLen
Write-Output ("  built NRO {0:N0} B {1}   (delta {2:+#,##0;-#,##0} B)" -f $builtLen, $builtHash.Substring(0,16), $delta)
Note ([math]::Abs($delta) -lt 2000000) "criterion B: NRO size roughly unchanged (delta $('{0:+#,##0;-#,##0}' -f $delta) B)"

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
    -Nro $card -TimeoutSec 100 -Tag 'oor' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'oor-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 4. the answer ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$cc = Join-Path $dir.FullName 'fh1_call_census.log'   # <- the census/report sink
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$cl = if (Test-Path -LiteralPath $cc) { [System.IO.File]::ReadAllLines($cc) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }
# fh1_watch_report() writes through WatchEmit, whose sink is fh1_call_census.log, NOT
# fh1_trace.log.  An earlier revision of this script looked in the trace log, found nothing,
# and reported "no OOR-IMAGE line" for a run that had emitted 73 of them.  Same shape as the
# mark-absence error earlier this session: right question, wrong file.
Write-Output ("  trace log {0} lines, call census {1} lines, eden log {2} lines" -f $tl.Count, $cl.Count, $el2.Count)

# criterion E: ALL marks, counted, not eyeballed from the head of the file
$marks = @($tl | Select-String -Pattern 'MARK ' -SimpleMatch)
Write-Output ("  startup marks: {0}" -f $marks.Count)
$marks | ForEach-Object { "      $($_.Line.Trim())" }
Note ($marks.Count -ge 14) "criterion E1: all 14 startup marks present (got $($marks.Count))"
Note (@($marks | Where-Object { $_.Line -match 'GUEST MAIN THREAD LAUNCHED' }).Count -ge 1) "criterion E2: guest main thread launched"

$oor = @($cl | Select-String -Pattern 'OOR-IMAGE' -SimpleMatch)
$last = if ($oor.Count -gt 0) { $oor[-1].Line.Trim() } else { '' }
if ($last) { Write-Output "  $last" }
$oor | Select-Object -Last 2 | ForEach-Object { $_.Line.Trim() -split "`n" | ForEach-Object { $_.Trim() } | Where-Object { $_ -match 'OOR #' } }
$tgts = @($cl | Select-String -Pattern '^\s*OOR #' | ForEach-Object {
  if ($_.Line -match '([0-9A-Fa-f]{8})') { [convert]::ToUInt32($Matches[1], 16) } } | Select-Object -Unique)
if ($tgts.Count -gt 0) {
  Write-Output ("  distinct out-of-image targets ({0}):" -f $tgts.Count)
  $tgts | Select-Object -First 16 | ForEach-Object {
    $inside = ($_ -ge 0x82000000 -and $_ -lt 0x83620000)
    Write-Output ("      0x{0:X8}{1}" -f $_, $(if ($inside) { '   (INSIDE the image!)' } else { '' }))
  }
  Note (@($tgts | Where-Object { $_ -lt 0x82000000 -or $_ -ge 0x83620000 }).Count -eq $tgts.Count) `
        "criterion D: every recorded target is outside image=82000000-83620000"
}
Note ($oor.Count -ge 1) "criterion C: an OOR-IMAGE report line appeared"

Write-Output ''
Write-Output '########## 5. context, not asserted ##########'
$ci = @($cl | Select-String -Pattern 'CALL-CENSUS all_indirect=' | Select-Object -Last 1)
if ($ci) { Write-Output ("  $($ci.Line.Trim())") }
$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output ("  guest reached t={0}s" -f $ts)

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'OOR ROUND COMPLETE' } else { Write-Output "$($fails.Count) FAILED:"; $fails | ForEach-Object { "  - $_" } }
