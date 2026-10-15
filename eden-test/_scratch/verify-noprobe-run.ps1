# THE control run.  All probes off, everything else identical.
#
# WHAT IS BEING DECIDED.  Eden logged ~380 unmapped guest accesses per second for ~95 s
# AFTER the guest stopped taking function entries (PC-sample delta +0 for 67 heartbeats)
# and after every __imp__ counter had frozen.  Neither the guest nor an import shim can be
# the source of something that keeps happening when both are provably idle.  The only
# thing still running is the 1 Hz host heartbeat, and the probe family it calls reads
# guest structures that the guest never initialises.  If those probes are the storm,
# then the eight runs' unmapped histograms are largely self-inflicted and every
# conclusion drawn from them has to be re-read.
#
# The build: out/fh1-noprobe/fh1-switch.nro, 98,275,384 B (the instrumented one is
# 127,922,232 B).  Probe strings verified absent, 'Pre-committed guest' verified present,
# kHostTable / rex_gpu_create / dk:: verified present.  Only the flags differ.
#
# THE COMPARISON IS ONE NUMBER: unmapped accesses over the run.
#   near zero  -> the storm was the probes.  Re-read everything built on the histograms.
#   unchanged  -> the storm is real and its source is still unaccounted for.
#
# The instrumented build is NOT destroyed: it stays at out/fh1-trace/, and the deploy
# below backs the card copy up with a .keep-<stamp> suffix before overwriting.
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-noprobe'
$card = Join-Path $sdmc 'fh1-switch.nro'
$built = Join-Path $out 'fh1-switch.nro'
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}

Write-Output '########## 0. the instrumented run, as the baseline to beat ##########'
$baseDir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'oor-*' -Force |
             Sort-Object LastWriteTime -Descending)[0]
if (-not $baseDir) { Write-Output 'STOP: no instrumented baseline run'; exit 1 }
$be = Join-Path $baseDir.FullName 'eden_log.RUN.txt'
$baseUnmapped = @(Select-String -LiteralPath $be -Pattern 'Unmapped (Read|Write)\d+ @ 0x' -ErrorAction SilentlyContinue).Count
$baseBytes = (Get-Item -LiteralPath $be).Length
Write-Output ("  baseline: {0}" -f $baseDir.Name)
Write-Output ("    unmapped accesses : {0:N0}" -f $baseUnmapped)
Write-Output ("    eden log size     : {0:N0} B" -f $baseBytes)

Write-Output ''
Write-Output '########## 1. deploy the probe-free NRO ##########'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO'; exit 4 }
$builtLen = (Get-Item -LiteralPath $built).Length
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
Write-Output ("  built {0:N0} B  {1}" -f $builtLen, $builtHash.Substring(0,16))
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
Copy-Item -LiteralPath $card -Destination "$card.keep-instrumented-$stamp" -Force
foreach ($f in 'ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (Test-Path -LiteralPath $s) { Copy-Item -LiteralPath $s -Destination (Join-Path $sdmc $f) -Force }
}
Copy-Item -LiteralPath $built -Destination $card -Force
$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Note ($cardHash -eq $builtHash) "card hash == built hash (the instrumented NRO is kept as .keep-instrumented-$stamp)"

Write-Output ''
Write-Output '########## 2. run 100 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 100 -Tag 'noprobe' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'noprobe-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 3. THE ANSWER ##########'
$el = Join-Path $dir.FullName 'eden_log.RUN.txt'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$el2 = if (Test-Path -LiteralPath $el) { [System.IO.File]::ReadAllLines($el) } else { @() }
$newUnmapped = @($el2 | Where-Object { $_ -match 'Unmapped (Read|Write)\d+ @ 0x' }).Count
$newBytes = if (Test-Path -LiteralPath $el) { (Get-Item -LiteralPath $el).Length } else { 0 }
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
Write-Output ("  unmapped accesses : {0:N0}   (baseline {1:N0})" -f $newUnmapped, $baseUnmapped)
Write-Output ("  eden log size     : {0:N0} B  (baseline {1:N0} B)" -f $newBytes, $baseBytes)
$ratio = if ($baseUnmapped -gt 0) { $newUnmapped / [double]$baseUnmapped } else { -1 }
Write-Output ("  ratio             : {0:P1}" -f $ratio)
Write-Output ''
Write-Output '  pages:'
$pages = @{}
foreach ($l in $el2) {
  if ($l -match 'Unmapped (Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
    $a = [convert]::ToUInt64($Matches[2], 16)
    $pg = '{0:X8}' -f ($a -band 0xFFFFF000)
    if ($pages.ContainsKey($pg)) { $pages[$pg]++ } else { $pages[$pg] = 1 }
  }
}
if ($pages.Count -eq 0) { Write-Output '    (none)' }
$pages.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 8 |
  ForEach-Object { Write-Output ("    0x{0}  {1:N0}" -f $_.Key, $_.Value) }

Write-Output ''
Write-Output '  --- sanity: this build must still boot ---'
$marks = @($tl | Select-String -Pattern 'MARK ' -SimpleMatch)
Write-Output ("    startup marks: {0}" -f $marks.Count)
$marks | ForEach-Object { "      $($_.Line.Trim())" }
$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
$pc | ForEach-Object { "      $($_.Line.Trim())" }
Note ($marks.Count -ge 14) "all 14 startup marks present"
Note (@($marks | Where-Object { $_.Line -match 'GUEST MAIN THREAD LAUNCHED' }).Count -ge 1) "guest main thread launched"
Note (@($pc | Where-Object { $_.Line -notmatch 'FAILED' }).Count -ge 3) "three pre-commit lines, none FAILED"
Write-Output ''
Write-Output '  NOTE: the probe-free build has no census, no PC ring and no critsec log by'
Write-Output '  construction, so "did the guest stop" is NOT observable here.  This run answers'
Write-Output '  exactly one question -- the storm -- and deliberately nothing else.'

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'CONTROL RUN COMPLETE' } else { Write-Output "$($fails.Count) FAILED:"; $fails | ForEach-Object { "  - $_" } }
