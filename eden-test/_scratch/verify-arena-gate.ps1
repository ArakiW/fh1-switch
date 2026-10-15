# ARENA GATE fix, end to end.  This is the round that should finally produce a name.
#
# THE BUG.  xmemory.cpp passed `physical_membase_ + 0x1FFFFFFF` as membase_end to
# MMIOHandler::Install.  0x1FFFFFFF is a 32-bit-era size (2 GiB - 1) that was never
# converted when the base moved to 4 GiB, so on 64-bit:
#     virtual_membase_ = 0x100000000  (4,294,967,296)
#     memory_end_      = 0x3FFFFFFF    (1,073,741,823)   <- BELOW the start
# and mmio_handler.cpp:382 evaluates
#     fault_address < virtual_membase_ || fault_address > memory_end_
# which is therefore true for EVERY address.  Memory::AccessViolationCallback was
# unreachable by construction.  That is why GUEST-UNMAPPED read 0 across four runs while
# the same XM_MSG channel was demonstrably live (AR grant x72) and while runs had 25,289
# unmapped accesses inside the arena.
#
# THE FIX.  physical_membase_ + 0x100000000ull, from the view layout at xmemory.cpp:216-233.
# Behaviour is unchanged: the callback's own guard (host < virtual_membase_ ||
# host >= physical_membase_) still decides, so a physical-half fault returns false exactly
# as it did when the function was unreachable.  The fix adds a call and a log line, and
# changes no return value.
#
# The recomp rebuild is NOT optional here even though only a host TU changed: the 233
# objects on disk were compiled against a PCH that carried a since-retracted FH1_ARENA
# window, and build-all-aarch64.sh's staleness check compares .o against .cpp only -- it
# does not look at the PCH.  Without the rebuild the 36 MB probe would silently stay in
# the NRO and this round would be testing two changes at once.
#
# Acceptance criteria:
#   A. recomp build PASS, zero stale, zero .err containing error:
#   B. NRO returns near the pre-probe size (it was 163,926,072 B with FH1_ARENA, and
#      127,922,232 B before it).  Landing near the smaller number is the evidence the
#      probe is actually gone rather than merely retracted in source.
#   C. card hash == built hash
#   D. THE POINT: at least one ARENA-FAULT line in fh1_trace.log.
#   E. parity: the host address on an ARENA-FAULT line also appears in the same run's
#      eden_log.RUN.txt as an Unmapped access.  Two independent sinks naming the same
#      address is what makes the log trustworthy; a hit that Eden never logged would mean
#      the probe is catching a different fault.
#   F. no regression: three Pre-committed guest lines, none FAILED.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$gen  = Join-Path $Root '.local\pinyon-shift\.local\generated'
$obj  = Join-Path $gen 'obj-aarch64'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$prevHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$prevLen  = (Get-Item -LiteralPath $card).Length
$PROBE_NRO = 163926072
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}
$wait = { for ($i=1; $i -le 40; $i++) { $null = & docker info 2>&1; if ($LASTEXITCODE -eq 0) { return $true }; Start-Sleep -Seconds 15 }; return $false }

Write-Output ("########## 0. pre-state: card NRO {0:N0} B ##########" -f $prevLen)
if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
Write-Output '########## 1. rebuild all recomp TUs (mandatory: drops the retracted PCH window) ##########'
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh 2>&1 |
    Select-Object -Last 6 | ForEach-Object { $_.ToString() }
$blog = Join-Path $gen 'build-all-aarch64.log'
$pch  = Join-Path $gen 'default\pinyon_shift_pch.h'
$verdict = ''
if (Test-Path -LiteralPath $blog) { $verdict = (Select-String -LiteralPath $blog -Pattern 'VERDICT:' -SimpleMatch | Select-Object -Last 1).Line }
$recomp = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force)
$stale  = @($recomp | Where-Object { $_.LastWriteTime -le (Get-Item -LiteralPath $pch).LastWriteTime })
$errBad = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.err' -Force |
            Where-Object { $_.Length -gt 0 -and @(Select-String -LiteralPath $_.FullName -Pattern 'error:' -SimpleMatch).Count -gt 0 })
Write-Output ("  verdict='{0}'  objects {1}  stale {2}  err-with-error {3}" -f $verdict, $recomp.Count, $stale.Count, $errBad.Count)
Note ($verdict -match 'VERDICT: PASS') "criterion A1: recomp build reports PASS"
Note ($stale.Count -eq 0) "criterion A2: zero stale recomp objects"
Note ($errBad.Count -eq 0) "criterion A3: zero .err containing error:"
if ($fails.Count -gt 0) { Write-Output 'STOP: recomp rebuild did not verify; not linking'; exit 3 }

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
Write-Output ("  was {0:N0} B with FH1_ARENA in it; {1}" -f $PROBE_NRO,
  $(if ($builtLen -lt $PROBE_NRO - 20000000) { "dropped by $([int]($PROBE_NRO-$builtLen)) B -- the probe is out" } else { "NOT much smaller -- the probe may still be in" }))
Note ($builtLen -lt ($PROBE_NRO - 20000000)) "criterion B: NRO back near the pre-probe size (got $('{0:N0}' -f $builtLen))"
Note ($builtHash -ne $prevHash) "criterion B2: NRO differs from the one on the card"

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
Note ($cardHash -eq $builtHash) "criterion C: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output ''
Write-Output '########## 4. run 100 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 100 -Tag 'gate' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'gate-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 5. the answer ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }

$edenAddrs = @{}
foreach ($l in $el2) {
  if ($l -match 'Unmapped (?:Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $a = $Matches[1].ToUpper()
    if ($edenAddrs.ContainsKey($a)) { $edenAddrs[$a]++ } else { $edenAddrs[$a] = 1 }
  }
}
Write-Output ("  Eden unmapped distinct addresses: {0}  (total lines {1})" -f $edenAddrs.Count, $el2.Count)

$af = @($tl | Select-String -Pattern 'ARENA-FAULT' -SimpleMatch)
$af | Select-Object -First 14 | ForEach-Object { "      $($_.Line.Trim())" }
Note ($af.Count -ge 1) "criterion D: at least one ARENA-FAULT line (got $($af.Count))"

$probeAddrs = @($af | ForEach-Object { if ($_.Line -match 'host=([0-9A-Fa-f]{16})') { $Matches[1].ToUpper() } } | Select-Object -Unique)
$overlap = @($probeAddrs | Where-Object { $edenAddrs.ContainsKey($_) })
Write-Output ("  probe addrs : {0}" -f (($probeAddrs | Select-Object -First 6) -join ', '))
Write-Output ("  overlap with Eden's unmapped set: {0} of {1}" -f $overlap.Count, $probeAddrs.Count)
Note ($overlap.Count -ge 1) "criterion E: probe and emulator name the same address"

$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
$pc | ForEach-Object { "      $($_.Line.Trim())" }
Note (@($pc | Where-Object { $_.Line -notmatch 'FAILED' }).Count -ge 3) "criterion F: all three pre-commit lines present and not FAILED"

Write-Output ''
if ($af.Count -ge 1) {
  Write-Output '  VERDICT: the gate fix made the fault callback reachable.  The lines above name'
  Write-Output '           the guest code at the fault.  Resolve lr/disp with:'
  Write-Output '             python eden-test\_scratch\name-guest-addr.py <lr> <disp> ...'
} else {
  Write-Output '  VERDICT: still 0.  The gate fix alone did not make it reachable, so something'
  Write-Output '           upstream (Eden'"'"'s own fault handling) is short-circuiting before'
  Write-Output '           arch::ExceptionHandler.  Do not read this as "no faults happened": compare'
  Write-Output '           the Eden unmapped count above first.'
}
Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'GATE ROUND COMPLETE' } else { Write-Output "$($fails.Count) criterion failures (see above)" }
