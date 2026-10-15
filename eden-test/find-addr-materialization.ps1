# Find where a guest function address is materialised as a constant, so
# function-pointer dispatch targets can be traced back to their holders.
#
# PPC builds a 32-bit constant in two steps, so the address never appears whole:
#     lis rX,<hi>        ; signed 16-bit
#     addi/ori rY,rX,<lo>
# Searching for the address as one number finds nothing, which is why a whole
# subsystem's call graph can look empty. This scans for the hi-half and then
# checks whether the matching lo-half follows within a short window.
param(
  [Parameter(Mandatory = $true)][uint32]$Addr,
  [int]$Window = 10,
  [string]$Dir = 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default'
)

$ErrorActionPreference = 'Stop'

$hi = [int](($Addr -shr 16) -band 0xFFFF)
$lo = [int]($Addr -band 0xFFFF)
# Do the sign extension by hand: [int16] throws on values above 32767 in
# PowerShell 5.1, and hi is above that for almost every real guest address.
$hiSigned = if ($hi -ge 0x8000) { $hi - 0x10000 } else { $hi }

Write-Output ("target 0x{0:X8}  ->  lis {1}   lo {2} (0x{2:X4})" -f $Addr, $hiSigned, $lo)
Write-Output ""

$hits = Get-ChildItem -LiteralPath $Dir -Filter '*.cpp' |
        Select-String -Pattern "lis r\d+,$hiSigned\b" -AllMatches
Write-Output ("{0} site(s) set the high half; checking the next {1} lines for lo={2}" -f `
              $hits.Count, $Window, $lo)
Write-Output ""

$found = 0
foreach ($h in $hits) {
  $lines = [System.IO.File]::ReadAllLines($h.Path)
  $i = $h.LineNumber - 1
  $end = [Math]::Min($lines.Length - 1, $i + $Window)
  for ($k = $i; $k -le $end; $k++) {
    if ($lines[$k] -match "(addi|ori) r\d+,r\d+,$lo\b") {
      $found++
      $fn = '<unknown>'
      for ($j = $i; $j -ge 0; $j--) {
        if ($lines[$j] -match 'DEFINE_REX_FUNC\((\w+)\)') { $fn = $Matches[1]; break }
      }
      Write-Output ("  0x{0:X8} referenced in {1} (line {2}) inside {3}" -f `
                    $Addr, (Split-Path -Leaf $h.Path), ($k + 1), $fn)
      $lo2 = [Math]::Max(0, $i - 1); $hi2 = [Math]::Min($lines.Length - 1, $i + 3)
      for ($m = $lo2; $m -le $hi2; $m++) {
        Write-Output ("      {0,6}: {1}" -f ($m + 1), $lines[$m].Trim())
      }
      break
    }
  }
}

Write-Output ""
Write-Output ("total: {0} construction site(s)" -f $found)
