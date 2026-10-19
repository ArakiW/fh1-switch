$ErrorActionPreference = 'Stop'
$src = 'E:/AI/FH1_SWITCH/eden-test/_scratch/doc-append.py'
$dst = 'E:/AI/FH1_SWITCH/eden-test/_scratch/doc-append71.py'
$text = [System.IO.File]::ReadAllText($src)
$text = $text.Replace('doc-sec53.md', 'doc-sec71.md')
[System.IO.File]::WriteAllText($dst, $text, (New-Object System.Text.UTF8Encoding($false)))
Set-Location 'E:/AI/FH1_SWITCH/eden-test/_scratch'
python $dst
