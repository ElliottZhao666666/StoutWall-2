param([string]$Runtime="",[string]$Root="",[switch]$Wait)
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot -Parent
if(!$Runtime){$Runtime=Join-Path $project 'build/ui-redesign/bin'}
if(!$Root){$Root=Join-Path $project ('build/tests/ui-redesign-'+[guid]::NewGuid().ToString('N'))}
if(Test-Path -LiteralPath $Root){throw 'The acceptance data root must be new.'}
$Root=[IO.Path]::GetFullPath($Root)
$gallery=Join-Path $Root 'Gallery'
New-Item -ItemType Directory -Path $gallery -Force | Out-Null
Copy-Item -Path (Join-Path $project 'build/tests/isolated-current-20261121-01/Gallery/*') -Destination $gallery
@"
[General]
Mode=2
ChangeFreq=3
ChangeRandom=1
AutoSave=0
First=0
source=2
[Gallery]
dir=$gallery
pause=1
[CurrentWall]
size=0
"@ | Set-Content -LiteralPath (Join-Path $Root 'StoutWall.cfg') -Encoding utf8
@'
ready
wait 3
firststart
wait 2
capture modal first-run
click modal 1
ready
firstclose
wait 2
capture modal first-close
click modal 1
restore
pausetoggle
ready
check paused 0
pausetoggle
ready
check paused 1
appearance 2
page 0
wait 3
capture main home-dark
check mode 2
check paused 1
appearance 1
wait 2
capture main home-light
accent default
appearance 2
wait 2
capture main home-sage
accent system
appearance 1
page 1
wait 2
tap main 110
wait 2
checkrefine sourceoptions
capture popup source-options
key popup down
key popup down
key popup enter
ready
checkrefine customsource
capture main settings-top
scroll main 254 400
wait 8
capture main settings-bottom
tooltip path full-path-tooltip
dismisspopups
page 2
wait 2
capture main about
dpi main 120
wait 2
capture main main-dpi-125
dpi main 144
wait 2
capture main main-dpi-150
dpi main 192
wait 2
capture main main-dpi-200
recover main
dpi main system
page 0
appearance 2
wait 2
modepopup
wait 2
capture popup mode-menu
outsidepopup
modepopup
key popup escape
check nopopup 0
tooltip
wait 1
capture popup tooltip
dismisspopups
favoritecancel
wait 2
check modalcancel 0
capture modal unimported-favorite
click modal 1
wait 2
workbench
wait 14
capture workbench workbench-dark
check cache 0
check nochildren 0
scroll workbench 600 500
wait 12
capture workbench workbench-scroll
check cache 0
appearance 1
wait 3
capture workbench workbench-light
click workbench 36
wait 2
capture popup image-export-menu
key popup escape
tray
wait 2
capture popup tray-menu
outsidepopup
trayhidden
wait 2
capture popup tray-hidden-menu
outsidepopup
restore
dpi workbench 144
wait 5
capture workbench workbench-dpi-150
recover workbench
dpi workbench system
wait 5
delete
wait 2
check modalcancel 0
capture modal delete-step1
click modal 2
wait 2
check modalcancel 0
capture modal delete-step2
click modal 1
wait 2
theme
wait 2
capture modal theme-modern
check edits 2
click modal 15
checkrefine colors
wait 1
capture popup theme-colors-top
key popup down
key popup down
key popup down
key popup down
key popup down
key popup down
key popup down
key popup down
key popup down
key popup down
key popup down
key popup down
wait 1
capture popup theme-colors-scrolled
key popup escape
click modal 101
check editfocus 0
setedit modal 101 中文主题验收
click modal 11
key popup down
key popup enter
wait 2
capture modal theme-compatible
click modal 11
key popup up
key popup enter
appearance 2
wait 2
capture modal theme-dark
dpi modal 144
wait 2
capture modal theme-dpi-150
dpi modal system
appearance 1
click modal 16
wait 1
click modal 16
click modal 2
ready
wait 2
capture modal theme-result
click modal 1
wait 3
location
wait 2
checkrefine libraryform
capture modal gallery-location
click modal 202
wait 2
checkrefine librarymigration
capture modal gallery-migration
click modal 201
wait 2
checkrefine libraryform
check edits 1
click modal 1
ios
wait 2
capture modal ios-shortcuts
click modal 1
viewer workbench
wait 2
capture viewer viewer-controls
recover viewer
wait 10
capture viewer viewer-immersive
close viewer
clear
wait 2
capture modal clear-step1
click modal 2
wait 2
capture modal clear-step2
click modal 2
ready
click workbench 21
ready
wait 3
capture workbench empty-favorites
check favoritecount 0
check favoritefilterempty 0
emptyattempt
wait 2
capture modal empty-mode-notice
click modal 1
check mode 2
info
wait 2
capture modal offline-notice
click modal 1
check nochildren 0
wait 3
exit
'@ | Set-Content -LiteralPath (Join-Path $Root 'ui-scenario.txt') -Encoding utf8NoBOM
$process=Start-Process -FilePath (Join-Path $Runtime 'StoutWall.exe') -ArgumentList @('--ui-test','--data-root',('"'+$Root+'"')) -PassThru
Write-Output "UI_ACCEPTANCE_ROOT=$Root"
Write-Output "UI_ACCEPTANCE_PID=$($process.Id)"
if($Wait){
    if(!$process.WaitForExit(300000)){throw 'UI acceptance exceeded five minutes.'}
    Write-Output "UI_ACCEPTANCE_EXIT=$($process.ExitCode)"
    $results=Join-Path $Root 'ui-results.log'
    if($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $results) -or ([IO.File]::ReadAllBytes($results)).Contains([byte]0) -or (Select-String -LiteralPath $results -Pattern '^FAIL ' -Quiet) -or !(Select-String -LiteralPath $results -Pattern '^RESULT PASS$' -Quiet)){
        throw 'UI acceptance did not report RESULT PASS.'
    }
}
