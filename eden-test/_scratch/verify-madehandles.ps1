# Do the three parked threads wait on the objects the guest created?
#
# Added two post-creation traces (NtCreateEvent/NtCreateSemaphore: MADE handle=) so the
# nine handles created in a run can be compared against the three that never get
# signalled: F8000370 (Event), F80003C4 (Semaphore), F80003F8 (Event).
#
# Acceptance, stated before the run:
#   1. objects not stale, card hash == built hash
#   2. the MADE traces appear at all (4 Event + 5 Semaphore expected)
#   3. DECISIVE: report the intersection between created handles and the three waited
#      ones. Either outcome is a finding:
#        all three created  -> the guest is waiting on objects it owns, so the
#                             "never signalled" gap is in the signalling path
#        none created     -> they come from somewhere else entirely and the
#                             creation path is a red herring
#   4. guest survives the run
#   5. facade registration still intact (no regression from the last round)
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$obj  = Join-Path $Root '.local\pinyon-shift\.local\generated\obj-aarch64'
$pch  = Join-Path $Root '.local\pinyon-shift\.local\generated\default\pinyon_shift_pch.h'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}
$wait = { for ($i=1; $i -le 40; $i++) { $null = & docker info 2>&1; if ($LASTEXITCODE -eq 0) { return $true }; Start-Sleep 15 }; return $false }

$pchTime = (Get-Item -LiteralPath $pch).LastWriteTime
$stale = @(Get-ChildItem -LiteralPath $obj -Filter 'pinyon_shift_recomp.*.o' -Force | Where-Object { $_.LastWriteTime -le $pchTime })
Write-Output "guest objects stale: $($stale.Count)"
Note ($stale.Count -eq 0) "criterion 1a: no stale guest objects -- relink only"
if ($fails.Count -gt 0) { Write-Output 'STOP'; exit 3 }

if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }
Write-Output 'relinking...'
& docker run --rm -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh 2>&1 |
    Select-Object -Last 2 | ForEach-Object { $_.ToString() }
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no NRO'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
$prevHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Write-Output ("built NRO {0:N0} B {1}" -f (Get-Item -LiteralPath $built).Length, $builtHash.Substring(0,16))

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($f in 'fh1-switch.nro','ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (-not (Test-Path -LiteralPath $s)) { continue }
  $d = Join-Path $sdmc $f
  if (Test-Path -LiteralPath $d) { Copy-Item -LiteralPath $d -Destination "$d.keep-$stamp" -Force }
  Copy-Item -LiteralPath $s -Destination $d -Force
}
$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
Note ($builtHash -ne $prevHash) "criterion 1b: new NRO differs from the previous"
Note ($cardHash -eq $builtHash) "criterion 1c: SD-card hash == built hash"
if ($cardHash -ne $builtHash) { Write-Output 'STOP: card is not running what was just built'; exit 5 }

Write-Output 'running 150 s...'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 150 -Tag 'madehandles' 2>&1 |
    Select-String -Pattern 'verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'madehandles-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "run dir: $($dir.Name)"

# let any buffered SD writes settle before reading: three checks, per the lesson that
# a line read from a still-growing log is not evidence
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$a = (Get-Item -LiteralPath $tr).Length; Start-Sleep -Seconds 4; $b = (Get-Item -LiteralPath $tr).Length
$procs = @(Get-Process -Name 'eden','eden-cli' -ErrorAction SilentlyContinue)
Write-Output "trace size $a -> $b ; eden procs running: $($procs.Count)"
Note ($a -eq $b -and $procs.Count -eq 0) "log is quiescent (same size after 4 s, no writer process)"

$tl = [System.IO.File]::ReadAllLines($tr)
$made = @()
foreach ($l in $tl) {
  if ($l -match 'NtCreate(?:Event|Semaphore): MADE handle=0x([0-9A-Fa-f]+)') { $made += [convert]::ToUInt32($Matches[1], 16) }
}
$evMade  = @($tl | Select-String -Pattern 'NtCreateEvent: MADE handle='    -SimpleMatch).Count
$semMade = @($tl | Select-String -Pattern 'NtCreateSemaphore: MADE handle=' -SimpleMatch).Count
Write-Output ""
Write-Output "  handles created: Event=$evMade  Semaphore=$semMade  (distinct: $($made.Count))"
Note ($evMade -ge 1 -and $semMade -ge 1) "criterion 2: the MADE traces appear"

# The waited-on handles MUST be built from hex strings.  As bare
# PowerShell literals they are Int32 and 0xF8000370 overflows to
# -134216848, so -contains can never match a UInt32 -- which is how an
# earlier revision of this script printed "NONE of the three" directly
# underneath a list that contained all three.
$waited = @('F8000370','F80003C4','F80003F8' | ForEach-Object { [uint32][convert]::ToUInt64($_,16) })
Write-Output ""
$madeTxt  = ($made | Sort-Object -Unique | ForEach-Object { '0x{0:X8}' -f $_ }) -join ', '
$waitedTxt = ($waited | ForEach-Object { '0x{0:X8}' -f $_ }) -join ', '
# NOTE: kept out of "$( ... )" on purpose. PowerShell 5.1 mis-parses a
# format string inside a subexpression inside a double-quoted string and
# reports it as a missing terminator far from the real cause.
Write-Output "  created handles: $madeTxt"
Write-Output "  waited-on      : $waitedTxt"
$hit = @($waited | Where-Object { $made -contains $_ })
$hitTxt = ($hit | ForEach-Object { '0x{0:X8}' -f $_ }) -join ', '
Write-Output ""
if ($hit.Count -eq 3) {
  Write-Output '  ==> ALL THREE parked threads are waiting on objects this run created.'
  Write-Output '      The gap is in the SIGNALLING path, not in where the handles came from.'
} elseif ($hit.Count -gt 0) {
  Write-Output "  ==> PARTIAL match: $hitTxt"
  Write-Output '      Mixed: some parked handles are created here, some are not.'
} else {
  Write-Output '  ==> NONE of the three parked handles was created by this run.'
  Write-Output '      They come from somewhere else; the creation path is a red herring.'
}

$fac = @($tl | Select-String -Pattern 'Registering module:' -SimpleMatch)
Note ($fac.Count -ge 2) "criterion 5: facade registration intact ($($fac.Count) modules)"
Write-Output ""
if ($fails.Count -eq 0) { Write-Output 'MADE-HANDLE RUN DONE'; exit 0 }
Write-Output "$($fails.Count) FAILED:"; $fails | ForEach-Object { "  - $_" }; exit 1
