$ErrorActionPreference = 'Stop'
Set-Location 'E:/AI/FH1_SWITCH/eden-test/_scratch'
python rdf.py sub_8247FF58 2>&1 | Out-File -FilePath '_f58.txt' -Encoding utf8
Write-Output ('captured lines: ' + (Get-Content -LiteralPath '_f58.txt').Count)
Write-Output ''
Write-Output '--- assignments to r3 / r4 (the two out-params) ---'
Select-String -LiteralPath '_f58.txt' -Pattern 'ctx\.r3\.u64 =','ctx\.r4\.u64 =' | ForEach-Object { $_.Line.Trim() }
Write-Output ''
Write-Output '--- the header line (body extent) ---'
Get-Content -LiteralPath '_f58.txt' | Select-Object -First 3
Write-Output ''
Write-Output '--- last 12 lines: did we reach blr/return ? ---'
Get-Content -LiteralPath '_f58.txt' | Select-Object -Last 12
