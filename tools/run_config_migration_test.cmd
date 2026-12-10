@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
set "OBJ=%ROOT%\build\config-migration-test"
if not exist "%OBJ%" mkdir "%OBJ%"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
set "COMMON=/nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /Gy /Gw /DSTOUTWALL_STATIC_LINK /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DWINVER=0x0601"
cl %COMMON% /Fo"%OBJ%\Platform.obj" /c "%ROOT%\src\Platform.cpp"
if errorlevel 1 exit /b 3
cl %COMMON% /DNOMINMAX /Fo"%OBJ%\UiSupport.obj" /c "%ROOT%\src\ui\UiSupport.cpp"
if errorlevel 1 exit /b 4
cl %COMMON% /DNOMINMAX /Fo"%OBJ%\ProductOptions.obj" /c "%ROOT%\src\ui\ProductOptions.cpp"
if errorlevel 1 exit /b 5
if "%~1"=="--compile-only" exit /b 0
cl %COMMON% /DNOMINMAX /Fo"%OBJ%\ConfigMigrationTest.obj" /c "%ROOT%\tools\config_migration_test.cpp"
if errorlevel 1 exit /b 6
link /nologo /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 /OPT:REF /OUT:"%OBJ%\config-migration-test.exe" "%OBJ%\ConfigMigrationTest.obj" "%OBJ%\Platform.obj" "%OBJ%\UiSupport.obj" "%OBJ%\ProductOptions.obj" shell32.lib ole32.lib user32.lib crypt32.lib
if errorlevel 1 exit /b 7
"%OBJ%\config-migration-test.exe"
exit /b %ERRORLEVEL%
