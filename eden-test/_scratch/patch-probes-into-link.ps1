# Add the five project probe TUs to stage 1, and put their objects in the stage 2 link.
#
# Why: with the census flags on, main() references four probe entry points and the link
# failed with exactly 4 undefined references --
#   fh1_handle_census::tick, fh1_guest_gap::tick,
#   fh1_waiter_search_job_queue_tick, fh1_handle_table_dump
# They are defined in projects/nro-slimming/src/fh1_*.cpp, which the stock link script
# never compiles. That is the last reason the stock script cannot be the one that
# produced the 2026-10-04 17:05 NRO.
$ErrorActionPreference = 'Stop'
$enc = New-Object System.Text.UTF8Encoding($false)
$nl = [char]10

$s1p = 'E:\AI\FH1_SWITCH\eden-test\_scratch\link_stage1.sh'
$s2p = 'E:\AI\FH1_SWITCH\eden-test\_scratch\link_stage2.sh'

$block = @(
  '',
  'echo ""',
  'echo "=== project probe TUs ==="',
  '# ADDED 2026-10-05. With the census flags on, main references four probe entry points',
  '# and the link failed with exactly 4 undefined references. They are defined in',
  '# projects/nro-slimming/src/fh1_*.cpp, which the stock link script never compiles.',
  'PROBE_SRC=/work/projects/nro-slimming/src',
  'for p in fh1_handle_census fh1_guest_gap_probe fh1_waiter_search fh1_hostptr_scan fh1_deadlock_struct; do',
  '  if [ ! -f "$PROBE_SRC/$p.cpp" ]; then echo "  MISSING $p.cpp"; exit 1; fi',
  '  aarch64-none-elf-g++ -std=gnu++23 -O2 -w -fPIC $SLIM_FLAGS \',
  '    -c "$PROBE_SRC/$p.cpp" "${FLAGS[@]}" \',
  '    -o "$OUT/$p.o" 2>"$OUT/$p.err" || {',
  '      echo "  $p.cpp FAILED"; head -25 "$OUT/$p.err"; exit 1;',
  '    }',
  '  echo "  $p.o OK ($(stat -c%s "$OUT/$p.o") B)  err=$(wc -c < "$OUT/$p.err") B"',
  'done'
)

$lines = [System.IO.File]::ReadAllLines($s1p)
$out = New-Object System.Collections.ArrayList
foreach ($x in $lines) { [void]$out.Add($x) }
foreach ($x in $block) { [void]$out.Add($x) }
$text = ($out -join $nl) + $nl
[System.IO.File]::WriteAllText($s1p, $text, $enc)
Write-Output 'stage1: probe compile block appended'

$lines2 = [System.IO.File]::ReadAllLines($s2p)
$out2 = New-Object System.Collections.ArrayList
$hit = 0
$extra = '"$OUT/fh1_handle_census.o" "$OUT/fh1_guest_gap_probe.o" "$OUT/fh1_waiter_search.o" "$OUT/fh1_hostptr_scan.o" "$OUT/fh1_deadlock_struct.o" -Wl,--end-group'
foreach ($x in $lines2) {
  if ($x -match '"\$OUT/kHostTable\.o" "\$OUT/fh1_switch_main\.o" -Wl,--end-group') {
    [void]$out2.Add(($x -replace '-Wl,--end-group', $extra))
    $hit++
    continue
  }
  [void]$out2.Add($x)
}
if ($hit -ne 1) { Write-Output "FAIL: link anchor matched $hit times"; exit 1 }
$text2 = ($out2 -join $nl) + $nl
[System.IO.File]::WriteAllText($s2p, $text2, $enc)
Write-Output "stage2: link group extended (anchor matched $hit time)"

foreach ($p in @($s1p, $s2p)) {
  $b = [System.IO.File]::ReadAllBytes($p)
  $cr = 0
  foreach ($y in $b) { if ($y -eq 13) { $cr++ } }
  $a = [System.IO.File]::ReadAllLines($p)
  $refs = @($a | Select-String -Pattern 'fh1_handle_census.o' -SimpleMatch).Count
  Write-Output ("  {0,-20} lines={1,4} CR={2}  probe_obj_refs={3}" -f (Split-Path -Leaf $p), $a.Count, $cr, $refs)
}
