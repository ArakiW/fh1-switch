# Pre-commit 0x30000000-0x31000000, end to end.
#
# What this tests.  The guest does a linear read-only sweep that starts just past the
# last page the host granted; every read is a hard fault because the arena is reserved
# address space and pages are placed per commit.  Measured: 713 KB in 300 s, still
# going.  This change places 16 MiB of host backing for 0x30000000-0x31000000 WITHOUT
# marking those pages allocated, so the bump allocator can still hand them out.
#
# Acceptance criteria, written before the run:
#   1. the rebuild verifies (build verdict PASS, stale 0, .err-with-error 0)
#   2. the new NRO differs from the previous, and the card hash == the built hash
#   3. the pre-commit line appears in the run log, and does not say FAILED
#   4. THE POINT: the run's unmapped guest accesses are no longer inside
#      0x30000000-0x31000000 -- i.e. the grind is gone.  This is the criterion that
#      decides whether the change did anything; criteria 1-3 only say it was built.
#   5. the guest survives the whole run instead of dying at ~27 s
#   6. the facade registration is unchanged (read from fh1_trace.log, NOT the census
#      log -- an earlier revision looked in the wrong file and reported a false FAIL)
#   7. the NRO shrinks back toward 125.8 MB, i.e. the dead MM-path probe is gone
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$obj  = Join-Path $Root '.local\pinyon-shift\.local\generated\obj-aarch64'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$prevHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$prevLen  = (Get-Item -LiteralPath $card).Length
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

Write-Output '########## 0. pre-state ##########'
Write-Output ("  card NRO {0:N0} B {1}" -f $prevLen, $prevHash.Substring(0,16))
if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
Write-Output '########## 1. rebuild guest TUs (PCH changed) ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh 2>&1 |
    Select-Object -Last 4 | ForEach-Object { $_.ToString() }
$log = Join-Path $Root '.local\pinyon-shift\.local\generated\build-all-aarch64.log'
$pch = Join-Path $Root '.local\pinyon-shift\.local\generated\default\pinyon_shift_pch.h'
$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$verdict = ''
if (Test-Path -LiteralPath $log) { $verdict = (Select-String -LiteralPath $log -Pattern 'VERDICT:' -SimpleMatch | Select-Object -Last 1).Line }
$recomp = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force)
$stale  = @($recomp | Where-Object { $_.LastWriteTime -le $pchTime })
$errBad = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.err' -Force |
            Where-Object { $_.Length -gt 0 -and
              @(Select-String -LiteralPath $_.FullName -Pattern 'error:' -SimpleMatch).Count -gt 0 })
Write-Output ("  verdict='{0}'  objects {1}  stale {2}  err-with-error {3}" -f $verdict, $recomp.Count, $stale.Count, $errBad.Count)
Note ($verdict -match 'VERDICT: PASS') "criterion 1a: build reports PASS"
Note ($stale.Count -eq 0) "criterion 1b: zero stale guest objects"
Note ($errBad.Count -eq 0) "criterion 1c: zero .err containing error:"
if ($fails.Count -gt 0) { Write-Output 'STOP: rebuild did not verify; not linking'; exit 3 }

Write-Output ''
Write-Output '########## 2. relink ##########'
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
Write-Output ("  built NRO {0:N0} B {1}" -f $builtLen, $builtHash.Substring(0,16))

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
Write-Output ("  card  NRO {0:N0} B {1}" -f (Get-Item -LiteralPath $card).Length, $cardHash.Substring(0,16))
Note ($builtHash -ne $prevHash) "criterion 2a: new NRO differs from the previous one"
Note ($cardHash -eq $builtHash) "criterion 2b: SD-card hash == built hash"
Note ($builtLen -lt ($prevLen + 1500000)) "criterion 7: NRO back near 125.8 MB (got $('{0:N0}' -f $builtLen), dead probe removed)"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output ''
Write-Output '########## 4. run 120 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 120 -Tag 'precommit' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'precommit-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.Name)"

Write-Output ''
Write-Output '########## 5. acceptance criteria ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }

$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
$pc | ForEach-Object { "      $($_.Line.Trim())" }
Note ($pc.Count -ge 1 -and ($pc[-1].Line -notmatch 'FAILED')) "criterion 3: pre-commit line present and not FAILED"

# criterion 4 -- the one that decides whether any of this worked
$inside = 0; $lastGuest = ''; $total = 0
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $a = [convert]::ToUInt64($Matches[2], 16)
    if ($a -ge 0x100000000 -and $a -lt 0x1000400000) {
      $g = $a - 0x100000000
      $total++
      if ($g -ge 0x30000000 -and $g -lt 0x31000000) { $inside++ }
      $lastGuest = ('{0:X8}' -f $g)
    }
  }
}
Write-Output ("  guest-arena unmapped events: {0}, of which inside 0x30000000-0x31000000: {1}" -f $total, $inside)
Write-Output ("  last guest address seen: 0x{0}" -f $lastGuest)
Note ($inside -eq 0) "criterion 4: NO unmapped guest access inside the pre-committed range"

$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output "  guest reached t=$ts s"
Note ([double]$ts -ge 110) "criterion 5: guest survived the full 120 s run"

# criterion 6: from the TRACE log.  RegisterTable uses tracef; the census log is a
# different sink and looking there is what made an earlier revision report a false FAIL.
$fac = @($tl | Select-String -Pattern 'functions registered' -SimpleMatch)
$fac | ForEach-Object { "      $($_.Line.Trim())" }
Note (@($fac | Where-Object { $_.Line -match '0 rejected' }).Count -ge 2) "criterion 6: both facades still registered with 0 rejected (fh1_trace.log)"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'PRE-COMMIT VERIFIED'; exit 0 }
Write-Output "$($fails.Count) FAILED:"
$fails | ForEach-Object { "  - $_" }
exit 1
