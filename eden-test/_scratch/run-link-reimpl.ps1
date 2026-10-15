# Wait for Docker, then full-link the reimplemented entry TU into a fresh output dir.
$ErrorActionPreference = 'Continue'

for ($i = 1; $i -le 40; $i++) {
    $null = & docker info 2>&1
    if ($LASTEXITCODE -eq 0) { Write-Output "=== docker up on attempt $i ==="; break }
    if ($i % 4 -eq 0) { Write-Output "attempt $i/40 : daemon not ready" }
    Start-Sleep -Seconds 15
}
$null = & docker info 2>&1
if ($LASTEXITCODE -ne 0) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/eden-test/_scratch/proj_link_reimpl.sh 2>&1 | Write-Output
$rc = $LASTEXITCODE
Write-Output "=== proj_link_reimpl.sh rc=$rc ==="

Write-Output ''
Write-Output '=== output dir ==='
$o = 'E:\AI\FH1_SWITCH\out\fh1-reimpl'
if (Test-Path -LiteralPath $o) {
    Get-ChildItem -LiteralPath $o -File -ErrorAction SilentlyContinue |
        Sort-Object Length -Descending | Select-Object -First 8 |
        ForEach-Object { Write-Output ("  {0,14:N0}  {1}" -f $_.Length, $_.Name) }
    $nro = Join-Path $o 'fh1-switch.nro'
    if (Test-Path -LiteralPath $nro) {
        Write-Output ''
        Write-Output '=== does the new NRO carry the census markers? ==='
        foreach ($m in @('PC-SAMPLE entries=','CALL-CENSUS all_indirect=','BOOTGATE table slots=','WALK calls=')) {
            $n = @(Select-String -LiteralPath $nro -Pattern $m -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue).Count
            Write-Output ("  {0,-26} {1}" -f $m, $(if ($n -gt 0) { "YES ($n)" } else { 'NO' }))
        }
    }
}
exit $rc
