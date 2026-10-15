# PHYS-UNMAPPED probe, end to end.  THIS IS A MEASUREMENT RUN, NOT A FIX.
#
# What was changed.  Memory::AccessViolationCallback (xmemory.cpp) had its probe placed
# AFTER the guard
#     if (host < virtual_membase_ || host >= physical_membase_) return false;
# while the MMIO window the callback is installed over (xmemory.cpp:267) is
#     [virtual_membase_, physical_membase_ + 0x1FFFFFFF]  =  [0x100000000, 0x3FFFFFFF]
# The faulting address 0x21E06B3FE0 is inside that window but >= physical_membase_
# (0x200000000), so the callback returned before reaching the probe.  Hence
# "GUEST-UNMAPPED" = 0 in fh1_trace.log while "AR grant" = 72 in the same file.
#
# The fix is a LOG-ONLY branch placed BEFORE the guard.  Every return value is unchanged,
# so this run is expected to reproduce the stall exactly.  What it buys is the guest
# function that computes the out-of-bounds physical address.
#
# Acceptance criteria, written before the run:
#   1. the link produces an NRO that CONTAINS the string "PHYS-UNMAPPED".  This is the
#      only check that proves the probe reached the binary rather than just the source.
#   2. the new NRO differs from the previous, and the SD-card hash == the built hash.
#   3. THE POINT: at least one "PHYS-UNMAPPED" line appears in fh1_trace.log.  If it is
#      0, the fault does NOT route through our MMIO callback at all and a different hook
#      is required -- that is a real result, not a failed test.
#   4. the host address on those lines equals the one the emulator logged
#      (0x21E06B3FE0).  Parity across two independent sinks; this is what rules out
#      "the probe caught a different, unrelated fault".
#   5. no regression: the three pre-commit lines are still present and none say FAILED.
#   6. the guest survives the run.
#
# Deliberately NOT asserted: any change in the unmapped-access count or in the guest's
# execution rate.  A log-only probe cannot change either, so asserting them would be
# asserting noise.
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

Write-Output '########## 0. pre-state ##########'
Write-Output ("  card NRO {0:N0} B {1}" -f $prevLen, $prevHash.Substring(0,16))

Write-Output ''
Write-Output '########## 1. relink (host TUs only; no recomp TU was touched) ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 6 | ForEach-Object { $_.ToString() }
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO produced'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
$builtLen  = (Get-Item -LiteralPath $built).Length
Write-Output ("  built NRO {0:N0} B {1}" -f $builtLen, $builtHash.Substring(0,16))
Note ($builtHash -ne $prevHash) "criterion 2a: new NRO differs from the previous one"

Write-Output ''
Write-Output '########## 2. the probe string is really inside the NRO ##########'
$strFile = Join-Path $env:TEMP 'fh1-nro-strings.txt'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    ac-switch-builder-llvm18:latest `
    strings -a /work/out/fh1-trace/fh1-switch.nro 2>&1 |
    Out-File -LiteralPath $strFile -Encoding utf8
foreach ($needle in 'PHYS-UNMAPPED','past_heap=','Pre-committed guest') {
  $c = @(Select-String -LiteralPath $strFile -Pattern $needle -SimpleMatch).Count
  Note ($c -ge 1) "criterion 1: NRO contains '$needle' (x$c)"
}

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
Note ($cardHash -eq $builtHash) "criterion 2b: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output ''
Write-Output '########## 4. run 120 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 120 -Tag 'physprobe' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'physprobe-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 5. acceptance criteria ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }
Write-Output ("  trace log {0} lines, eden log {1} lines" -f $tl.Count, $el2.Count)

$pu = @($tl | Select-String -Pattern 'PHYS-UNMAPPED' -SimpleMatch)
$pu | Select-Object -First 12 | ForEach-Object { "      $($_.Line.Trim())" }
Note ($pu.Count -ge 1) "criterion 3: at least one PHYS-UNMAPPED line (got $($pu.Count))"

# criterion 4 -- parity with the emulator's own log.  This is what makes the probe's
# output trustworthy: two independent sinks must name the same address.
$probeAddrs = @($pu | ForEach-Object {
    if ($_.Line -match 'host=([0-9A-Fa-f]{16})') { $Matches[1].ToUpper() } } | Select-Object -Unique)
$edenAddrs  = @($el2 | ForEach-Object {
    if ($_ -match 'Unmapped (?:Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') { $Matches[1].ToUpper() } } |
    Select-Object -Unique | Where-Object { $_ -like '21E06B*' })
Write-Output ("  probe host addrs : {0}" -f (($probeAddrs | Select-Object -First 6) -join ', '))
Write-Output ("  eden  21E06B*    : {0}" -f (($edenAddrs  | Select-Object -First 6) -join ', '))
$overlap = @($probeAddrs | Where-Object { $edenAddrs -contains $_ })
Note ($overlap.Count -ge 1) "criterion 4: probe and emulator name the same host address (overlap $($overlap.Count))"

$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
$pc | ForEach-Object { "      $($_.Line.Trim())" }
Note (@($pc | Where-Object { $_.Line -notmatch 'FAILED' }).Count -ge 3) "criterion 5: all three pre-commit lines present and not FAILED"

$ts = '0'
if ($el2.Count -gt 0 -and $el2[-1] -match '^\[\s*([0-9.]+)\]') { $ts = $Matches[1] }
Write-Output "  guest reached t=$ts s"
Note ([double]$ts -ge 110) "criterion 6: guest survived the full 120 s run"

Write-Output ''
Write-Output '########## 6. informational: is the stall reproduced as expected? ##########'
$inStorm = 0
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $a = [convert]::ToUInt64($Matches[2], 16)
    if ($a -ge 0x21E06B3000 -and $a -lt 0x21E06B5000) { $inStorm++ }
  }
}
Write-Output ("  unmapped accesses inside 0x21E06B3000-0x21E06B5000: {0}  (expected: large, this is a log-only build)" -f $inStorm)

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'PHYS-PROBE ROUND COMPLETE'; exit 0 }
Write-Output "$($fails.Count) FAILED:"
$fails | ForEach-Object { "  - $_" }
exit 1
