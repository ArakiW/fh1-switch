# Host-side driver: wait for the Docker daemon, then verify the reimplemented entry TU.
# Docker Desktop on this box crash-loops; `docker run` failing once means nothing about
# whether the compile is clean. An earlier run reported "exit 1" for exactly this reason
# and it nearly got recorded as a compile failure.
$ErrorActionPreference = 'Continue'

for ($i = 1; $i -le 40; $i++) {
    $null = & docker info 2>&1
    if ($LASTEXITCODE -eq 0) { Write-Output "=== docker up on attempt $i ==="; break }
    Write-Output "attempt $i/40 : daemon not ready"
    Start-Sleep -Seconds 15
}
$null = & docker info 2>&1
if ($LASTEXITCODE -ne 0) { Write-Output 'docker never came up'; exit 1 }

Write-Output ''
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/eden-test/_scratch/verify-entry-tu.sh 2>&1 | Write-Output
$rc = $LASTEXITCODE
Write-Output "=== verify-entry-tu.sh rc=$rc ==="
exit $rc
