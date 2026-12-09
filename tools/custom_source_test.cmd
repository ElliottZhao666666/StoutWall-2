@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
set "OUT=%ROOT%\build\tests\custom-source-20261209"
rem Default and --metadata-file FILE are offline except a loopback stalled proxy.
rem --live-metadata runs only one production GET to the custom metadata endpoint.
rem --live additionally downloads Bing/custom image URLs; opt in explicitly.
if not defined STOUTWALL_VSBUILD set "STOUTWALL_VSBUILD=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
call "%STOUTWALL_VSBUILD%" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
if not exist "%OUT%" mkdir "%OUT%"
set "COMMON=/nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DSTOUTWALL_STATIC_LINK /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /Brepro"
cl %COMMON% /c "%ROOT%\src\Network.cpp" /Fo"%OUT%\Network.obj"
if errorlevel 1 exit /b 3
cl %COMMON% "%ROOT%\tools\custom_source_test.cpp" /Fo"%OUT%\custom_source_test.obj" /Fe"%OUT%\custom_source_test.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 winhttp.lib ws2_32.lib
if errorlevel 1 exit /b 4
"%OUT%\custom_source_test.exe" "%OUT%" %*
exit /b %ERRORLEVEL%
