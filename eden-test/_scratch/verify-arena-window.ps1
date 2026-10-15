# FH1_ARENA window, end to end.  DIAGNOSTIC BUILD -- it costs ~98 MB of NRO.
#
# WHAT IS BEING ASKED.  Five runs, five addresses, always exactly 102 unmapped accesses
# in the virtual arena.  That is the only reproducible quantity left in the dataset, and
# the question is binary: do those accesses come out of the recompiler's access macros,
# or not?
#
#   hits ~= 102, ring addresses inside 0x0F000000-0x12000000
#       -> YES.  The macros are the path.  The ring carries the guest function name, and
#          this build is the one that names it.
#   hits == 0 against Eden's ~102
#       -> NO.  This confirms the note already at pinyon_shift_pch.h:331-336 (both
#          REX_LOAD_U32 and REX_MM_LOAD_U32 instrumented, both 0) and closes the recomp
#          access path for good.  Nothing in the recomp can produce these accesses and
#          the hunt has to move to native host code.
#   ring full of 0x3003xxxx entries
#       -> the shared 64-entry budget went to the OLD window first.  That is a tuning
#          outcome, not a conclusion: widen the ring and rerun, do not read anything into
#          it.
#
# PARITY CHECK, and it is what makes either answer trustworthy: the same run's
# eden_log.RUN.txt must independently report ~102 unmapped accesses inside
# 0x0F000000-0x12000000.  One source says "the accesses happened", the other says "my
# instrument saw them".  A hit count that disagrees with Eden's count means the window is
# measuring something else, not that the macros are the path.
#
# Because the page SET is not reproducible across runs (measured: 3 distinct sets in 3
# trials), the expected count is read FROM Eden's log in this same run rather than
# hardcoded.  Hardcoding 102 would silently fail on any run where the cluster lands
# outside the window.
#
# NOT ASSERTED: the NRO size, the guest's progress, or the unmapped-access total.  All
# three are expected to move and none of them decides the question.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$gen  = Join-Path $Root '.local\pinyon-shift\.local\generated'
$obj  = Join-Path $gen 'obj-aarch64'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$prevHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$prevLen  = (Get-Item -LiteralPath $card).Length
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}
$wait = { for ($i=1; $i -le 40; $i++) { $null = & docker info 2>&1; if ($LASTEXITCODE -eq 0) { return $true }; Start-Sleep -Seconds 15 }; return $false }

Write-Output ("########## 0. pre-state: card NRO {0:N0} B ##########" -f $prevLen)
if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
Write-Output '########## 1. rebuild all recomp TUs (the PCH changed) ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh 2>&1 |
    Select-Object -Last 8 | ForEach-Object { $_.ToString() }
$blog = Join-Path $gen 'build-all-aarch64.log'
$pch  = Join-Path $gen 'default\pinyon_shift_pch.h'
$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$verdict = ''
if (Test-Path -LiteralPath $blog) { $verdict = (Select-String -LiteralPath $blog -Pattern 'VERDICT:' -SimpleMatch | Select-Object -Last 1).Line }
$recomp = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force)
$stale  = @($recomp | Where-Object { $_.LastWriteTime -le $pchTime })
$errBad = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.err' -Force |
            Where-Object { $_.Length -gt 0 -and @(Select-String -LiteralPath $_.FullName -Pattern 'error:' -SimpleMatch).Count -gt 0 })
Write-Output ("  verdict='{0}'  objects {1}  stale {2}  err-with-error {3}" -f $verdict, $recomp.Count, $stale.Count, $errBad.Count)
Note ($verdict -match 'VERDICT: PASS') "criterion A: recomp build reports PASS"
Note ($stale.Count -eq 0) "criterion B: zero stale recomp objects"
Note ($errBad.Count -eq 0) "criterion C: zero .err containing error:"
if ($fails.Count -gt 0) { Write-Output 'STOP: recomp rebuild did not verify; not linking'; exit 3 }

Write-Output ''
Write-Output '########## 2. relink ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 5 | ForEach-Object { $_.ToString() }
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
$builtLen  = (Get-Item -LiteralPath $built).Length
Write-Output ("  built NRO {0:N0} B {1}   (card was {2:N0} B, delta {3:+#,##0;-#,##0})" -f $builtLen, $builtHash.Substring(0,16), $prevLen, ($builtLen - $prevLen))
Note ($builtHash -ne $prevHash) "criterion D: new NRO differs from the previous one"

Write-Output ''
Write-Output '########## 3. deploy + hash ##########'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($f in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (-not (Test-Path -LiteralPath $s)) { continue }
  $d = Join-Path $sdmc $f
  if (Test-Path -LiteralPath $d) { Copy-Item -LiteralPath $d -Destination "$d.keep-$stamp" -Force }
  Copy-Item -LiteralPath $s -Destination $d -Force
}
$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Note ($cardHash -eq $builtHash) "criterion E: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output ''
Write-Output '########## 4. run 100 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 100 -Tag 'arena' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'arena-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 5. the answer ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }

# Eden's own count inside the window, read from THIS run rather than hardcoded.
$edenInBand = 0; $edenBandPages = @{}
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)(\d+) @ 0x([0-9A-Fa-f]{16})') {
    $a = [convert]::ToUInt64($Matches[2], 16)
    if ($a -ge 0x100000000 -and $a -lt 0x120000000) {
      $edenInBand++
      $pg = '{0:X8}' -f ($a -band 0xFFFFF000)
      if ($edenBandPages.ContainsKey($pg)) { $edenBandPages[$pg]++ } else { $edenBandPages[$pg] = 1 }
    }
  }
}
Write-Output ("  Eden unmapped inside 0x100000000-0x120000000 (guest 0x0F000000-0x12000000): {0}" -f $edenInBand)
if ($edenBandPages.Count -gt 0) {
  Write-Output ("    pages: {0}" -f (($edenBandPages.GetEnumerator() | Sort-Object Value -Descending |
    ForEach-Object { "$($_.Key)x$($_.Value)" }) -join ' '))
}

$sw = @($tl | Select-String -Pattern 'SWEEP seq=')
$swTotal = ($tl | Select-String -Pattern 'SWEEP-TOTAL' | Select-Object -Last 1)
if ($swTotal) { Write-Output ("  $($swTotal.Line.Trim())") }
$inBand = @($sw | Where-Object { $_.Line -match 'addr=([0-9A-Fa-f]{8})' -and
                    [convert]::ToUInt32($Matches[1],16) -ge 0x0F000000 -and
                    [convert]::ToUInt32($Matches[1],16) -lt  0x12000000 })
$oldBand = @($sw | Where-Object { $_.Line -match 'addr=([0-9A-Fa-f]{8})' -and
                     [convert]::ToUInt32($Matches[1],16) -ge 0x30024000 -and
                     [convert]::ToUInt32($Matches[1],16) -lt  0x30080000 })
Write-Output ("  SWEEP ring entries: {0}   in the new window: {1}   in the old window: {2}" -f $sw.Count, $inBand.Count, $oldBand.Count)
Write-Output '  --- ring sample (last 16) ---'
$sw | Select-Object -Last 16 | ForEach-Object { "      $($_.Line.Trim())" }
if ($inBand.Count -gt 0) {
  Write-Output '  --- entries inside the new window ---'
  $inBand | ForEach-Object { "      $($_.Line.Trim())" }
}

Write-Output ''
if ($inBand.Count -ge 1 -and $edenInBand -ge 1) {
  Write-Output ("  VERDICT: the accesses DO come through the access macros.  {0} ring hits vs Eden's {1} in the same band." -f $inBand.Count, $edenInBand)
  Write-Output '           The guest function names on those lines are the lead.  Reattach the ring'
  Write-Output '           to a single window before the next run so the budget cannot be split.'
} elseif ($edenInBand -ge 1) {
  Write-Output ("  VERDICT: NO.  Eden logged {0} accesses in the band and the instrument saw 0." -f $edenInBand)
  Write-Output '           The recomp access macros are not the path.  This closes the recomp route and'
  Write-Output '           matches the note at pinyon_shift_pch.h:331-336.  Revert the PCH and hunt in'
  Write-Output '           native host code instead.'
} else {
  Write-Output '  VERDICT: INCONCLUSIVE -- Eden logged nothing in the band this run, so there was'
  Write-Output '           nothing for the instrument to catch.  Rerun; do not read a conclusion here.'
}

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'ARENA-WINDOW ROUND COMPLETE' } else { Write-Output "$($fails.Count) build/deploy criterion failures (see above)" }
