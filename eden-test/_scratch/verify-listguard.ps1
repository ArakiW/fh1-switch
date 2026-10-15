# UNINITIALISED-LIST GUARD, end to end.  THIS IS THE ROUND THAT TRIES TO REMOVE THE WALL.
#
# THE PATCH.  recomp.32.cpp, sub_82A7C890, one comparison:
#     -    if (ctx.cr6.eq) goto loc_82A7C8E8;
#     +    if (ctx.cr6.eq || ctx.r11.u32 == 0u) goto loc_82A7C8E8;
# It reuses ctx.r11, which already holds the list head read one instruction earlier, and
# adds no constant.  For a correctly initialised list the extra test is false and control
# falls through exactly as before.
#
# THE REASONING, and it is not an inference.  sub_82A7C890 drains a circular callback list
# under the critical section at guest 0x83296E20, terminated by a self-referential sentinel
# at guest 0x83296E3C.  That head is never written -- map-8329-block.py finds exactly two
# functions in the whole binary touching the pair, and neither initialises it.  With head
# == 0 the loop walks node->next and node->callback off a NULL base and `next != sentinel`
# is true forever.  The probe-free and instrumented runs both log the same NULL-relative
# offset signature (+0x0..+0x18, +0x20..+0x38, +0x40..+0x58, the last 5,784 each), which
# is a 32-byte node walked from base 0, and fh1_crash.log's live thread dump has this
# function on thread F8000374's stack at 0x82A7C8E0 holding F8000370.
#
# ACCEPTANCE, in order of how much it would mean:
#   A. the build verifies (VERDICT PASS, stale 0, err-with-error 0) and recomp.32.o is NEWER
#      than the patched .cpp -- otherwise the link silently archives the old object, which
#      is how an edit produces two byte-identical runs
#   B. THE POINT: the NULL-relative offsets drop. Concretely, the count of unmapped
#      accesses at addresses below 0x1000 falls far below the 23,288 the probe-free
#      control run recorded. If it is unchanged, the guard did not remove the walk and
#      the walk is not this loop.
#   C. the guest gets further, or graphics imports finally appear. Neither is asserted as
#      a pass condition: the run is nondeterministic and both have been in the noise band.
#   D. no regression: 14 startup marks, guest main thread launched, three pre-commit lines.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$gen  = Join-Path $Root '.local\pinyon-shift\.local\generated'
$objN = Join-Path $gen 'obj-noprobe'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-noprobe'
$card = Join-Path $sdmc 'fh1-switch.nro'
$prevHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$prevLen  = (Get-Item -LiteralPath $card).Length
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}

Write-Output ("########## 0. pre-state: card NRO {0:N0} B ##########" -f $prevLen)
$patched = Join-Path $gen 'default\pinyon_shift_recomp.32.cpp'
$pTime = (Get-Item -LiteralPath $patched).LastWriteTime
$o32 = Join-Path $objN 'pinyon_shift_recomp.32.o'
Write-Output ("  patched source mtime: {0:HH:mm:ss}" -f $pTime)
if (Test-Path -LiteralPath $o32) { Write-Output ("  recomp.32.o mtime  : {0:HH:mm:ss}" -f (Get-Item -LiteralPath $o32).LastWriteTime) }
else { Write-Output '  recomp.32.o: absent (will be built)' }

Write-Output ''
Write-Output '########## 1. recomp rebuild (only the stale units) ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    devkitpro/devkita64:20260219 `
    bash /work/.local/pinyon-shift/.local/generated/build-all-noprobe.sh 2>&1 |
    Select-Object -Last 10 | ForEach-Object { $_.ToString() }
$blog = Join-Path $gen 'build-all-noprobe.log'
$verdict = ''
if (Test-Path -LiteralPath $blog) { $verdict = (Select-String -LiteralPath $blog -Pattern 'VERDICT:' -SimpleMatch | Select-Object -Last 1).Line }
Write-Output ("  verdict: {0}" -f $verdict)
Note ($verdict -match 'VERDICT: PASS') "criterion A1: recomp build PASS"
$oTime = if (Test-Path -LiteralPath $o32) { (Get-Item -LiteralPath $o32).LastWriteTime } else { [datetime]::MinValue }
Note ($oTime -gt $pTime) "criterion A2: recomp.32.o is NEWER than the patched source (else the edit is not in the link)"
if ($oTime -le $pTime) { Write-Output 'STOP: not linking a stale object'; exit 3 }

Write-Output ''
Write-Output '########## 2. relink + deploy ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-noprobe.sh 2>&1 |
    Select-Object -Last 4 | ForEach-Object { $_.ToString() }
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
$builtLen  = (Get-Item -LiteralPath $built).Length
Write-Output ("  built {0:N0} B {1}  (delta {2:+#,##0;-#,##0})" -f $builtLen, $builtHash.Substring(0,16), ($builtLen - $prevLen))
Note ($builtHash -ne $prevHash) "criterion A3: NRO differs from the unpatched one on the card"
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
Copy-Item -LiteralPath $card -Destination "$card.keep-unpatched-$stamp" -Force
Copy-Item -LiteralPath $built -Destination $card -Force
Note ((Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash -eq $builtHash) "criterion A4: card hash == built hash"

Write-Output ''
Write-Output '########## 3. run 120 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 120 -Tag 'guard' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'guard-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 4. THE ANSWER ##########'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }
$tl  = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$off = @{}
$lowUnmapped = 0; $total = 0
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $total++
    $a = [convert]::ToUInt64($Matches[2], 16)
    if ($a -lt 0x1000) {
      $lowUnmapped++
      $k = '0x{0:X}' -f $a
      if ($off.ContainsKey($k)) { $off[$k]++ } else { $off[$k] = 1 }
    }
  }
}
Write-Output ("  unmapped total {0}   of which at addresses < 0x1000: {1}   (control run: 23,288)" -f $total, $lowUnmapped)
Write-Output '  low offsets:'
$off.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 14 |
  ForEach-Object { Write-Output ("      {0,-10} {1}" -f $_.Key, $_.Value) }
Note ($lowUnmapped -lt 5000) "criterion B: the NULL walk is gone (got $lowUnmapped, control was 23,288)"

Write-Output ''
$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output ("  guest reached t={0}s   (probe-free control: 100.2)" -f $ts)
Write-Output '  pages:'
$pages = @{}
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $a = [convert]::ToUInt64($Matches[2], 16)
    $pg = '0x{0:X8}' -f ($a -band 0xFFFFF000)
    if ($pages.ContainsKey($pg)) { $pages[$pg]++ } else { $pages[$pg] = 1 }
  }
}
if ($pages.Count -eq 0) { Write-Output '    (no unmapped accesses at all)' }
$pages.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 8 |
  ForEach-Object { Write-Output ("    {0}  {1}" -f $_.Key, $_.Value) }

Write-Output ''
Write-Output '########## 5. no regression ##########'
$marks = @($tl | Select-String -Pattern 'MARK ' -SimpleMatch)
Write-Output ("  startup marks: {0}" -f $marks.Count)
Note ($marks.Count -ge 14) "criterion D1: 14 startup marks"
Note (@($marks | Where-Object { $_.Line -match 'GUEST MAIN THREAD LAUNCHED' }).Count -ge 1) "criterion D2: guest main thread launched"
$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
$pc | ForEach-Object { "      $($_.Line.Trim())" }
Note (@($pc | Where-Object { $_.Line -notmatch 'FAILED' }).Count -ge 3) "criterion D3: three pre-commit lines, none FAILED"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'GUARD ROUND COMPLETE' } else { Write-Output "$($fails.Count) FAILED:"; $fails | ForEach-Object { "  - $_" } }
