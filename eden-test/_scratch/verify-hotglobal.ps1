# HOTGLOBAL measurement round.  Build already done (full 31-TU rebuild, rc=0, all .err 0 B).
#
# THE QUESTION.  Over the union of all 89 PC rings the two hottest guest functions in
# the whole run are:
#     sub_82A81080   16,252 entries   recomp.84.cpp:19399
#     sub_82A810A0   14,770 entries   recomp.76.cpp:20232
# Both are leaves with the same prefix:
#     lis r11,-31966 ; addi r11,r11,-10016 ; lwz r11,200(r11)  ==>  *(u32*)0x8321D9A8
#     rlwinm r10,r3,1,0,30 ; lhzx r11,r10,r11                 ==>  *(u16*)(that + r3*2)
#     andi./clrlwi -> r11 & 0x103 (one) / r11 & 0x1 (the other)
# So 0x8321D9A8 is a GLOBAL HOLDING A POINTER to a u16 flag table, dereferenced ~31k
# times per run while never advancing.  This measures that one word.
#
# Acceptance criteria, written before the run:
#   A. the built NRO differs from the card's (no silent no-op build)
#   B. 'HOTGLOBAL' is present in the NRO strings (the report line really shipped)
#   C. the run emits at least one HOTGLOBAL line
#   D. no regression: >=14 startup marks, guest main thread launched, pre-commit clean
#   E. REPORTED, NOT asserted: the value. Asserting it here would assert the answer.
#
# Backup policy: the SD card already holds 24 NRO backups (2.73 GiB) and the user has
# not answered a cleanup request.  verify-gfx-band.ps1 unconditionally made a 25th.
# Instead: verify that some existing .keep-* already has the card NRO's hash, and skip
# creating a new backup if so.  If none matches, refuse to deploy rather than silently
# taking the only copy.
param(
  # Replace the card NRO without preserving it.  Only valid when the build currently
  # on the card is an INTERMEDIATE measurement artifact whose readings are already
  # extracted into logs on disk -- never for a milestone.  The reason is mandatory and
  # is printed into the transcript, so a skipped backup can never be silent.
  [string]$DisposableCardNro = ''
)
$ErrorActionPreference = 'Continue'
$Root = 'E:\AI\FH1_SWITCH'
$sdmc = Join-Path $Root 'tools\Eden-Windows-v0.2.1-pgo\user\sdmc\switch\fh1'
$out  = Join-Path $Root 'out\fh1-trace'
$card = Join-Path $sdmc 'fh1-switch.nro'
$fails = @()
function Note($ok, $msg) {
  if ($ok) { Write-Output "  [ok]   $msg" } else { Write-Output "  [FAIL] $msg"; $script:fails += $msg }
}

$cardHash = (Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash
$cardLen  = (Get-Item -LiteralPath $card).Length
Write-Output ("########## 0. pre-state: card NRO {0:N0} B {1} ##########" -f $cardLen, $cardHash.Substring(0,16))

Write-Output ''
Write-Output '########## 1. the built artifact ##########'
$built = Join-Path $out 'fh1-switch.nro'
if (-not (Test-Path -LiteralPath $built)) { Write-Output 'STOP: no built NRO in out\fh1-trace'; exit 4 }
$builtHash = (Get-FileHash -LiteralPath $built -Algorithm SHA256).Hash
$builtLen  = (Get-Item -LiteralPath $built).Length
Write-Output ("  built {0:N0} B {1}" -f $builtLen, $builtHash.Substring(0,16))
Note ($builtHash -ne $cardHash) "criterion A: the built NRO differs from the card's"

Write-Output ''
Write-Output '########## 2. the report line really shipped ##########'
$strFile = Join-Path $env:TEMP 'fh1-nro-hotglobal.txt'
& docker run --rm -v 'E:\AI\FH1_SWITCH:/work' ac-switch-builder-llvm18:latest `
    strings -a /work/out/fh1-trace/fh1-switch.nro 2>&1 | Out-File -LiteralPath $strFile -Encoding utf8
foreach ($n in 'HOTGLOBAL','BOOTGATE','GFX-BAND','CALL-CENSUS') {
  $c = @(Select-String -LiteralPath $strFile -Pattern $n -SimpleMatch).Count
  Write-Output ("  {0,-12} x{1}" -f $n, $c)
}
Note (@(Select-String -LiteralPath $strFile -Pattern 'HOTGLOBAL' -SimpleMatch).Count -ge 1) "criterion B: HOTGLOBAL shipped in the NRO"

Write-Output ''
Write-Output '########## 3. is the current card NRO already backed up? ##########'
$keeps = @(Get-ChildItem -LiteralPath $sdmc -File -Filter 'fh1-switch.nro.keep-*' -ErrorAction SilentlyContinue)
Write-Output ("  {0} existing .keep-* backups ({1:N0} MiB total)" -f $keeps.Count, (($keeps | Measure-Object Length -Sum).Sum / 1MB))
$match = @()
foreach ($k in $keeps) {
  if ((Get-FileHash -LiteralPath $k.FullName -Algorithm SHA256).Hash -eq $cardHash) { $match += $k.Name }
}
if ($match.Count -gt 0) {
  Write-Output ("  card hash is already preserved by: {0}" -f ($match -join ', '))
  Write-Output '  -> no new backup (this is the only thing that was going to create #25)'
} else {
  if ($DisposableCardNro) {
    Write-Output '  NO existing backup has this hash, and -DisposableCardNro was given.'
    Write-Output ("  DECLARED DISPOSABLE: {0}" -f $DisposableCardNro)
    Write-Output '  -> no new backup. The guard is still on for every other build.'
  } else {
    # Verified by a workspace-wide search first: the card NRO is the ONLY copy.  The
    # pile is already 2.6 GiB and a cleanup request went unanswered, but destroying the
    # only copy of a known-good build to save 122 MiB is the wrong trade, and creating
    # a file is additive -- it is the one direction that cannot lose anything.
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $dest = "$card.keep-hotglobal-$stamp"
    Copy-Item -LiteralPath $card -Destination $dest -Force
    $ok = ((Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash -eq $cardHash)
    Note $ok "no existing backup matched, so one was made: $(Split-Path $dest -Leaf)"
    if (-not $ok) { Write-Output 'STOP: the new backup does not match the source'; exit 7 }
    Write-Output ("  pile is now {0:N0} MiB" -f ((Get-ChildItem -LiteralPath $sdmc -File -Filter 'fh1-switch.nro.keep-*' | Measure-Object Length -Sum).Sum / 1MB))
  }
}

Write-Output ''
Write-Output '########## 4. deploy ##########'
foreach ($f in 'ppc_func_mappings.bin','ppc_func_mappings_xmedia.bin','ppc_func_mappings_speech.bin') {
  $s = Join-Path $out $f
  if (Test-Path -LiteralPath $s) { Copy-Item -LiteralPath $s -Destination (Join-Path $sdmc $f) -Force }
}
Copy-Item -LiteralPath $built -Destination $card -Force
Note ((Get-FileHash -LiteralPath $card -Algorithm SHA256).Hash -eq $builtHash) "card hash == built hash after deploy"

Write-Output ''
Write-Output '########## 5. run 120 s ##########'
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $Root 'eden-test\run-eden-nro.ps1') `
    -Nro $card -TimeoutSec 120 -Tag 'hotglobal' 2>&1 |
    Select-String -Pattern 'tag     :|verdict :|outdir  :' | ForEach-Object { $_.Line }
$dir = @(Get-ChildItem -LiteralPath (Join-Path $Root 'eden-test\runs') -Directory -Filter 'hotglobal-*' -Force |
         Sort-Object LastWriteTime -Descending)[0]
if (-not $dir) { Write-Output 'no run dir'; exit 6 }
Write-Output "  run dir: $($dir.FullName)"

Write-Output ''
Write-Output '########## 6. THE MEASUREMENT ##########'
$tr = Join-Path $dir.FullName 'fh1_trace.log'
$cc = Join-Path $dir.FullName 'fh1_call_census.log'   # WatchEmit's sink
$tl = if (Test-Path -LiteralPath $tr) { [System.IO.File]::ReadAllLines($tr) } else { @() }
$cl = if (Test-Path -LiteralPath $cc) { [System.IO.File]::ReadAllLines($cc) } else { @() }
Write-Output ("  trace {0} lines, census {1} lines" -f $tl.Count, $cl.Count)

$hg = @($cl | Select-String -Pattern 'HOTGLOBAL' -SimpleMatch)
if ($hg.Count -gt 0) {
  Write-Output '  --- HOTGLOBAL, first report ---'
  $start = $hg[0].LineNumber
  $cl | Select-Object -Skip ($start - 1) -First 18 | ForEach-Object { "      $($_.Trim())" }
  Write-Output '  --- HOTGLOBAL, last report ---'
  $start = $hg[-1].LineNumber
  $cl | Select-Object -Skip ($start - 1) -First 18 | ForEach-Object { "      $($_.Trim())" }
  Write-Output ("  reports seen: {0}" -f $hg.Count)
  Note $true "criterion C: the run emitted HOTGLOBAL lines"
} else {
  Note $false "criterion C: no HOTGLOBAL line in the census log"
  Write-Output ("    HOTGLOBAL in fh1_trace.log: {0}" -f @(Select-String -LiteralPath $tr -Pattern 'HOTGLOBAL' -SimpleMatch -ErrorAction SilentlyContinue).Count)
}

Write-Output ''
Write-Output '########## 7. no regression ##########'
$marks = @($tl | Select-String -Pattern 'MARK ' -SimpleMatch)
Write-Output ("  startup marks: {0}" -f $marks.Count)
Note ($marks.Count -ge 14) "criterion D1: 14 startup marks"
Note (@($marks | Where-Object { $_.Line -match 'GUEST MAIN THREAD LAUNCHED' }).Count -ge 1) "criterion D2: guest main thread launched"
$pc = @($tl | Select-String -Pattern 'Pre-committed guest' -SimpleMatch)
Note (@($pc | Where-Object { $_.Line -notmatch 'FAILED' }).Count -ge 3) "criterion D3: three pre-commit lines, none FAILED"

Write-Output ''
if ($fails.Count -eq 0) { Write-Output 'HOTGLOBAL ROUND COMPLETE' } else { Write-Output "$($fails.Count) FAILED:"; $fails | ForEach-Object { "  - $_" } }
