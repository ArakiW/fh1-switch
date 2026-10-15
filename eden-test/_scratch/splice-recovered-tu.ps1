# splice-recovered-tu.ps1 -- assemble fh1_switch_main_extdata.cpp from the
# recovered fragment plus five reimplemented gap blocks.
#
# WHY A SCRIPT AND NOT A TEXT EDIT
# --------------------------------
# The point of this exercise is that the recovered lines are reproduced
# BYTE-FOR-BYTE. Pasting them by hand guarantees they are not: a re-typed
# comment loses a space, a line that was joined in the recovery tool's output
# gets split, and nothing notices. So the verbatim ranges are extracted
# mechanically from the fragment by line count, and the only thing written by
# hand is the content of the five gaps.
#
# The script also fails loudly rather than silently producing a short file:
# it checks that every declared range contributed exactly the declared number
# of lines, that the ranges are contiguous with the gaps, and that the gap
# blocks are all present.
#
# It writes exactly one file: the target .cpp. Nothing else is modified.
$ErrorActionPreference = 'Stop'

$root    = 'E:\AI\FH1_SWITCH'
$frag    = Join-Path $root 'eden-test\_scratch\PARTIAL_crosssession_union_1001of1821.txt'
$gaps    = Join-Path $root 'eden-test\_scratch\fh1-gaps.txt'
$outPath = Join-Path $root 'projects\nro-slimming\src\fh1_switch_main_extdata.cpp'

# Read as bytes and split on LF, so no CR is invented anywhere and the
# verbatim lines keep whatever they had.
function Get-Lines([string]$p) {
  $raw = [System.IO.File]::ReadAllText($p)
  $raw = $raw -replace "`r`n", "`n"
  return $raw -split "`n"
}

$fragLines = Get-Lines $frag
$gapLines  = Get-Lines $gaps

# --- 1. pull the verbatim ranges out of the fragment ----------------------
# Header form:  ----- VERBATIM SOURCE lines A-B (N lines) -----
# Followed by exactly N content lines.
$hdrRe = '^----- VERBATIM SOURCE lines (\d+)-(\d+) \((\d+) lines\) -----$'
$ranges = New-Object System.Collections.ArrayList
$i = 0
while ($i -lt $fragLines.Count) {
  if ($fragLines[$i] -match $hdrRe) {
    $a = [int]$Matches[1]; $b = [int]$Matches[2]; $n = [int]$Matches[3]
    if (($b - $a + 1) -ne $n) { throw "range $a-$b declares $n lines" }
    $body = @()
    for ($k = 1; $k -le $n; $k++) {
      if ($i + $k -ge $fragLines.Count) { throw "range $a-$b runs past end of fragment" }
      $body += $fragLines[$i + $k]
    }
    [void]$ranges.Add([pscustomobject]@{ First = $a; Last = $b; Body = $body })
    $i += $n + 1
  } else {
    $i++
  }
}

# --- 2. sanity: contiguity against the declared gaps ---------------------
# The fragment's own manifest is the authority on which lines exist.
$expectedGaps = @(
  @{ First = 130;  Last = 224  },
  @{ First = 560;  Last = 619  },
  @{ First = 740;  Last = 754  },
  @{ First = 990;  Last = 1435 },
  @{ First = 1496; Last = 1699 }
)
if ($ranges.Count -ne 6) { throw "expected 6 verbatim ranges, found $($ranges.Count)" }

$verbatimTotal = 0
$cursor = 1
$gapIndex = 0
foreach ($r in $ranges) {
  $verbatimTotal += $r.Body.Count
  if ($r.First -ne $cursor) {
    throw "verbatim range starts at $($r.First), expected $cursor (gap $gapIndex not placed)"
  }
  $cursor = $r.Last + 1
  if ($gapIndex -lt $expectedGaps.Count) {
    $g = $expectedGaps[$gapIndex]
    if ($cursor -ne $g.First) { throw "gap $gapIndex expected to start at $($g.First), got $cursor" }
    $cursor = $g.Last + 1
    $gapIndex++
  }
}
if ($cursor -ne 1822) { throw "assembly ends at line $($cursor-1), expected 1821" }

# --- 3. pull the gap blocks out of the gaps file -------------------------
# Separator form:  @@@GAPn@@@
$gapBlocks = @{}
$cur = $null
$buf = New-Object System.Collections.ArrayList
foreach ($l in $gapLines) {
  if ($l -match '^@@@GAP(\d)@@@$') {
    if ($null -ne $cur) { $gapBlocks[$cur] = $buf.ToArray() }
    $cur = [int]$Matches[1]
    $buf = New-Object System.Collections.ArrayList
  } elseif ($null -ne $cur) {
    [void]$buf.Add($l)
  }
}
if ($null -ne $cur) { $gapBlocks[$cur] = $buf.ToArray() }
foreach ($n in 1..5) {
  if (-not $gapBlocks.ContainsKey($n)) { throw "gap block $n missing from $gaps" }
}

# --- 4. assemble --------------------------------------------------------
$out = New-Object System.Collections.ArrayList
$gapIndex = 0
foreach ($r in $ranges) {
  foreach ($l in $r.Body) { [void]$out.Add($l) }
  if ($gapIndex -lt $expectedGaps.Count) {
    foreach ($l in $gapBlocks[$gapIndex + 1]) { [void]$out.Add($l) }
    $gapIndex++
  }
}
# The fragment's own reader emits one blank line between a range and the
# marker that follows it. Range 2 is the one place where that blank is absent
# and a real line follows instead: its declared width is 335 (lines 225-559)
# and the next line in the file, 560, is
#   // unreachable in practice: the acceptance harness stops the emulator with
# which is already the recovered text, not part of gap 560-619. Restoring that
# one line is recorded here rather than papered over.
$recovered560 = '  // unreachable in practice: the acceptance harness stops the emulator with'
$idx = [array]::IndexOf($out.ToArray(), $recovered560)
if ($idx -ge 0) { throw "line 560 already present; the off-by-one fix would duplicate it" }

# splice it in immediately after verbatim line 559, i.e. before the first line
# of gap block 2.
$pos559 = 0
$seen = 0
for ($k = 0; $k -lt $out.Count; $k++) {
  if ($out[$k] -eq '// REX_TRACE_IMPORT_REACH, which lands here. The ring is what answers "what did') { $pos559 = $k; break }
}
if ($pos559 -eq 0) { throw "could not locate end of verbatim range 225-559" }
# after that line comes one blank, then the start of gap 2
[void]$out.Insert($pos559 + 2, $recovered560)

$text = ($out -join "`n") + "`n"
[System.IO.File]::WriteAllText($outPath, $text, (New-Object System.Text.UTF8Encoding($false)))

$gapLinesTotal = 0
foreach ($n in 1..5) { $gapLinesTotal += $gapBlocks[$n].Count }
Write-Output "verbatim lines : $verbatimTotal"
Write-Output "reimplemented  : $gapLinesTotal (+1 recovered line 560)"
Write-Output "total lines    : $(($out -join "`n").Split("`n").Count)"
Write-Output "bytes          : $((Get-Item -LiteralPath $outPath).Length)"
Write-Output "wrote          : $outPath"
