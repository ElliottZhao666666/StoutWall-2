param([Parameter(Mandatory=$true)][string]$Root,[string]$Runtime="",[int]$RecordCount=275)
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot -Parent
if(!$Runtime){$Runtime=Join-Path $project 'build/ui-refinement-20261201/bin'}
$Root=[IO.Path]::GetFullPath($Root)
if(!(Test-Path -LiteralPath (Join-Path $Root 'Gallery/Stout_WallGallery_Index.DDT'))){throw 'Use an owned, completed pressure-probe root.'}
if(Test-Path -LiteralPath (Join-Path $Root 'ui-scenario.txt')){throw 'This root already has a UI scenario.'}
$gallery=Join-Path $Root 'Gallery'
@"
[General]
Mode=2
ChangeFreq=3
ChangeRandom=0
AutoSave=0
First=0
source=2
[Gallery]
dir=$gallery
pause=1
[CurrentWall]
size=0
"@ | Set-Content -LiteralPath (Join-Path $Root 'StoutWall.cfg') -Encoding utf8
$lines=[Collections.Generic.List[string]]::new()
@('ready','appearance 1','workbench','wait 35','capture workbench real-gallery-first','check cache 0','check nochildren 0') | ForEach-Object {$lines.Add($_)}
for($i=0;$i -lt 28;$i++){
    $lines.Add('scroll workbench 1280 500');$lines.Add('wait 1');$lines.Add('check cache 0')
}
@('wait 30','capture workbench real-gallery-last','check cache 0',
  'scroll workbench -40000 500','wait 30','capture workbench real-gallery-return',
  'appearance 2','dpi workbench 144','wait 25','capture workbench real-gallery-dpi-150',
  'check cache 0','recover workbench','wait 25','check cache 0',
  'dpi workbench 192','wait 25','capture workbench real-gallery-dpi-200','check cache 0',
  'dpi workbench system','browsesize 4','ready','wait 25','capture workbench real-gallery-portrait',
  'check cache 0','browsesize 2','ready','wait 20','exit') | ForEach-Object {$lines.Add($_)}
$lines | Set-Content -LiteralPath (Join-Path $Root 'ui-scenario.txt') -Encoding utf8NoBOM
$p=Start-Process -FilePath (Join-Path $Runtime 'StoutWall.exe') -ArgumentList @('--ui-test','--data-root',('"'+$Root+'"')) -PassThru
Write-Output "GALLERY_UI_ROOT=$Root"
$peak=[long]0;$private=[long]0;$started=Get-Date
while(!$p.WaitForExit(250)){
    $p.Refresh();$peak=[Math]::Max($peak,$p.PeakWorkingSet64);$private=[Math]::Max($private,$p.PrivateMemorySize64)
    if(((Get-Date)-$started).TotalSeconds -gt 240){throw 'Gallery UI stress exceeded four minutes.'}
}
@{peak_working_set_bytes=$peak;max_sampled_private_bytes=$private;elapsed_seconds=((Get-Date)-$started).TotalSeconds;exit_code=$p.ExitCode;record_count=$RecordCount;rapid_scroll_steps=28} |
    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Root 'ui-memory.json') -Encoding utf8
if(!(Select-String -LiteralPath (Join-Path $Root 'ui-results.log') -Pattern '^RESULT PASS$' -Quiet)){throw 'Gallery UI stress failed.'}
Write-Output "GALLERY_UI_PASS peak_working_set_bytes=$peak max_sampled_private_bytes=$private"
