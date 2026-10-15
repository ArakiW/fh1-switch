# Decisive A/B: does the ORIGINAL 2026-10-04 17:05 NRO still boot on this machine?
#
# Why this is the right experiment
# -------------------------------
# The reimplemented NRO dies at
#     xmemory.cpp:164  "Unable to reserve the 4gb guest address space."
# which is CreateFileMappingHandle(file_name_, 0x120000000 + granularity, ...) failing
# -- a 4.5 GB PAGEFILE-BACKED section. Whether the host can create it is a property of
# the machine's pagefile, not of anything the title passes in: neither RuntimeConfig
# nor PPCImageInfo carries a single memory-layout field (both were read).
#
# The 2026-09-30 NRO is the control. Same machine, same 220 stale sdk-obj, same 235
# guest objects, same SD card payload -- only the entry TU differs. So:
#   original ALSO fails now  -> the pagefile/host cannot back 4.5 GB. Environmental.
#   original still boots      -> the difference is in the reimplemented main().
# I must not guess which; this run decides it.
$ErrorActionPreference = 'Continue'

$Root  = 'E:\AI\FH1_SWITCH'
$SdmcF = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$orig  = Join-Path $SdmcF 'fh1-switch.nro.instrumented-20261004-202305'
$repl  = Join-Path $SdmcF 'fh1-switch.nro'

Write-Output '=== pagefile / commit charge: the thing CreateFileMapping actually needs ==='
Get-CimInstance Win32_PageFileUsage -ErrorAction SilentlyContinue |
    Select-Object Name,@{n='AllocMB';e={$_.AllocatedBaseSize}},@{n='CurrentMB';e={$_.CurrentUsage}},@{n='PeakMB';e={$_.PeakUsage}} |
    Format-Table -AutoSize | Out-String -Width 160
Get-CimInstance Win32_OperatingSystem -ErrorAction SilentlyContinue |
    Select-Object @{n='TotalVisibleGB';e={[math]::Round($_.TotalVisibleMemorySize/1MB,1)}},
                   @{n='FreePhysicalGB';e={[math]::Round($_.FreePhysicalMemory/1MB,1)}},
                   @{n='FreeVirtualGB';e={[math]::Round($_.FreeVirtualMemory/1MB,1)}},
                   @{n='TotalVirtualGB';e={[math]::Round($_.TotalVirtualMemorySize/1MB,1)}} |
    Format-Table -AutoSize | Out-String -Width 160
foreach ($d in 'C:','D:','E:') {
    try { $di=[System.IO.DriveInfo]::new($d); Write-Output ("  {0} free {1:N1} GB" -f $d,($di.AvailableFreeSpace/1GB)) } catch {}
}

if (-not (Test-Path -LiteralPath $orig)) { Write-Output "FAIL: no control NRO at $orig"; exit 2 }
Write-Output ''
Write-Output ("=== control NRO: {0:N0} B ===" -f (Get-Item -LiteralPath $orig).Length)

Write-Output ''
Write-Output '=== deploy the ORIGINAL and run 90 s ==='
Copy-Item -LiteralPath $orig -Destination $repl -Force
Write-Output ("  deployed {0:N0} B (reimplementation set aside)" -f (Get-Item -LiteralPath $repl).Length)

& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $repl -TimeoutSec 90 -Tag 'ctrl-orig' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :|sizeMB  :' | ForEach-Object { $_.Line }

$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Force |
         Where-Object { $_.Name -like 'ctrl-orig-*' } | Sort-Object LastWriteTime -Descending)[0]
if ($dir) {
    Write-Output ''
    Write-Output '=== did the ORIGINAL get past Runtime::Setup? ==='
    $t = Join-Path $dir.FullName 'fh1_trace.log'
    if (Test-Path -LiteralPath $t) {
        $tl = [System.IO.File]::ReadAllLines($t)
        Write-Output "  trace lines: $($tl.Count)"
        foreach ($m in @('entering rex::Runtime::Setup','Setup ->','Setup returned','Unable to reserve','LaunchModule','GUEST MAIN THREAD','Guest memory arena mapped')) {
            $n = @($tl | Select-String -Pattern $m -SimpleMatch).Count
            Write-Output ("    {0,-34} {1}" -f $m, $n)
        }
        Write-Output '  --- last 8 trace lines ---'
        $tl[([Math]::Max(0,$tl.Count-8))..($tl.Count-1)] | ForEach-Object { Write-Output "    $_" }
    }
    $e = Join-Path $dir.FullName 'eden_log.RUN.txt'
    if (Test-Path -LiteralPath $e) {
        $el = [System.IO.File]::ReadAllLines($e)
        $un = @($el | Where-Object { $_ -like '*Unmapped*' })
        Write-Output ("  eden_log lines: {0}  Unmapped: {1}" -f $el.Count, $un.Count)
    }
    Write-Output "  run dir: $($dir.FullName)"
}
