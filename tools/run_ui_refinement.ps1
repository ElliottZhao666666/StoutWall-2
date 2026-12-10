param([string]$Runtime="",[string]$Root="")
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot -Parent
if(!$Runtime){$Runtime=Join-Path $project 'build/ui-refinement-20261201/bin'}
if(!$Root){$Root=Join-Path $project ('build/tests/ui-refinement-'+[guid]::NewGuid().ToString('N'))}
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
appearance 1
mode 1
ready
wait 3
checkrefine dailybuttons
checkrefine play
capture main daily-home-light
tap main 28
wait 2
checkrefine modes
capture popup home-mode-menu
key popup escape
page 1
wait 2
hover main 103
wait 4
tooltiphit main 103
capture popup mode-info-tooltip
tap main 103
wait 2
check nopopup 0
capture modal mode-information
click modal 1
tap main 112
wait 2
checkrefine five
checkrefine menuwidth
capture popup five-desktop-sizes
key popup escape
appearance 2
page 1
wait 2
capture main settings-dark-top
hover main 103
wait 4
tooltiphit main 103
capture popup mode-info-tooltip-dark
dismisspopups
page 0
wait 2
capture main daily-home-dark
tray
wait 2
checkrefine traydaily
checkrefine trayheader
capture popup daily-tray-menu-dark
openchild 5
wait 2
checkrefine modes
capture popup tray-mode-submenu-dark
key popup left
wait 1
checkrefine traydaily
key popup right
wait 1
checkrefine modes
key popup left
wait 1
outsidepopup
traylong
wait 2
checkrefine traylong
capture popup tray-long-information-dark
key popup escape
appearance 1
traylong
wait 2
checkrefine traylong
capture popup tray-long-information-light
key popup escape
appearance 2
mode 2
ready
workbench
wait 12
checkrefine workbenchtask
tap workbench 10
wait 2
checkrefine five
capture popup five-preview-sizes
key popup escape
browsesize 4
ready
wait 12
checkrefine portrait
check cache 0
capture workbench portrait-preview-dark
viewer workbench
wait 2
capture viewer portrait-viewer
close viewer
appearance 1
wait 3
capture workbench portrait-preview-light
browsesize 2
ready
wait 8
theme
wait 2
tap modal 11
wait 2
checkrefine menuwidth
capture popup compact-theme-formats
key popup escape
tap modal 15
wait 2
checkrefine colors
capture popup legacy-theme-colors
key popup escape
tap modal 12
wait 2
checkrefine five
capture popup five-theme-sizes
key popup escape
capture modal theme-refined-light
appearance 2
wait 2
capture modal theme-refined-dark
click modal 1
tap workbench 11
ready
wait 8
check cache 0
capture workbench refreshed-workbench
checkrefine workbenchlayout
close workbench
page 1
appearance 1
wait 2
capture main settings-refined-light
scroll main 254 400
wait 8
capture main settings-refined-bottom
page 2
wait 2
capture main about-refined-light
appearance 2
wait 2
capture main about-refined-dark
exit
'@ | Set-Content -LiteralPath (Join-Path $Root 'ui-scenario.txt') -Encoding utf8NoBOM
$process=Start-Process -FilePath (Join-Path $Runtime 'StoutWall.exe') -ArgumentList @('--ui-test','--data-root',('"'+$Root+'"')) -PassThru
Write-Output "UI_REFINEMENT_ROOT=$Root"
Write-Output "UI_REFINEMENT_PID=$($process.Id)"
if(!$process.WaitForExit(240000)){throw 'UI refinement exceeded four minutes.'}
Write-Output "UI_REFINEMENT_EXIT=$($process.ExitCode)"
$results=Join-Path $Root 'ui-results.log'
$resultBytes=[IO.File]::ReadAllBytes($results)
if($process.ExitCode -ne 0 -or $resultBytes.Contains([byte]0) -or (Select-String -LiteralPath $results -Pattern '^FAIL ' -Quiet) -or !(Select-String -LiteralPath $results -Pattern '^RESULT PASS$' -Quiet)){throw 'UI refinement failed its exit, assertion, completion, or log integrity checks.'}
