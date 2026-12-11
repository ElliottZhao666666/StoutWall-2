param([Parameter(Mandatory=$true)][string]$Runtime,[Parameter(Mandatory=$true)][string]$Fixture,[Parameter(Mandatory=$true)][string]$Root)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $Root){throw 'Native UI root must be new.'}
$Root=[IO.Path]::GetFullPath($Root)
New-Item -ItemType Directory -Path $Root | Out-Null
foreach($name in @('Gallery','7-days','ImageCache')){Copy-Item -LiteralPath (Join-Path $Fixture $name) -Destination (Join-Path $Root $name) -Recurse}
$gallery=Join-Path $Root 'Gallery'
$manifest=Get-Content -LiteralPath (Join-Path $Root '7-days/wallpapers.json') -Raw | ConvertFrom-Json
if($manifest.schema -ne 1 -or $manifest.source -notin @(1,2) -or $manifest.size -lt 0 -or $manifest.size -gt 4 -or $manifest.images.Count -ne 8){throw 'The UI fixture must contain eight official, same-size wallpaper records.'}
for($index=0;$index -lt 8;$index++){
    $image=$manifest.images[$index]
    $date=[datetime]::ParseExact($image.enddate,'yyyyMMdd',[Globalization.CultureInfo]::InvariantCulture)
    if($index -gt 0){$previous=[datetime]::ParseExact($manifest.images[$index-1].enddate,'yyyyMMdd',[Globalization.CultureInfo]::InvariantCulture);if($previous.AddDays(-1) -ne $date){throw 'The UI fixture wallpaper dates are not consecutive.'}}
    $imagePath=Join-Path (Join-Path $Root '7-days') $image.file
    if(!(Test-Path -LiteralPath $imagePath -PathType Leaf) -or (Get-Item -LiteralPath $imagePath).Length -le 0){throw 'A manifest wallpaper is missing or empty: ' + $image.file}
}
if(!(Test-Path -LiteralPath (Join-Path $gallery 'Stout_WallGallery_Index.DDT') -PathType Leaf)){throw 'The isolated UI gallery fixture is incomplete.'}
$unexpected=Get-ChildItem -LiteralPath (Join-Path $Root '7-days') -Filter '*.jpg' -File | Where-Object { $_.Name -notin @($manifest.images | ForEach-Object { $_.file }) }
if($unexpected.Count){throw 'The UI fixture contains JPEG files outside its eight-image manifest.'}
Write-Output ('FIXTURE PASS: source={0}, size={1}, images={2}, dates={3}..{4}' -f $manifest.source,$manifest.size,$manifest.images.Count,$manifest.images[-1].enddate,$manifest.images[0].enddate)
$latest=$manifest.images[0].enddate
@"
[General]
Mode=4
ChangeFreq=3
ChangeRandom=0
AutoSave=0
First=0
source=$($manifest.source)
[Gallery]
dir=$gallery
pause=1
[CurrentWall]
size=$($manifest.size)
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
checksettings bottom-actions
nativefixture unavailable
wait 2
checknative unavailable
capture main native-unavailable-light
nativefixture playing
page 0
wait 2
checknative navigation
capture main native-playing-home
tray
checknative traynavigation
dismisspopups
page 1
wait 2
checknative controls
capture main native-playing-controls-light
scroll main 1400 400
wait 12
checknative available
checknative info
capture main native-description-light
appearance 2
wait 3
capture main native-description-dark
nativefixture paused
page 0
wait 2
checknative navigation
capture main native-paused-home
page 1
wait 2
capture main native-paused-dark
nativefixture external
page 0
wait 2
checknative navigation
page 1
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
