$ErrorActionPreference = 'Stop'
Set-Location 'E:/AI/FH1_SWITCH/eden-test/_scratch'
Write-Output '--- gate ---'
python fnwatch-name-check.py 2>&1 | Select-String -Pattern 'table read','DUP ','WIDE','VERDICT','MISS'
Write-Output '--- syntax ---'
docker run --rm -e DEVKITPRO=/opt/devkitpro -v "E:\AI\FH1_SWITCH:/work" -w /work devkitpro/devkita64:latest bash /work/eden-test/syntax-main.sh 2>&1 | Select-Object -Last 6
