# Host-side build driver: wait for the Docker daemon, then relink the NRO.
#
# The wait loop MUST live on the host. A container cannot wait for the daemon that
# would have to start it, and Docker Desktop on this box crash-loops.
#
# Symptom being worked around, verbatim:
#   500 Internal Server Error for API route and version
#   http://%2F%2F.%2Fpipe%2FdockerDesktopLinuxEngine/v1.55/images/json
# The daemon process stays listed and `docker ps` intermittently succeeds, so a
# single failed `docker run` does not mean the build is impossible.
$ErrorActionPreference = 'Continue'

$tries = 60
$sleepSec = 15

$up = $false
for ($i = 1; $i -le $tries; $i++) {
    $null = & docker info 2>&1
    if ($LASTEXITCODE -eq 0) {
        Write-Output "=== docker is up on attempt $i ==="
        & docker version --format 'server={{.Server.Version}}' 2>&1 | Write-Output
        $up = $true
        break
    }
    Write-Output "attempt $i/$tries : docker not ready, sleeping $sleepSec s"
    Start-Sleep -Seconds $sleepSec
}

if (-not $up) {
    Write-Output "=== DOCKER NEVER CAME UP after $tries attempts ($([int]($tries*$sleepSec/60)) min) ==="
    exit 1
}

Write-Output ''
Write-Output '=== host bind-mount preflight ==='
# The build mounts /work/sdk from rexglue. An EMPTY /work/sdk is a known trap on
# this project: the build then fails with a wall of missing-header errors instead
# of naming the real cause, so check before spending the link.
$sdk = 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue'
$obj = 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\obj-aarch64'
foreach ($p in @($sdk, $obj)) {
    if (Test-Path -LiteralPath $p) {
        $n = @(Get-ChildItem -LiteralPath $p -Recurse -File -ErrorAction SilentlyContinue)
        Write-Output ("  {0} -> {1} files" -f $p, $n.Count)
    } else {
        Write-Output ("  {0} -> MISSING" -f $p)
        exit 2
    }
}

Write-Output ''
Write-Output '=== relink (only extdata changed; the 233 guest objects are reused) ==='
& docker run --rm `
    -v 'E:\AI\FH1_SWITCH:/work' `
    -v 'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue:/work/sdk' `
    ac-switch-builder-llvm18:latest `
    bash /work/projects/nro-slimming/scripts/proj_link_extdata.sh 2>&1 | Write-Output

$rc = $LASTEXITCODE
Write-Output ''
Write-Output "=== proj_link_extdata.sh rc=$rc ==="
exit $rc
