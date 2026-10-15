# Instrument the path the sweep actually uses, end to end.
#
# Why: the guest's linear sweep over never-allocated memory produced 65,615 32-bit
# reads and the REX_LOAD_U32 probe fired 0 times on it (5 times on ordinary reads in
# the committed region).  Reason found by reading the PCH: codegen emits 32-bit reads
# at runtime-computed addresses through REX_MM_LOAD_U32, whose non-MMIO branch is a
# byte-for-byte identical raw read that had NO probe.  A linear sweep over a runtime
# pointer is exactly the case that takes that path.
#
# So this cycle: put FH1_SWEEP on the MM branch, narrow the window to the range the
# sweep actually occupies, and arm the probe out after 64 hits so the hot path costs
# one relaxed load and one compare instead of an atomic write per hit.
#
# The PCH changed, so all 233 guest TUs must be rebuilt.  That rebuild is the first
# real user of build-all-aarch64.sh's new content assertion, which is the point of
# having added it.
#
# Acceptance criteria, written before the run:
#   1. the rebuild actually happened (stale == 0, probe symbol present in a guest .o)
#   2. the newly linked NRO differs from the card, and the card hash == built hash
#   3. SWEEP-TOTAL hits > 5           -- the MM path is now feeding the probe
#   4. at least one SWEEP seq= line with a function name and an address in the window
#   5. guest survives >= 60 s          -- the probe did not kill it
#   6. facade registration unchanged   -- xmedia 19186 / speech 31749, 0 rejected
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$obj  = Join-Path $Root '.local\pinyon-shift\.local\generated\obj-aarch64'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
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
$beforeHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Write-Output ("  card NRO {0:N0} B {1}" -f (Get-Item -LiteralPath $card).Length, $beforeHash.Substring(0,16))
if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
Write-Output '########## 1. rebuild 233 guest TUs (PCH changed) ##########'
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh 2>&1 |
    Select-Object -Last 5 | ForEach-Object { $_.ToString() }
Write-Output ("  elapsed {0:N1} min" -f $sw.Elapsed.TotalMinutes)

# Do NOT trust rc.  Read the build's own verdict line, and independently re-count
# how many objects are older than the PCH they were compiled from.
$log = Join-Path $Root '.local\pinyon-shift\.local\generated\build-all-aarch64.log'
$pch = Join-Path $Root '.local\pinyon-shift\.local\generated\default\pinyon_shift_pch.h'
$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$verdict = ''
if (Test-Path -LiteralPath $log) { $verdict = (Select-String -LiteralPath $log -Pattern 'VERDICT:' -SimpleMatch | Select-Object -Last 1).Line }
Write-Output "  build verdict: $verdict"
$recomp = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force)
$stale  = @($recomp | Where-Object { $_.LastWriteTime -le $pchTime })
$errBad = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.err' -Force |
            Where-Object { $_.Length -gt 0 -and
              @(Select-String -LiteralPath $_.FullName -Pattern 'error:' -SimpleMatch).Count -gt 0 })
Write-Output ("  objects {0}  stale {1}  err-with-error {2}" -f $recomp.Count, $stale.Count, $errBad.Count)
Note ($verdict -match 'VERDICT: PASS') "criterion 1a: build script reports PASS"
Note ($stale.Count -eq 0) "criterion 1b: zero stale guest objects"
Note ($errBad.Count -eq 0) "criterion 1c: zero .err files containing error:"
if ($fails.Count -gt 0) { Write-Output 'STOP: the rebuild did not verify; not linking'; exit 3 }

Write-Output ''
Write-Output '########## 2. relink ##########'
if (-not (& $wait)) { Write-Output 'docker gone'; exit 1 }
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 6 | ForEach-Object { $_.ToString() }
Write-Output ("  elapsed {0:N1} min" -f $sw.Elapsed.TotalMinutes)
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
Write-Output ("  card  NRO {0:N0} B {1}" -f (Get-Item -LiteralPath $card).Length, $cardHash.Substring(0,16))
Note ($builtHash -ne $beforeHash) "criterion 2a: new NRO differs from the previous one"
Note ($cardHash -eq $builtHash) "criterion 2b: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output ''
Write-Output '########## 4. run 90 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 90 -Tag 'mmprobe' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'mmprobe-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.Name)"

Write-Output ''
Write-Output '########## 5. acceptance criteria ##########'
$cen = Join-Path $dir.FullName 'fh1_call_census.log'
$el  = Join-Path $dir.FullName 'eden_log.RUN.txt'
$cl = if (Test-Path -LiteralPath $cen) { [System.IO.File]::ReadAllLines($cen) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }

$tot = @($cl | Select-String -Pattern 'SWEEP-TOTAL' -SimpleMatch | Select-Object -Last 1)
Write-Output "  $($tot.Line)"
$hits = 0
if ($tot.Count -gt 0 -and $tot[0].Line -match 'hits=(\d+)') { $hits = [int]$Matches[1] }
Note ($hits -gt 5) "criterion 3: SWEEP hits=$hits > 5 (the MM path feeds the probe now)"

$seq = @($cl | Select-String -Pattern 'SWEEP seq=' -SimpleMatch)
Write-Output "  SWEEP seq lines: $($seq.Count)"
$seq | Select-Object -First 12 | ForEach-Object { "      $($_.Line.Trim())" }
$inWin = @($seq | Where-Object { $_.Line -match 'addr=([0-9A-Fa-f]{8})' -and
          [convert]::ToUInt32($Matches[1],16) -ge 0x30024000 -and [convert]::ToUInt32($Matches[1],16) -lt 0x30080000 })
Note ($inWin.Count -ge 1) "criterion 4: at least one recorded address inside the sweep window ($($inWin.Count))"
if ($inWin.Count -gt 0) {
  $fns = @($inWin | ForEach-Object { if ($_.Line -match 'fn=(\S+)') { $Matches[1] } } | Sort-Object -Unique)
  Write-Output "      guest functions seen sweeping: $($fns -join ', ')"
}

$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output "  guest reached t=$ts s"
Note ([double]$ts -ge 60) "criterion 5: guest survived >= 60 s"

$fac = @($cl | Select-String -Pattern 'functions registered' -SimpleMatch)
$fac | ForEach-Object { "      $($_.Line.Trim())" }
$facOk = @($fac | Where-Object { $_.Line -match '0 rejected' }).Count
Note ($facOk -ge 2) "criterion 6: both facades still registered with 0 rejected"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'MM PROBE VERIFIED'; exit 0 }
Write-Output "$($fails.Count) FAILED:"
$fails | ForEach-Object { "  - $_" }
exit 1
