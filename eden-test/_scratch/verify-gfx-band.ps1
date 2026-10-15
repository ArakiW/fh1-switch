# GFX-BAND measurement round.  HOST-ONLY (the PCH was not touched, so no 234-TU rebuild).
#
# THE QUESTION, and the two possible answers are both worth having:
#   GFX-BAND inband > 0, four hits > 0  -> the guest DID enter the graphics bring-up.
#                                        The static chain's function-pointer boundary is
#                                        crossable; next step is to find the table that
#                                        holds sub_82DCEC28.
#   inband == 0                        -> the guest never dispatched into the graphics
#                                        band at all.  The wall is STRICTLY BEFORE
#                                        0x829E0000, and static analysis of the recomp
#                                        is exhausted -- the next step must be dynamic.
#
# Acceptance criteria, written before the run:
#   A. link succeeds; NRO differs from the one on the card; card hash == built hash
#   B. 'GFX-BAND' is present in the NRO (the new report line really shipped)
#   C. the run emits a GFX-BAND line
#   D. no regression: 14 startup marks, guest main thread launched, pre-commit lines clean
#   E. reported, NOT asserted: the four per-address hit counts and inband. Those are the
#      measurement; asserting them here would be asserting the answer, not the test.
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
Write-Output '  NOTE: the card currently holds the PROBE-FREE build. This round puts the'
Write-Output '        instrumented one back, because GFX-BAND lives in the census hook.'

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
Write-Output ("  built {0:N0} B {1}  (delta {2:+#,##0;-#,##0} B)" -f $builtLen, $builtHash.Substring(0,16), ($builtLen - $prevLen))
Note ($builtHash -ne $prevHash) "criterion A1: NRO differs from the card's"
Note ($builtLen -gt $prevLen) "criterion A2: the instrumented build is back (larger than the probe-free one)"

Write-Output ''
Write-Output '########## 2. the new report line is really in the binary ##########'
$strFile = Join-Path $env:TEMP 'fh1-nro-strings2.txt'
& docker run --rm -v 'E:\AI\FH1_SWITCH:/work' ac-switch-builder-llvm18:latest `
    strings -a /work/out/fh1-trace/fh1-switch.nro 2>&1 | Out-File -LiteralPath $strFile -Encoding utf8
foreach ($n in 'GFX-BAND','OOR-IMAGE','CALL-CENSUS','Pre-committed guest') {
  $c = @(Select-String -LiteralPath $strFile -Pattern $n -SimpleMatch).Count
  Write-Output ("  {0,-22} x{1}" -f $n, $c)
}
Note (@(Select-String -LiteralPath $strFile -Pattern 'GFX-BAND' -SimpleMatch).Count -ge 1) "criterion B: GFX-BAND shipped in the NRO"

Write-Output ''
Write-Output '########## 3. deploy ##########'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
Copy-Item -LiteralPath $card -Destination "$card.keep-noprobe-$stamp" -Force
foreach ($f in 'ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (Test-Path -LiteralPath $s) { Copy-Item -LiteralPath $s -Destination (Join-Path $sdmc $f) -Force }
}
Copy-Item -LiteralPath $built -Destination $card -Force
Note ((Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash -eq $builtHash) "criterion A3: card hash == built hash"

Write-Output ''
Write-Output '########## 4. run 120 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 120 -Tag 'gfx' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'gfx-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 5. THE MEASUREMENT ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$cc = Join-Path $dir.FullName 'fh1_call_census.log'   # WatchEmit's sink
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$cl = if (Test-Path -LiteralPath $cc) { [System.IO.File]::ReadAllLines($cc) } else { @() }
Write-Output ("  trace {0} lines, census {1} lines" -f $tl.Count, $cl.Count)

$gb = @($cl | Select-String -Pattern 'GFX-BAND' -SimpleMatch)
Write-Output '  --- GFX-BAND, last report ---'
if ($gb.Count -gt 0) {
  $start = $gb[-1].LineNumber
  $cl | Select-Object -Skip ($start - 1) -First 6 | ForEach-Object { "      $($_.Trim())" }
  Write-Output ("  reports seen: {0}" -f $gb.Count)
  Note ($gb.Count -ge 1) "criterion C: the run emitted a GFX-BAND line"
} else {
  Note $false "criterion C: no GFX-BAND line in the census log"
  Write-Output '  (checked trace log too:)'
  Write-Output ("    GFX-BAND in fh1_trace.log: {0}" -f @(Select-String -LiteralPath $tr -Pattern 'GFX-BAND' -SimpleMatch -ErrorAction SilentlyContinue).Count)
}

$ci = @($cl | Select-String -Pattern 'CALL-CENSUS all_indirect=' | Select-Object -Last 1)
if ($ci) { Write-Output "  $($ci.Line.Trim())" }
$oor = @($cl | Select-String -Pattern 'OOR-IMAGE' -SimpleMatch | Select-Object -Last 1)
if ($oor) { Write-Output "  $($oor.Line.Trim())" }

Write-Output ''
Write-Output '########## 6. no regression ##########'
$marks = @($tl | Select-String -Pattern 'MARK ' -SimpleMatch)
Write-Output ("  startup marks: {0}" -f $marks.Count)
Note ($marks.Count -ge 14) "criterion D1: 14 startup marks"
Note (@($marks | Where-Object { $_.Line -match 'GUEST MAIN THREAD LAUNCHED' }).Count -ge 1) "criterion D2: guest main thread launched"
$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
Note (@($pc | Where-Object { $_.Line -notmatch 'FAILED' }).Count -ge 3) "criterion D3: three pre-commit lines, none FAILED"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'GFX ROUND COMPLETE' } else { Write-Output "$($fails.Count) FAILED:"; $fails | ForEach-Object { "  - $_" } }
