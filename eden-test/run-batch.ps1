# N sequential runs of the same NRO, then the fnw57 verdict for each.
#
# WHY SEQUENTIAL AND WHY N>1: runs share one SD-card directory
# (eden-test/user/sdmc), so two emulators at once would interleave their logs and
# every counter would be garbage. And fnw55 vs fnw56 -- identical code, identical
# ~44 s lifetime -- produced fn_watch_total 671,586 vs 467, so a single run cannot
# support any verdict. The four-way discriminator is read per run and printed as a
# distribution; MISSING is reported as MISSING, never as 0.
param(
  [int]$Count = 3,
  [int]$TimeoutSec = 90,
  [string]$TagPrefix = 'fnw57',
  [string]$Nro = 'E:\AI\FH1_SWITCH\out\fh1-trace\fh1-switch.nro'
)
$ErrorActionPreference = 'Stop'
$runner = 'E:/AI/FH1_SWITCH/eden-test/run-eden-nro.ps1'

if (-not (Test-Path -LiteralPath $Nro)) { Write-Output "FAIL: no NRO at $Nro"; exit 2 }

$tags = @()
for ($i = 1; $i -le $Count; $i++) {
  $tag = '{0}-{1:d2}' -f $TagPrefix, $i
  Write-Output "=== run $i/$Count  tag=$tag ==="
  & powershell -ExecutionPolicy Bypass -File $runner -Nro $Nro -TimeoutSec $TimeoutSec -Tag $tag |
      Select-String -Pattern '^tag', '^dir', '^sizeMB', '^exit'
  # the runner echoes "tag : fnw57-01-<stamp>"; recover the exact directory name
  $d = Get-ChildItem -LiteralPath 'E:/AI/FH1_SWITCH/eden-test/runs' -Directory |
       Where-Object { $_.Name -like "$tag-*" } |
       Sort-Object LastWriteTime -Descending | Select-Object -First 1
  if ($d) { $tags += $d.Name } else { Write-Output "  *** no run directory for $tag" }
}

Write-Output ""
Write-Output "############ VERDICTS ############"
if ($tags.Count -eq 0) { Write-Output "no runs to read"; exit 1 }
& python 'E:/AI/FH1_SWITCH/eden-test/_scratch/fnw57-read.py' @tags
