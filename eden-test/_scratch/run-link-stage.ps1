# Run the two-stage link, waiting for Docker before EACH stage.
#
# Docker Desktop on this box crash-loops, and a single-shot ~16 minute link died
# with "error waiting for container: unexpected EOF" (docker rc=125) after producing
# nothing. Splitting the build and waiting before each half means a crash costs one
# half, and the surviving half leaves its .o / .a on the mounted volume.
param([string]$Stage = '1')

$wait = {
    for ($i = 1; $i -le 40; $i++) {
        $null = & docker info 2>&1
        if ($LASTEXITCODE -eq 0) { Write-Output "  docker up on attempt $i"; return $true }
        if ($i % 4 -eq 0) { Write-Output "  attempt $i/40 : daemon not ready" }
        Start-Sleep -Seconds 15
    }
    return $false
}

if (-not (& $wait)) { Write-Output 'docker never came up'; exit 1 }

$script = "/work/eden-test/_scratch/link_stage$Stage.sh"
Write-Output "=== running stage $Stage : $script ==="
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash $script 2>&1 | Write-Output
$rc = $LASTEXITCODE
Write-Output "=== stage $Stage rc=$rc ==="

Write-Output ''
Write-Output '=== out\fh1-reimpl contents ==='
$o = 'E:\AI\FH1_SWITCH\out\fh1-reimpl'
if (Test-Path -LiteralPath $o) {
    Get-ChildItem -LiteralPath $o -File -ErrorAction SilentlyContinue |
        Sort-Object Length -Descending | Select-Object -First 10 |
        ForEach-Object { Write-Output ("  {0,14:N0}  {1}" -f $_.Length, $_.Name) }
} else { Write-Output '  (not created)' }
exit $rc
