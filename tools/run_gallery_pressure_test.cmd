@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
if not defined STOUTWALL_OUT set "STOUTWALL_OUT=%ROOT%\build\win32"
if not defined STOUTWALL_OBJ set "STOUTWALL_OBJ=%ROOT%\build\obj"
if not defined STOUTWALL_VSBUILD set "STOUTWALL_VSBUILD=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
call "%STOUTWALL_VSBUILD%" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DSTOUTWALL_STATIC_LINK /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /I"%ROOT%\src" /Fo"%STOUTWALL_OBJ%\gallery-pressure-test.obj" "%ROOT%\tools\gallery_pressure_test.cpp" "%STOUTWALL_OBJ%\library.lib" /Fe"%STOUTWALL_OUT%\gallery-pressure-test.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 windowscodecs.lib ole32.lib user32.lib
if errorlevel 1 exit /b 3
set "SCRATCH=%ROOT%\build\tests\gallery-pressure-%RANDOM%-%RANDOM%"
set "FIXTURE=%ROOT%\build\tests\isolated-current-20261121-01\Gallery"
"%STOUTWALL_OUT%\gallery-pressure-test.exe" "%STOUTWALL_OUT%" "D:\Stoutwallgallery" "%FIXTURE%" "%SCRATCH%"
exit /b %ERRORLEVEL%
