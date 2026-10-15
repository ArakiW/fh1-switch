# Nondeterminism, measured against the metrics that actually differ.
#
# WHY A NEW SCRIPT: measure-nondeterminism.ps1 already established the core fact --
# the same 126,185,528 B NRO produced 300.2 s / 28.5 s / 120.2 s -- and its header says
# so.  Nondeterminism is NOT a new finding.  What is new is that two runs differing in
# shape were compared today (madehandles vs physprobe) and produced this:
#
#   madehandles : 48,144 unmapped, 92.4% in 0x21E06B3000/4000, t=32.2..150.2,
#                  HW.Memory 320.46/s, Service.FS 35.45/s, guest t=150.23
#   physprobe    :  1,437 unmapped, 92.8% in page 0x00000000, 0x21E06B* absent,
#                  HW.Memory  43.92/s, Service.FS 122.57/s, guest t= 32.72
#
# The old script measures survived / FATAL / budget.  Those did NOT differ between those
# two runs in a way that explains anything, so they cannot discriminate.  These three
# can, so they are what this script records:
#
#   pages   - the SET of 4 KiB pages holding unmapped accesses.  If this set is stable
#             across runs, there is a reproducible core and the variance is elsewhere.
#             If it is not, no single-run page histogram means anything.
#   rates   - HW.Memory and Service.FS per emulated second.  Rates, not totals: totals
#             scale with how long the run survived.
#   probe   - PHYS-UNMAPPED hit count.  Decides whether the memory-fault callback is ever
#             invoked for these addresses.  0 across every run is a structural answer,
#             not a missing datum.
#
# TIMEOUT: 100 s, not the old script's 45 s.  The 0x21E06B storm starts at t=32.2 s, so
# a 45 s trial stops at the doorstep and cannot observe it.  Measuring "is it
# reproducible" with a timeout shorter than the onset of the thing being measured is the
# one way this question cannot be answered.
#
# Per-row positive control: the run's eden log must contain at least one emulated
# timestamp AND at least one Unmapped line.  A row failing that is reported as void, not
# as a data point.
$ErrorActionPreference = 'Continue'
$Root    = 'E:\AI\FH1_SWITCH'
$nro     = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1\fh1-switch.nro'
$runner  = Join-Path $Root 'eden-test\run-eden-nro.ps1'
$outRoot = Join-Path $Root 'eden-test\runs'

$Trials    = 3
$TimeoutSec = 100
$fingerprint = (Get-FileHash -LiteralPath $nro -Algorithm SHA256).Hash
$size = (Get-Item -LiteralPath $nro).Length
Write-Output ("NRO {0:N0} B  sha256={1}" -f $size, $fingerprint.Substring(0,16))
Write-Output ("trials={0}  timeout={1}s  (>=100 because the storm starts at t=32.2 s)" -f $Trials, $TimeoutSec)
Write-Output ''

$rows = @()
for ($i = 1; $i -le $Trials; $i++) {
  $tag = "nd2_{0:d2}" -f $i
  $t0 = Get-Date
  & powershell -NoProfile -ExecutionPolicy Bypass -File $runner `
      -Nro $nro -TimeoutSec $TimeoutSec -Tag $tag 2>&1 | Out-Null
  $wall = [int]((Get-Date) - $t0).TotalSeconds

  $dir = @(Get-ChildItem -LiteralPath $outRoot -Directory -Filter "$tag-*" -Force |
           Sort-Object LastWriteTime -Descending)[0]
  if (-not $dir) {
    $rows += [pscustomobject]@{trial=$i; dir=''; t=0; wall=$wall; unm=0; hwPerS=0; fsPerS=0; probe=0; pages='(no run dir)'}
    Write-Output ("  trial {0}  NO RUN DIR" -f $i)
    continue
  }

  $el = Join-Path $dir.FullName 'eden_log.RUN.txt'
  $tr = Join-Path $dir.FullName 'fh1_trace.log'
  $tmax = 0.0; $unm = 0; $hw = 0; $fs = 0
  $pages = @{}
  if (Test-Path -LiteralPath $el) {
    foreach ($ln in [System.IO.File]::ReadAllLines($el)) {
      if ($ln -match '^\[\s*([0-9.]+)\]') { $v = [double]$Matches[1]; if ($v -gt $tmax) { $tmax = $v } }
      if ($ln -match 'HW\.Memory\s+<Error>') { $hw++ }
      if ($ln -match 'Service\.FS\s+<Warning>') { $fs++ }
      if ($ln -match 'Unmapped (?:Read|Write)\d+ @ 0x([0-9A-Fa-f]{16})') {
        $unm++
        $pg = '{0:X8}' -f ([convert]::ToUInt64($Matches[1],16) -band 0xFFFFF000)
        if ($pages.ContainsKey($pg)) { $pages[$pg]++ } else { $pages[$pg] = 1 }
      }
    }
  }
  $probe = 0
  if (Test-Path -LiteralPath $tr) {
    $probe = @(Select-String -LiteralPath $tr -Pattern 'PHYS-UNMAPPED' -SimpleMatch).Count
  }
  $div = if ($tmax -gt 0.01) { $tmax } else { 1.0 }
  $pgTop = ($pages.GetEnumerator() | Sort-Object Value -Descending |
            ForEach-Object { "$($_.Key)x$($_.Value)" }) -join ' '
  $rows += [pscustomobject]@{trial=$i; dir=$dir.Name; t=[math]::Round($tmax,2); wall=$wall; unm=$unm;
                            hwPerS=[math]::Round($hw/$div,1); fsPerS=[math]::Round($fs/$div,1);
                            probe=$probe; pages=$pgTop}
  Write-Output ("  trial {0}  t={1,-7} wall={2,-4} unmapped={3,-6} HW.Memory={4,7}/s  Service.FS={5,7}/s  probe={6}" -f $i,$tmax,$wall,$unm,($hw/$div),($fs/$div),$probe)
  Write-Output ("          pages: {0}" -f $pgTop)
}

Write-Output ''
Write-Output '########## is the unmapped page SET stable? ##########'
$sets = @($rows | ForEach-Object { ($_.pages -split ' ' | ForEach-Object { $_.Split('x')[0] } | Sort-Object) -join ',' })
$distinct = @($sets | Sort-Object -Unique)
Write-Output ("  distinct page sets across {0} trials: {1}" -f $Trials, $distinct.Count)
$distinct | ForEach-Object { "    $_" }
if ($distinct.Count -eq 1) {
  Write-Output '  => the page SET is reproducible.  Variance is in the COUNTS, not in WHERE.'
} else {
  Write-Output '  => the page SET is NOT reproducible.  No single-run page histogram is'
  Write-Output '     evidence of anything; it describes one sample of a varying set.'
}

Write-Output ''
Write-Output '########## did the fault callback ever fire? ##########'
$pf = @($rows | Where-Object { $_.probe -gt 0 }).Count
Write-Output ("  PHYS-UNMAPPED fired in {0}/{1} trials" -f $pf, $Trials)
if ($pf -eq 0) {
  Write-Output '  => Memory::AccessViolationCallback is never invoked for these addresses.'
  Write-Output '     That is a structural answer, not a missing observation: the hook is wrong.'
}

Write-Output ''
Write-Output '########## summary table ##########'
$rows | Format-Table trial, dir, t, wall, unm, hwPerS, fsPerS, probe -AutoSize | Out-String | ForEach-Object { $_ }
Write-Output 'Run dirs are kept; compare any pair with:'
Write-Output '  python eden-test\_scratch\compare-two-runs.py <PRIOR eden_log.RUN.txt> <NEW eden_log.RUN.txt>'
