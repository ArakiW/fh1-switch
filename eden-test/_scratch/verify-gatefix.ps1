# The gate fix, end to end, with the verification that would have caught tonight's
# false A/B built in.
#
# What changed and why:
#   kernel_state.cpp LoadUserModule gated the whole recompiled-module wiring block
#   on `!recomp->shared_lib_name.empty()`.  On Switch a recompiled module is linked
#   into the NRO and has NO shared library, and that block is the only thing in the
#   SDK that calls FunctionDispatcher::InitializeFunctionTable.  So the facades
#   never got a module range, SetFunction rejected all 19,186 of their mappings,
#   and the guest died on `Execute(88050800): function not in function table`.
#   Measured before the fix: exactly one
#     "Function table initialized for module: code=823E0000 image=82000000"
#   i.e. the main title only.
#
# Acceptance criteria, written BEFORE the run.  All five must hold or this is a FAIL:
#   1. the newly linked NRO is byte-different from the one on the SD card
#   2. after deploy, the SD-card NRO's SHA-256 EQUALS the built NRO's SHA-256
#   3. "Function table initialized for module:" appears 3 times (title + 2 facades)
#   4. a "functions registered, N rejected" line exists with N == 0
#   5. "not in function table" and "indirect.unregistered" appear 0 times
# Criterion 2 exists because on 2026-10-05 a relink produced a 125,767,736 B NRO
# that was never deployed, two runs executed identical bytes, and an entire
# A/B conclusion was drawn from a variable that had not changed.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$fails = @()

function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}

Write-Output '########## 0. pre-state ##########'
$beforeHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$beforeLen  = (Get-Item -LiteralPath $card).Length
Write-Output ("  SD card NRO: {0:N0} B  {1}" -f $beforeLen, $beforeHash.Substring(0,16))

$wait = {
  for ($i = 1; $i -le 40; $i++) {
    $null = & docker info 2>&1
    if ($LASTEXITCODE -eq 0) { return $true }
    Start-Sleep -Seconds 15
  }
  return $false
}
if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
Write-Output '########## 1. relink (recompiles kernel_state.cpp) ##########'
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 14 | ForEach-Object { $_.ToString() }
Write-Output ("  elapsed {0:N1} min" -f $sw.Elapsed.TotalMinutes)

$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO produced'; exit 4 }
$builtLen  = (Get-Item -LiteralPath $built).Length
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
Write-Output ("  built  NRO: {0:N0} B  {1}" -f $builtLen, $builtHash.Substring(0,16))
Note ($builtHash -ne $beforeHash) "criterion 1: built NRO differs from the one on the card"

Write-Output ''
Write-Output '########## 2. deploy ##########'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($f in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (-not (Test-Path -LiteralPath $s)) { Write-Output "  (absent) $f"; continue }
  $d = Join-Path $sdmc $f
  if (Test-Path -LiteralPath $d) { Copy-Item -LiteralPath $d -Destination "$d.keep-$stamp" -Force }
  Copy-Item -LiteralPath $s -Destination $d -Force
  Write-Output ("  {0,-32} {1,12:N0} B" -f $f, (Get-Item -LiteralPath $d).Length)
}

$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$cardLen  = (Get-Item -LiteralPath $card).Length
Write-Output ("  card   NRO: {0:N0} B  {1}" -f $cardLen, $cardHash.Substring(0,16))
Note ($cardHash -eq $builtHash) "criterion 2: SD-card NRO hash == built NRO hash"
if ($cardHash -ne $builtHash) {
  Write-Output 'STOP: the card is not running the binary that was just built.'
  Write-Output '      Any result from the run below would be about the OLD binary.'
  exit 5
}

Write-Output ''
Write-Output '########## 3. run 60 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 60 -Tag 'gatefix' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :|sizeMB  :' | ForEach-Object { $_.Line }

$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'gatefix-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.Name)"

Write-Output ''
Write-Output '########## 4. the five acceptance criteria ##########'
$trace = Join-Path $dir.FullName 'fh1_trace.log'
$elog  = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $trace) { [System.IO.File]::ReadAllLines($trace) } else { @() }
$el = if (Test-Path -LiteralPath $elog)  { [System.IO.File]::ReadAllLines($elog) }  else { @() }

$mods = @($tl | Select-String -Pattern 'Function table initialized for module' -SimpleMatch)
Write-Output "  module registrations: $($mods.Count)"
$mods | ForEach-Object { "      $($_.Line.Trim())" }
Note ($mods.Count -eq 3) "criterion 3: exactly 3 module registrations (title + xmedia + speech)"

# criterion 3b: the new code's own line, so a PASS cannot come from some other path
# having started registering facades on its own.
$rr = @($tl | Select-String -Pattern 'module range registered' -SimpleMatch)
Write-Output "  'module range registered' lines: $($rr.Count)"
$rr | ForEach-Object { "      $($_.Line.Trim())" }
Note ($rr.Count -eq 2) "criterion 3b: both facades report a registered module range"
$refused = @($tl | Select-String -Pattern 'InitializeFunctionTable refused' -SimpleMatch)
Note ($refused.Count -eq 0) "criterion 3c: InitializeFunctionTable refused nothing"
$refused | ForEach-Object { "      $($_.Line.Trim())" }

$reg = @($tl | Select-String -Pattern 'functions registered' -SimpleMatch)
Write-Output "  registration lines: $($reg.Count)"
$reg | ForEach-Object { "      $($_.Line.Trim())" }
$zeroRej = @($reg | Where-Object { $_.Line -match 'registered,\s*0 rejected' })
Note ($reg.Count -ge 1 -and $zeroRej.Count -ge 1) "criterion 4: a 'registered, 0 rejected' line exists"

# criterion 4b: the per-facade counts, cross-checked against the mapping counts the
# loader printed.  A facade that registered "0 rejected" but far fewer than it loaded
# would mean RegisterTable skipped most of the table (host==nullptr / guest==0), which
# looks like success in the log but is not.
#
# NB: do NOT look for FunctionDispatcher::RegisterModule's own
# "Module '{}' registered {} functions" line here.  That is REXLOG_INFO, which goes to
# a log channel the SD trace sink does not capture; only RegisterTable's tracef does.
# An earlier revision of this script failed on exactly that, and the failure was the
# criterion's fault, not the fix's.
$expect = @{ xmedia = 19186; speech = 31749 }
foreach ($k in $expect.Keys) {
  $line = @($reg | Where-Object { $_.Line -match "facade $k:" })
  if ($line.Count -gt 0 -and $line[-1].Line -match 'facade ' + $k + ': (\d+) functions registered, (\d+) rejected') {
    $n = [int]$Matches[1]; $rj = [int]$Matches[2]
    Note ($rj -eq 0 -and $n -ge ($expect[$k] * 0.99)) "criterion 4b[$k]: $n registered, $rj rejected (expected >= $($expect[$k]))"
  } else {
    Note $false "criterion 4b[$k]: no parsable 'facade $k: N functions registered, M rejected' line"
  }
}

$bad = 0
foreach ($f in @($tl, $el)) {
  $bad += @($f | Select-String -Pattern 'not in function table','indirect.unregistered' -SimpleMatch).Count
}
Note ($bad -eq 0) "criterion 5: zero 'not in function table' / 'indirect.unregistered' (found $bad)"

$lastTs = ''
if ($el.Count -gt 0 -and $el[-1] -match '^\[\s*([0-9.]+)\]') { $lastTs = $Matches[1] }
Write-Output "  guest reached t=$lastTs s"
Note ([double]$lastTs -gt 30) "extra: guest passed t=30 s (the wall used to be ~27 s)"

Write-Output ''
if ($fails.Count -eq 0) {
  Write-Output 'GATE FIX VERIFIED -- all five criteria hold'
  exit 0
}
Write-Output "$($fails.Count) CRITERION/CRITERIA FAILED:"
$fails | ForEach-Object { "  - $_" }
exit 1
