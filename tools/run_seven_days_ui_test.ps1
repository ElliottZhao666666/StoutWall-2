param([Parameter(Mandatory=$true)][string]$Runtime,[Parameter(Mandatory=$true)][string]$Fixture,[Parameter(Mandatory=$true)][string]$Root)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Root){throw 'The seven-day UI root must be new.'}
$Root=[IO.Path]::GetFullPath($Root)
New-Item -ItemType Directory -Path $Root | Out-Null
foreach($name in @('Gallery','7-days','ImageCache')){Copy-Item -LiteralPath (Join-Path $Fixture $name) -Destination (Join-Path $Root $name) -Recurse}
$gallery=Join-Path $Root 'Gallery'
$manifest=Get-Content -LiteralPath (Join-Path $Root '7-days/wallpapers.json') -Raw | ConvertFrom-Json
$latest=$manifest.images[0].enddate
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
[SevenDays]
LatestEnddate=$latest
"@ | Set-Content -LiteralPath (Join-Path $Root 'StoutWall.cfg') -Encoding utf8
@'
[Appearance]
Mode=2
SystemAccent=0
[Gallery]
PreviewSize=0
[First]
StartupShown=1
CloseShown=1
'@ | Set-Content -LiteralPath (Join-Path $Root 'Interface.ini') -Encoding utf8
@'
ready
page 0
modepopup
wait 2
checkseven menuenabled
capture popup seven-mode-menu
dismisspopups
workbench
wait 2
click workbench 25
ready
wait 6
checkseven records
checkseven actions
capture workbench seven-workbench-dark
appearance 1
wait 2
capture workbench seven-workbench-light
appearance 2
sevenapplycancel
wait 2
check modalcancel 0
capture modal seven-apply-confirm-cancel
click modal 1
ready
sevenfavoritecancel
wait 2
check modalcancel 0
capture modal seven-favorite-confirm-cancel
click modal 1
ready
click workbench 32
wait 2
capture modal seven-apply-confirm-accept
click modal 2
ready
checkseven selectedapplied
sevenretry
wait 3
capture workbench seven-current-desktop
page 0
wait 2
capture main seven-mode-home
tray
wait 2
capture popup seven-tray
openchild 7
wait 2
checkseven menuenabled
capture popup seven-tray-modes
dismisspopups
source 3
ready
wait 3
checkseven fallback
checkseven disabled
capture workbench custom-source-workbench
modepopup
wait 2
checkseven menudisabled
capture popup custom-source-mode-disabled
dismisspopups
mode 4
check mode 1
page 1
scroll main 10000 300
wait 6
checkseven settingsdisabled
capture main custom-source-settings
exit
'@ | Set-Content -LiteralPath (Join-Path $Root 'ui-scenario.txt') -Encoding utf8NoBOM
$process=Start-Process -FilePath (Join-Path $Runtime 'StoutWall.exe') -ArgumentList @('--ui-test','--data-root',('"'+$Root+'"')) -PassThru -WindowStyle Hidden
Write-Output "SEVEN_UI_ROOT=$Root"
Write-Output "SEVEN_UI_PID=$($process.Id)"
if(!$process.WaitForExit(180000)){throw 'Seven-day UI test exceeded three minutes.'}
$results=Join-Path $Root 'ui-results.log'
if($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $results) -or (Select-String -LiteralPath $results -Pattern '^FAIL ' -Quiet) -or !(Select-String -LiteralPath $results -Pattern '^RESULT PASS$' -Quiet)){throw 'Seven-day UI test did not report RESULT PASS.'}
Get-Content -LiteralPath $results
