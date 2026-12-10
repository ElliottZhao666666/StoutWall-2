@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
if not defined STOUTWALL_VSBUILD set "STOUTWALL_VSBUILD=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
if not defined STOUTWALL_SDK set "STOUTWALL_SDK=10.0.26100.0"
if not defined STOUTWALL_MSVC_VERSION set "STOUTWALL_MSVC_VERSION=14.44"
set "ACCENT_ROOT=%ROOT%\build\tests\accent-theme-20261209-%RANDOM%-%RANDOM%"
if exist "%ACCENT_ROOT%" (echo Refusing to reuse test output.& exit /b 2)
mkdir "%ACCENT_ROOT%"
if errorlevel 1 exit /b 2
echo Isolated accent test root: %ACCENT_ROOT%
call "%STOUTWALL_VSBUILD%" x86 %STOUTWALL_SDK% -vcvars_ver=%STOUTWALL_MSVC_VERSION% >nul
if errorlevel 1 exit /b 3
set "ACCENT_FLAGS=/nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DNOMINMAX /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /DSTOUTWALL_STATIC_LINK"
rem Compile the actual painter too; do not link or launch the product or backend.
cl %ACCENT_FLAGS% /I"%ROOT%\src" /Fo"%ACCENT_ROOT%\UiPrimitives.obj" /c "%ROOT%\src\ui\UiPrimitives.cpp" >"%ACCENT_ROOT%\compile.log" 2>&1
if errorlevel 1 (type "%ACCENT_ROOT%\compile.log"& exit /b 4)
cl %ACCENT_FLAGS% /I"%ROOT%\src" /Fo"%ACCENT_ROOT%\\" "%ROOT%\tools\accent_theme_test.cpp" "%ROOT%\src\ui\UiTheme.cpp" /Fe"%ACCENT_ROOT%\accent-theme-test.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 advapi32.lib ole32.lib >>"%ACCENT_ROOT%\compile.log" 2>&1
if errorlevel 1 (type "%ACCENT_ROOT%\compile.log"& exit /b 5)
"%ACCENT_ROOT%\accent-theme-test.exe" "%ACCENT_ROOT%" >"%ACCENT_ROOT%\results.log" 2>&1
set "ACCENT_RESULT=%ERRORLEVEL%"
type "%ACCENT_ROOT%\results.log"
exit /b %ACCENT_RESULT%
