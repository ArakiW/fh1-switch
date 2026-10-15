# Stage 1 then stage 2, waiting for Docker before each.
# The three link fixes just applied have to survive a real compile and a real link.
$ErrorActionPreference = 'Continue'
$wait = {
    for ($i = 1; $i -le 40; $i++) {
        $null = & docker info 2>&1
        if ($LASTEXITCODE -eq 0) { return $true }
        if ($i % 4 -eq 0) { Write-Output "  docker: attempt $i/40 not ready" }
        Start-Sleep -Seconds 15
    }
    return $false
}
foreach ($s in @('1','2')) {
    if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }
    Write-Output ''
    Write-Output "############ STAGE $s ############"
    & docker run --rm `
        -v 'E:\AI\FH1_SWITCH:/work' `
        -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
        ac-switch-builder-llvm18:latest `
        bash "/work/eden-test/_scratch/link_stage$s.sh" 2>&1 | Write-Output
    $rc = $LASTEXITCODE
    Write-Output "=== stage $s rc=$rc ==="
    if ($rc -ne 0) { break }
}
Write-Output ''
Write-Output '=== out\fh1-reimpl ==='
$o = 'E:\AI\FH1_SWITCH\out\fh1-reimpl'
if (Test-Path -LiteralPath $o) {
    Get-ChildItem -LiteralPath $o -File -ErrorAction SilentlyContinue |
        Sort-Object Length -Descending | Select-Object -First 8 |
        ForEach-Object { Write-Output ("  {0,14:N0}  {1}" -f $_.Length, $_.Name) }
    $nro = Join-Path $o 'fh1-switch.nro'
    if (Test-Path -LiteralPath $nro) {
        Write-Output ''
        Write-Output '=== census markers in the new NRO ==='
        foreach ($m in @('PC-SAMPLE entries=','CALL-CENSUS all_indirect=','BOOTGATE table slots=','WALK calls=','THREADS (')) {
            $n = @(Select-String -LiteralPath $nro -Pattern $m -SimpleMatch -Encoding Default -ErrorAction SilentlyContinue).Count
            Write-Output ("  {0,-26} {1}" -f $m, $(if ($n -gt 0) { "YES" } else { 'NO' }))
        }
    }
}
