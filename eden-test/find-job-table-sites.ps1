# Find every site that materialises a guest address in the job-descriptor table
# based at 0x83310000, and name the function each one lives in.
#
# The stuck object is 0x833165A0 (offset 0x65A0 from the base). Something has to
# write that table before sub_82A746F8 waits on it, so the writers are the
# interesting half. This walks BACKWARDS from each hit to the enclosing
# DEFINE_REX_FUNC rather than trusting a fixed context window, because the
# gap between a function header and the line that matters is unbounded.
param(
  [int[]]$Offsets = @(26000, 26016, 25984, 26032, 26036),
  [string]$Dir = 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default'
)

$ErrorActionPreference = 'Stop'

foreach ($off in $Offsets) {
  $pat = "addi r\d+,r\d+,$off\b"
  $hits = Get-ChildItem -LiteralPath $Dir -Filter '*.cpp' |
          Select-String -Pattern $pat -AllMatches
  Write-Output ("=" * 70)
  Write-Output ("offset {0} (0x{0:X}) -> guest 0x{1:X} : {2} site(s)" -f `
                $off, (0x83310000 + $off), $hits.Count)
  Write-Output ("=" * 70)

  foreach ($h in $hits) {
    $lines = [System.IO.File]::ReadAllLines($h.Path)
    $i = $h.LineNumber - 1
    # walk back to the enclosing function header
    $fn = '<unknown>'
    for ($j = $i; $j -ge 0; $j--) {
      if ($lines[$j] -match 'DEFINE_REX_FUNC\((\w+)\)') { $fn = $Matches[1]; break }
    }
    Write-Output ("  {0}:{1}  in {2}" -f (Split-Path -Leaf $h.Path), $h.LineNumber, $fn)
    # show the lis that establishes the base, i.e. a few lines above
    $start = [Math]::Max(0, $i - 12)
    for ($k = $start; $k -le $i; $k++) {
      if ($lines[$k] -match 'lis r\d+,-31951\b') {
        Write-Output ("      base set at line {0}: {1}" -f ($k + 1), $lines[$k].Trim())
        break
      }
    }
  }
  Write-Output ""
}
