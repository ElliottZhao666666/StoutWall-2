param([Parameter(Mandatory=$true)][string]$Runtime,[Parameter(Mandatory=$true)][string]$Fixture,[Parameter(Mandatory=$true)][string]$Root)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Root){throw 'Native UI root must be new.'}
$Root=[IO.Path]::GetFullPath($Root)
New-Item -ItemType Directory -Path $Root | Out-Null
foreach($name in @('Gallery','7-days','ImageCache')){Copy-Item -LiteralPath (Join-Path $Fixture $name) -Destination (Join-Path $Root $name) -Recurse}
$gallery=Join-Path $Root 'Gallery'
$manifest=Get-Content -LiteralPath (Join-Path $Root '7-days/wallpapers.json') -Raw | ConvertFrom-Json
$latest=$manifest.images[0].enddate
@"
[General]
Mode=4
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
NativeSlideshow=0
"@ | Set-Content -LiteralPath (Join-Path $Root 'StoutWall.cfg') -Encoding utf8
@'
[Appearance]
Mode=1
SystemAccent=0
[First]
StartupShown=1
CloseShown=1
'@ | Set-Content -LiteralPath (Join-Path $Root 'Interface.ini') -Encoding utf8
@'
ready
page 0
wait 2
checkrandom 0
capture main shuffle-off-home
click main 26
ready
wait 2
checkrandom 1
capture main shuffle-on-home
click main 26
ready
wait 2
checkrandom 0
page 1
wait 2
tap main 115
ready
page 0
wait 2
checkrandom 1
click main 26
ready
wait 2
checkrandom 0
workbench
wait 2
theme
wait 2
click modal 10
wait 2
checkthemerange menu
capture popup theme-eight-range-options
key popup down
key popup down
key popup enter
wait 2
checkthemerange selected
capture modal theme-eight-range-light
appearance 2
wait 2
capture modal theme-eight-range-dark
click modal 1
wait 2
close workbench
restore
appearance 1
page 1
wait 2
scroll main 1400 400
wait 12
nativefixture unavailable
wait 2
checknative unavailable
capture main native-unavailable-light
nativefixture playing
page 1
wait 2
checknative controls
capture main native-playing-controls-light
scroll main 1400 400
wait 12
checknative available
capture main native-description-light
appearance 2
wait 3
capture main native-description-dark
nativefixture paused
wait 2
capture main native-paused-dark
nativefixture external
wait 2
capture main native-external-dark
dpi main 144
wait 3
capture main native-description-150pct
dpi main system
wait 3
nativefixture restore
page 1
wait 2
checknative restored
capture main native-restored-controls
exit
'@ | Set-Content -LiteralPath (Join-Path $Root 'ui-scenario.txt') -Encoding utf8
$exe=Join-Path $Runtime 'StoutWall.exe'
$process=Start-Process -FilePath $exe -ArgumentList @('--ui-test','--data-root',('"'+$Root+'"')) -WorkingDirectory $Runtime -WindowStyle Hidden -PassThru
if(!$process.WaitForExit(120000)){Stop-Process -Id $process.Id;throw 'Native UI test timed out.'}
$log=Get-Content -LiteralPath (Join-Path $Root 'ui-results.log')
$log | Write-Output
if($process.ExitCode -ne 0 -or @($log | Where-Object {$_ -like 'FAIL *'}).Count){throw 'Native UI assertions failed.'}
[pscustomobject]@{exit_code=$process.ExitCode;passed=@($log|Where-Object {$_ -like 'PASS *'}).Count;screenshots=@(Get-ChildItem -LiteralPath (Join-Path $Root 'screenshots') -Filter '*.png').Count;root=$Root} | ConvertTo-Json -Compress
