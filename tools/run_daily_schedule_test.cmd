@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
if not defined STOUTWALL_OBJ set "STOUTWALL_OBJ=%ROOT%\build\daily-schedule-test"
if not exist "%STOUTWALL_OBJ%" mkdir "%STOUTWALL_OBJ%"
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /Fo"%STOUTWALL_OBJ%\DailyScheduleTest.obj" /Fe"%STOUTWALL_OBJ%\daily-schedule-test.exe" "%ROOT%\tools\daily_schedule_test.cpp"
if errorlevel 1 exit /b 3
"%STOUTWALL_OBJ%\daily-schedule-test.exe"
exit /b %ERRORLEVEL%
