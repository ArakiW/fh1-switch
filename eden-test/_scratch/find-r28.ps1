$ErrorActionPreference = 'Stop'
Set-Location 'E:/AI/FH1_SWITCH/eden-test/_scratch'
Write-Output '--- every write to r28 inside sub_8247FF58 ---'
Select-String -LiteralPath '_f58.txt' -Pattern 'ctx\.r28\.' | ForEach-Object { $_.Line.Trim() }
Write-Output ''
Write-Output '--- where r28 is assigned / copied (lis, mr, or a call result) ---'
Select-String -LiteralPath '_f58.txt' -Pattern 'r28' -Context 1,1 | Select-Object -First 14 | ForEach-Object {
  ($_.Context.PreContext + $_.Line + $_.Context.PostContext) | ForEach-Object { $_.Trim() }
  '   ---'
}
