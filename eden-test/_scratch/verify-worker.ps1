$ErrorActionPreference = 'Stop'
Set-Location 'E:/AI/FH1_SWITCH/eden-test/_scratch'

Write-Output '=== A. is sub_82A7C738 (global ctor table executor) a DIRECT callee of sub_824843E8? ==='
Write-Output ("  in _b843b.txt: " + (Select-String -LiteralPath '_b843b.txt' -Pattern 'sub_82A7C738' -SimpleMatch).Count)
Write-Output ("  in _b843_callers.txt: " + (Select-String -LiteralPath '_b843_callers.txt' -Pattern 'sub_82A7C738' -SimpleMatch).Count)

Write-Output ''
Write-Output '=== B. what owns 0x82A7CF38 (the worker last lr) and 0x82A7C7F0 (on its guest stack) ? ==='
python addr-owner.py 82A7CF38 82A7C7F0 82A7D400 2>&1

Write-Output ''
Write-Output '=== C. sub_82A7C738 shape: how many entries, does it loop, does it dispatch ==='
python calls.py sub_82A7C738 2>&1 | Select-Object -First 14

Write-Output ''
Write-Output '=== D. the tid=3 (worker) guest stack, verbatim, last block of fnw63-03 ==='
Set-Location 'E:/AI/FH1_SWITCH/eden-test/runs/fnw63-03-20261019-011121'
$t = Get-Content -LiteralPath 'fh1_crash.log'
$i = ($t | Select-String -Pattern 'THREADS \(heartbeat\)' | Select-Object -Last 1).LineNumber
$t[($i-1)..($i+40)] | Select-String -Pattern 'F-handle=F80003E4' -SimpleMatch | ForEach-Object { $_.Line.Trim() }
$n = ($t | Select-String -Pattern 'STACK F80003E4' | Select-Object -Last 1).LineNumber
$t[($n-1)..($n+9)] | ForEach-Object { $_.TrimEnd() }
