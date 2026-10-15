# Refuse to start a build while another builder container is already running.
#
# This is not hypothetical.  On 2026-10-04 a build was "cancelled" with task_stop at
# 05:44; that only detached the local task and left `docker run` alive, so the
# container kept compiling.  A second build was started at 05:48, and because
# link-trace.sh line 38 does `rm -rf "$OUT"` and both containers share /work through
# the same bind mount, the two builds overwrote each other's objects.  The second one
# failed its link with ~20 "cannot find kernel_*.o" and build-verify reported
# "ELF MISSING" -- a failure that reads like a code problem and was entirely
# self-inflicted.  Detecting it cost a 45-minute build.
#
# Host-side on purpose: it inspects the docker daemon, so it cannot live inside the
# container it is guarding.  The container-side equivalent of this guard does not
# exist, which is exactly why the race was possible.

$ErrorActionPreference = 'Stop'
$Image = 'ac-switch-builder-llvm18:latest'

$running = @(docker ps --filter "ancestor=$Image" --format '{{.ID}}|{{.Status}}|{{.Command}}' 2>$null |
             Where-Object { $_ -and $_.Trim() })

if ($running.Count -ne 0) {
    Write-Output "REFUSING TO START: $($running.Count) builder container(s) already running on $Image."
    Write-Output ""
    foreach ($r in $running) { Write-Output "  $r" }
    Write-Output ""
    Write-Output "  A previous build is still writing into out\fh1-trace, and its"
    Write-Output "  'rm -rf `$OUT' races with a new one.  Two concurrent builds produce"
    Write-Output "  'cannot find *.o' link errors that look like code problems but are not."
    Write-Output ""
    Write-Output "  Inspect, then stop them:"
    Write-Output "    docker logs  <id> | Select-Object -Last 40"
    Write-Output "    docker rm -f <id>"
    exit 1
}

Write-Output "preflight: no other builder container running, safe to start"
exit 0
