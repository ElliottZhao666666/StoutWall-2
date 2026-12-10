@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
set "OUT=%ROOT%\build\gallery-diagnostic-20261209"
if not defined STOUTWALL_VSBUILD set "STOUTWALL_VSBUILD=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
call "%STOUTWALL_VSBUILD%" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
if not exist "%OUT%" mkdir "%OUT%"
if /i "%~1"=="tests" goto tests
set "SOURCE=%ROOT%\src\Library.cpp"
set "NAME=gallery-diagnostic"
if /i "%~1"=="optimized" set "NAME=gallery-diagnostic-optimized"
if /i "%~1"=="baseline" (
    set "SOURCE=%OUT%\baseline-Library.cpp"
    set "NAME=gallery-diagnostic-baseline"
)
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DSTOUTWALL_STATIC_LINK /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /I"%ROOT%\src" /Fo"%OUT%\%NAME%-library.obj" /c "%SOURCE%"
if errorlevel 1 exit /b 3
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DSTOUTWALL_STATIC_LINK /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /I"%ROOT%\src" /Fo"%OUT%\%NAME%.obj" "%ROOT%\tools\gallery_diagnostic_probe.cpp" "%OUT%\%NAME%-library.obj" /Fe"%OUT%\%NAME%.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 windowscodecs.lib ole32.lib user32.lib
exit /b %ERRORLEVEL%
:tests
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DSTOUTWALL_STATIC_LINK /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /I"%ROOT%/src" /Fo"%OUT%/gallery-diagnostic-tests.obj" "%ROOT%/tools/gallery_diagnostic_tests.cpp" /Fe"%OUT%/gallery-diagnostic-tests.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 windowscodecs.lib ole32.lib user32.lib
exit /b %ERRORLEVEL%
