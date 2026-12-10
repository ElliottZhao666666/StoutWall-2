@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
if not defined STOUTWALL_OBJ set "STOUTWALL_OBJ=%ROOT%\build\obj"
if not defined STOUTWALL_TEST_ROOT set "STOUTWALL_TEST_ROOT=%ROOT%\build\tests\seven-days-live-%RANDOM%"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /Fo"%STOUTWALL_OBJ%\SevenDaysLiveSmoke.obj" "%ROOT%\tools\seven_days_live_smoke.cpp" "%STOUTWALL_OBJ%\network.lib" /Fe"%STOUTWALL_OBJ%\seven-days-live-smoke.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 shell32.lib ole32.lib user32.lib advapi32.lib windowscodecs.lib winhttp.lib
if errorlevel 1 exit /b 3
"%STOUTWALL_OBJ%\seven-days-live-smoke.exe" "%STOUTWALL_TEST_ROOT%"
exit /b %ERRORLEVEL%
