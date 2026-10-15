# Extract the GUEST-UNMAPPED probe lines and resolve `lr` to a guest function name.
#
# The probe (added to rexglue/src/system/xmemory.cpp, inside the existing
# FH1_SETUP_MARKS guard, so the probe-free build is unchanged) prints one line per
# unmapped guest access:
#   GUEST-UNMAPPED R guest=130024000 host=... lr=82CBB560 disp=... r30=... r31=...
#
# PPCContext has no `pc` field; `lr` is the equivalent because the recompiler's
# DEFINE_REX_FUNC forwarder tail-calls the body, so lr holds the guest return
# address. The address->name mapping is built from the dispatch tables the codegen
# emits into each pinyon_shift_recomp.*.cpp (`case 0xADDR: goto loc_ADDR;` plus the
# enclosing DEFINE_REX_FUNC), which is the same mapping fh1's resolve-fn.py uses.
$ErrorActionPreference = 'Continue'

$Root  = 'E:\AI\FH1_SWITCH'
$Gen   = Join-Path $Root '.local\pinyon-shift\.local\generated\default'
$lines = $null

# --- locate the newest run with a trace log containing the probe -------------
$run = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Force |
         Where-Object { $_.Name -like 'reimpl2-*' } | Sort-Object LastWriteTime -Descending)[0]
if (-not $run) { Write-Output 'no reimpl2 run dir'; exit 1 }
$tf = Join-Path $run.FullName 'fh1_trace.log'
if (-not (Test-Path -LiteralPath $tf)) { Write-Output "no trace log in $($run.FullName)"; exit 1 }
Write-Output "=== $($run.FullName) ==="
$lines = [System.IO.File]::ReadAllLines($tf)
Write-Output ("  trace lines: {0}" -f $lines.Count)

$g = @($lines | Where-Object { $_ -like '*GUEST-UNMAPPED*' })
Write-Output ("  GUEST-UNMAPPED lines: {0}" -f $g.Count)
if ($g.Count -eq 0) {
    Write-Output '  probe produced nothing. Either the flag did not reach xmemory.cpp,'
    Write-Output '  or the sweep had not started inside this 120 s window.'
    Write-Output '  first 3 lines of trace:'
    $lines[0..([Math]::Min(2,$lines.Count-1))] | ForEach-Object { Write-Output "    $_" }
    exit 2
}
Write-Output ''
Write-Output '  --- first 3 probe lines ---'
$g[0..2] | ForEach-Object { Write-Output "    $_" }

# --- histogram by lr --------------------------------------------------------
Write-Output ''
Write-Output '=== lr histogram (top 15) ==='
$lrCount = @{}
foreach ($x in $g) {
    if ($x -match 'lr=([0-9A-Fa-f]{8})') {
        $k = $Matches[1].ToUpper()
        if (-not $lrCount.ContainsKey($k)) { $lrCount[$k] = 0 }
        $lrCount[$k]++
    }
}
$lrCount.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 15 |
    ForEach-Object { Write-Output ("  {0,7}  lr=0x{1}" -f $_.Value, $_.Key) }

# --- build address -> function name from the codegen dispatch tables --------
Write-Output ''
Write-Output '=== building address -> DEFINE_REX_FUNC name from the generated TUs ==='
$files = @(Get-ChildItem -LiteralPath $Gen -Filter 'pinyon_shift_recomp.*.cpp' -Force | Select-Object -ExpandProperty FullName)
Write-Output ("  TUs: {0}" -f $files.Count)
$map = @{}
foreach ($f in $files) {
    $cur = $null
    foreach ($ln in [System.IO.File]::ReadLines($f)) {
        if ($ln -match 'DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)') { $cur = $Matches[1]; continue }
        if ($ln -match 'case (0x[0-9A-Fa-f]{8}): goto loc_') {
            if ($cur) { $map[$Matches[1].ToUpper()] = $cur }
        }
    }
}
Write-Output ("  address->name entries: {0}" -f $map.Count)

# --- resolve ----------------------------------------------------------------
Write-Output ''
Write-Output '=== resolved ==='
$lrCount.GetEnumerator() | Sort-Object Value -Descending | Select-Object -First 15 | ForEach-Object {
    $addr = '0x' + $_.Key
    $name = if ($map.ContainsKey($addr)) { $map[$addr] } else { '(no exact case; nearest below)' }
    Write-Output ("  {0,7}  {1}  ->  {2}" -f $_.Value, $addr, $name)
}
