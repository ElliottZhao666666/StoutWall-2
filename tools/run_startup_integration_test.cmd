@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
if not defined STOUTWALL_OUT set "STOUTWALL_OUT=%ROOT%\build\win32"
if not defined STOUTWALL_OBJ set "STOUTWALL_OBJ=%ROOT%\build\obj"
if not defined STOUTWALL_VSBUILD set "STOUTWALL_VSBUILD=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
call "%STOUTWALL_VSBUILD%" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /I"%ROOT%\src" /Fo"%STOUTWALL_OBJ%\startup-test.obj" "%ROOT%\tools\startup_integration_test.cpp" "%STOUTWALL_OBJ%\platform.lib" /Fe"%STOUTWALL_OUT%\startup-integration-test.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 shell32.lib user32.lib advapi32.lib
if errorlevel 1 exit /b 3
"%STOUTWALL_OUT%\startup-integration-test.exe" "%STOUTWALL_OUT%\StoutWall.exe" "%ROOT%\build\tests\startup-%RANDOM%"
exit /b %ERRORLEVEL%
