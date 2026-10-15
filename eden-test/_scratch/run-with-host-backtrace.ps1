# Name the code that performs the +4 walk, using Eden's own host backtrace.
#
# WHY THIS, AND WHY IT WORKS WITHOUT A REBUILD
# The decisive missing measurement is "which code touches guest 0x30024000 on the
# way up". Two in-tree instruments cannot answer it:
#   * fh1_pc_sample records guest function ENTRY, and the walker loops internally
#     (61,443 iterations against only 837 total entries in a whole run), so it is
#     sampled at most once;
#   * dump_thread_states only prints threads that look stuck, and the walker is
#     running, not stuck.
# Adding an instrument would need an NRO rebuild, which is currently blocked.
#
# Eden already has the capability: cpuopt_ignore_memory_aborts=false makes the
# emulator emit a HOST backtrace for every access to an unbacked guest page.
# run-eden-nro.ps1 exposes it as -IgnoreMemoryAborts and defaults it to 'true'.
# This is a runtime config switch, so no rebuild is involved.
#
# THE RISK, AND THE MITIGATION
# A backtrace per fault at ~400 faults/s would be gigabytes. Mitigations:
#   * a short timeout -- the walk starts at t=31.3 s, so 45 s is enough to catch it;
#   * the log filter is narrowed to Error so only the fault lines and their
#     backtraces are written;
#   * the run is aborted the moment the log passes a hard size cap.
# If the log explodes, that is itself the answer: it means Eden cannot keep up
# with a trapped access, which is the performance half of the root cause.
$ErrorActionPreference = 'Continue'

$Root    = 'E:\AI\FH1_SWITCH'
$Eden    = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo'
$SdmcF   = Join-Path $Eden 'user\sdmc\switch\fh1'
$Target  = Join-Path $SdmcF 'fh1-switch.nro'
$Log     = Join-Path $Eden 'user\log\eden_log.txt'
$Conf    = Join-Path $Eden 'user\config\sdl2-config.ini'
$CapMB   = 400

# The deployed NRO must be the instrumented one, or there is nothing to compare.
if (-not (Test-Path -LiteralPath $Target)) { Write-Output "FAIL: no NRO at $Target"; exit 2 }
$sz = (Get-Item -LiteralPath $Target).Length
$hasCensus = @(Select-String -LiteralPath $Target -Pattern 'PC-SAMPLE entries=' -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue).Count
Write-Output ("  NRO {0} MB, census markers: {1}" -f [math]::Round($sz/1MB,2), $hasCensus)
if ($hasCensus -eq 0) { Write-Output 'FAIL: deployed NRO is not the instrumented build'; exit 3 }

# Eden rewrites the ini on exit, so the flag is set here every time rather than by hand.
Write-Output ''
Write-Output '=== set cpuopt_ignore_memory_aborts=false and narrow log_filter ==='
$text = [System.IO.File]::ReadAllText($Conf)
$text = [regex]::Replace($text, 'cpuopt_ignore_memory_aborts=(true|false)', 'cpuopt_ignore_memory_aborts=false')
$text = [regex]::Replace($text, 'log_filter=(?:"[^"]*"|[^\r\n]*)', 'log_filter="HW.Memory:Error"')
[System.IO.File]::WriteAllText($Conf, $text)
foreach ($probe in @('cpuopt_ignore_memory_aborts=false','log_filter="HW.Memory:Error"')) {
    $ok = ([System.IO.File]::ReadAllText($Conf) -match [regex]::Escape($probe))
    Write-Output ("  {0,-42} {1}" -f $probe, $(if($ok){'set'}else{'FAILED TO SET'}))
}

# Run eden-cli directly: run-eden-nro.ps1 re-applies the default IgnoreMemoryAborts=true.
$Out = Join-Path $Root 'eden-test\runs'
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dir = Join-Path $Out "walkbt-$stamp"
New-Item -ItemType Directory -Force -Path $dir | Out-Null
"rotated at $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')" | Set-Content -LiteralPath (Join-Path $dir 'ROTATION-OK.txt')

Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue | ForEach-Object {
    Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 500
if (Test-Path -LiteralPath $Log) { Remove-Item -LiteralPath $Log -Force -ErrorAction SilentlyContinue }

Write-Output ''
Write-Output '=== launch, watch the log size, abort at the cap ==='
$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $env:ComSpec
$psi.Arguments = '/c ""' + (Join-Path $Eden 'eden-cli.exe') + '" "' + $Target + '" 1>"' + (Join-Path $dir 'stdout.txt') + '" 2>"' + (Join-Path $dir 'stderr.txt') + '""'
$psi.WorkingDirectory = $Eden
$psi.UseShellExecute = $false
$proc = [System.Diagnostics.Process]::Start($psi)
Write-Output ("  pid {0}, watching up to {1} MB" -f $proc.Id, $CapMB)

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$aborted = $false
while ($sw.Elapsed.TotalSeconds -lt 60) {
    Start-Sleep -Seconds 3
    $cur = 0
    if (Test-Path -LiteralPath $Log) { $cur = (Get-Item -LiteralPath $Log).Length }
    Write-Output ("  t={0,4:N0}s  log={1,8:N1} MB" -f $sw.Elapsed.TotalSeconds, ($cur/1MB))
    if ($cur -gt $CapMB*1MB) { $aborted = $true; break }
    if ($proc.HasExited) { Write-Output '  emulator exited'; break }
}

Write-Output ''
Write-Output '=== stop the emulator ==='
try { & taskkill /PID $proc.Id /T /F 2>&1 | Out-Null } catch {}
try { $proc.Kill() } catch {}
Start-Sleep -Milliseconds 800
Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue | ForEach-Object {
    Write-Output ("  killing leftover {0} {1}" -f $_.ProcessName,$_.Id); Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }

if (-not (Test-Path -LiteralPath $Log)) { Write-Output 'FAIL: no eden_log.txt was written'; exit 4 }
$final = (Get-Item -LiteralPath $Log).Length
Write-Output ("  eden_log.txt = {0:N1} MB   aborted_on_cap={1}" -f ($final/1MB), $aborted)
Copy-Item -LiteralPath $Log -Destination (Join-Path $dir 'eden_log.BT.txt') -Force
Write-Output "  archived -> $dir"

Write-Output ''
Write-Output '=== does it contain backtraces? (first one, if any) ==='
$lines = [System.IO.File]::ReadAllLines($Log)
Write-Output ("  total lines: {0}" -f $lines.Count)
$first = @($lines | Select-String -Pattern 'Unmapped Read32 @ 0x0000000130024' -SimpleMatch | Select-Object -First 1)
if ($first.Count -eq 0) {
    Write-Output '  (walk not reached within the window; try a longer timeout)'
} else {
    $n = $first[0].LineNumber
    Write-Output ("  first hit at line {0}; showing 40 lines after it" -f $n)
    $lines[($n-1)..([Math]::Min($lines.Count-1,$n+38))] | ForEach-Object { Write-Output "   $_" }
}
