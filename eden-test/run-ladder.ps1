<#
  run-ladder.ps1 -- boot every ladder NRO once, record how far each gets.

  Each run is capped at 25s: in every observed failure the last log line lands
  around t=3s, so anything past that is the guest spinning, not progress.

  Emits one TSV row per NRO: tag, sizeMiB, verdict, last timestamp, and the
  final log line, which is the real signal.
#>
$ErrorActionPreference = 'Continue'
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force

$Ladder = 'E:\AI\FH1_SWITCH\out\fh1-ladder'
$Runner = 'E:\AI\FH1_SWITCH\eden-test\run-eden-nro.ps1'
$OutCsv = 'E:\AI\FH1_SWITCH\eden-test\ladder-summary.tsv'

$nros = Get-ChildItem -LiteralPath $Ladder -Filter '*.nro' | Sort-Object Name
$rows = @()

Write-Output ("{0,-10} {1,8} {2,-10} {3,-9} {4}" -f 'NRO', 'MiB', 'verdict', 'last_t', 'last_log_line')
Write-Output ('-' * 110)

foreach ($n in $nros) {
  $tag = [System.IO.Path]::GetFileNameWithoutExtension($n.Name)
  $mb  = [math]::Round($n.Length / 1MB, 2)

  $raw = & $Runner -Nro $n.FullName -TimeoutSec 25 -Tag $tag 6>&1 | Out-String

  $verdict = 'UNKNOWN'
  if ($raw -match 'verdict\s*:\s*(\S+)') { $verdict = $Matches[1] }

  $runlog = $null
  if ($raw -match 'outdir\s*:\s*(\S+)') { $runlog = Join-Path $Matches[1] 'eden_log.RUN.txt' }

  $lastT = ''
  $lastLine = ''
  if ($runlog -and (Test-Path -LiteralPath $runlog)) {
    $lines = Get-Content -LiteralPath $runlog | Where-Object { $_ -match '\S' }
    if ($lines.Count -gt 0) {
      $lastLine = $lines[-1]
      if ($lastLine -match '^\[\s*([0-9]+\.[0-9]+)\]') { $lastT = $Matches[1] }
    }
  }

  # strip the timestamp + severity prefix so the column stays readable
  $short = $lastLine -replace '^\[\s*[0-9.]+\]\s*', '' -replace '\s+', ' '
  if ($short.Length -gt 62) { $short = $short.Substring(0, 62) + '..' }

  Write-Output ("{0,-10} {1,8} {2,-10} {3,-9} {4}" -f $tag, $mb, $verdict, $lastT, $short)

  $rows += [pscustomobject]@{
    nro        = $tag
    sizeMiB    = $mb
    verdict    = $verdict
    last_t     = $lastT
    last_line  = $lastLine
    rundir     = if ($runlog) { Split-Path -Parent $runlog } else { '' }
  }
}

$rows | Export-Csv -LiteralPath $OutCsv -NoTypeInformation -Encoding UTF8
Write-Output ""
Write-Output "wrote $OutCsv"
