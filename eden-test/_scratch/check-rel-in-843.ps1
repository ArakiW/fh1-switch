$ErrorActionPreference = 'Stop'
Set-Location 'E:/AI/FH1_SWITCH/eden-test/_scratch'
python calls.py sub_824843E8 2>&1 | Out-File -FilePath '_b843b.txt' -Encoding utf8
$rels = @('sub_82E483A8','sub_82E49C08','sub_82E4A4E0','sub_8255AE10','sub_82DCE0C0',
          'sub_82E49340','sub_82D4F3D0','sub_82DCF890','sub_825A6208','sub_82DDC188',
          'sub_82BAD518','sub_82473090')
foreach ($n in $rels) {
  $c = (Select-String -LiteralPath '_b843b.txt' -Pattern $n -SimpleMatch).Count
  Write-Output ("{0,-14} in sub_824843E8 callees: {1}" -f $n, $c)
}
Write-Output ''
Write-Output '--- sub_82C00E50 called directly from sub_824843E8? ---'
Write-Output ((Select-String -LiteralPath '_b843b.txt' -Pattern 'sub_82C00E50' -SimpleMatch).Count)
Write-Output '--- does sub_824843E8 reach the wait wrapper at all (blr or direct)? ---'
foreach ($n in 'sub_82465EC0','sub_82465EB8','sub_82C07068','sub_823E91C0','sub_824843E8') {
  $c = (Select-String -LiteralPath '_b843b.txt' -Pattern $n -SimpleMatch).Count
  Write-Output ("{0,-14} hits: {1}" -f $n, $c)
}
