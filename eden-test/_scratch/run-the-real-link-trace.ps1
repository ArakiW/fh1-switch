# Run the REAL build script: ladder/link-trace.sh
#
# Why this replaces everything I hand-rolled earlier tonight
# -------------------------------------------------------
# `projects/nro-slimming/scripts/proj_link_extdata.sh` is NOT the active build path.
# `generated/ladder/link-trace.sh` is:
#   L37   OUT=/work/out/fh1-trace                  <- the directory the 2026-10-04
#                                                       17:05 instrumented NRO is in
#   L129  -DFH1_SETUP_MARKS
#   L237  -DFH1_HOSTPTR_SCAN=1 -DFH1_HANDLE_CENSUS=1 -DFH1_WAITER_SEARCH=1
#         -DFH1_GUEST_GAP=1 -DFH1_CALL_CENSUS=1    <- the census flags I had to add
#                                                       by hand, and got wrong
#   L261  compiles fh1_switch_main_extdata.cpp      <- the file I reimplemented
#   L272-330 compiles all five probe TUs
#   L413  links libdeko3d_backend.a                 <- the real deko3d backend, whose
#                                                       absence made rex_gpu_create
#                                                       return null in my build
#   header: ten SDK TUs are recompiled from source and substituted for the stale
#           prebuilt sdk-obj, explicitly because system_xthread.o in the prebuilt set
#           requests a 3 GiB stack at 1 GiB alignment that cannot fit the 240 MiB
#           v40000000 heap.
#
# So the staleness I diagnosed tonight is already known and already worked around.
# My hand-rolled stages were wrong twice over: wrong script, and I had to add the
# flags, the probe TUs and the deko3d archive by hand.
$ErrorActionPreference = 'Continue'

$Root = 'E:\AI\FH1_SWITCH'
$out  = Join-Path $Root 'out\fh1-trace'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'

Write-Output '=== back up the working 2026-10-04 17:05 NRO before link-trace.sh overwrites it ==='
if (Test-Path -LiteralPath $out) {
    $bak = Join-Path $Root ("out\fh1-trace.control-" + $stamp)
    New-Item -ItemType Directory -Force -Path $bak | Out-Null
    foreach ($n in 'fh1-switch.nro','fh1-switch.elf','ppc_func_mappings.bin') {
        $p = Join-Path $out $n
        if (Test-Path -LiteralPath $p) {
            Copy-Item -LiteralPath $p -Destination (Join-Path $bak $n) -Force
            Write-Output ("  kept {0,-26} {1,12:N0} B" -f $n,(Get-Item -LiteralPath $p).Length)
        }
    }
    Write-Output "  -> $bak"
}

for ($i = 1; $i -le 40; $i++) {
    $null = & docker info 2>&1
    if ($LASTEXITCODE -eq 0) { Write-Output "=== docker up on attempt $i ==="; break }
    if ($i % 4 -eq 0) { Write-Output "  docker: attempt $i/40 not ready" }
    Start-Sleep -Seconds 15
}
$null = & docker info 2>&1
if ($LASTEXITCODE -ne 0) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 | Write-Output
$rc = $LASTEXITCODE
Write-Output "=== link-trace.sh rc=$rc ==="

Write-Output ''
$nro = Join-Path $out 'fh1-switch.nro'
if (Test-Path -LiteralPath $nro) {
    $f = Get-Item -LiteralPath $nro
    Write-Output ("NRO: {0:N0} B  ({1})" -f $f.Length, $f.LastWriteTime)
    Write-Output 'instrument markers:'
    foreach ($m in @('PC-SAMPLE entries=','CALL-CENSUS all_indirect=','BOOTGATE table slots=','WALK calls=','THREADS (')) {
        $n = @(Select-String -LiteralPath $nro -Pattern $m -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue).Count
        Write-Output ("  {0,-26} {1}" -f $m, $(if ($n -gt 0) { 'present' } else { 'MISSING' }))
    }
} else { Write-Output 'no NRO produced' }
exit $rc
