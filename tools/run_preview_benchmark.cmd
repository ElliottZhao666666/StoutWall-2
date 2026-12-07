@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
set "SOURCE=%ROOT%\src"
if not defined STOUTWALL_VSBUILD set "STOUTWALL_VSBUILD=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
if not defined STOUTWALL_SDK set "STOUTWALL_SDK=10.0.26100.0"
if not defined STOUTWALL_MSVC_VERSION set "STOUTWALL_MSVC_VERSION=14.44"
if not exist "%STOUTWALL_VSBUILD%" (echo Set STOUTWALL_VSBUILD to an installed vcvarsall.bat.& exit /b 2)
call "%STOUTWALL_VSBUILD%" x86 %STOUTWALL_SDK% -vcvars_ver=%STOUTWALL_MSVC_VERSION% >nul
if errorlevel 1 exit /b 2
if not defined STOUTWALL_OUT set "STOUTWALL_OUT=%ROOT%\build\win32"
if not defined STOUTWALL_OBJ set "STOUTWALL_OBJ=%ROOT%\build\obj"
set "OUT=%STOUTWALL_OUT%\preview-benchmark-current.exe"
set "OBJ=%STOUTWALL_OBJ%\preview-current"
if not exist "%OBJ%" mkdir "%OBJ%"
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DSTOUTWALL_STATIC_LINK /I"%SOURCE%" /Fo"%OBJ%\\" "%ROOT%\tools\preview_benchmark.cpp" "%STOUTWALL_OBJ%\ProductBackend.obj" "%STOUTWALL_OBJ%\TaskRunner.obj" "%STOUTWALL_OBJ%\stoutwall-ui.lib" "%STOUTWALL_OBJ%\network.lib" "%STOUTWALL_OBJ%\platform.lib" "%STOUTWALL_OBJ%\library.lib" /Fe"%OUT%" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 comctl32.lib d2d1.lib dwrite.lib windowscodecs.lib shell32.lib ole32.lib user32.lib gdi32.lib advapi32.lib winhttp.lib
if errorlevel 1 exit /b 3
"%OUT%" "%STOUTWALL_OUT%" "%ROOT%\build\tests\isolated-current-20261121-01\Gallery" "%ROOT%\build\tests\preview-current-%RANDOM%"
exit /b %ERRORLEVEL%
