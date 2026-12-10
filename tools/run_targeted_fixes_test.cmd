@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
set "OBJ=%STOUTWALL_OBJ%"
set "OUT=%STOUTWALL_OUT%"
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DSTOUTWALL_STATIC_LINK /I"%~dp0..\src" /Fo"%OBJ%\targeted-fixes-test.obj" "%~dp0targeted_fixes_test.cpp" "%OBJ%\ProductBackend.obj" "%OBJ%\stoutwall-ui.lib" "%OBJ%\platform.lib" "%OBJ%\library.lib" "%OBJ%\network.lib" /Fe"%OUT%\targeted-fixes-test.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 /OPT:REF /OPT:ICF windowscodecs.lib ole32.lib user32.lib shell32.lib advapi32.lib d2d1.lib dwrite.lib gdi32.lib winhttp.lib comctl32.lib
if errorlevel 1 exit /b 3
"%OUT%\targeted-fixes-test.exe" "%OUT%" "%~dp0..\build\tests\isolated-current-20261121-01\Gallery" "%~dp0..\build\fixes-20261209\targeted-%RANDOM%"
exit /b %ERRORLEVEL%
