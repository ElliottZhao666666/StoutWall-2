@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
set "OUT=%~dp0..\build\fixes-20261209"
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DSTOUTWALL_STATIC_LINK /I"%~dp0..\src" /Fo"%OUT%\repair-library.obj" /c "%~dp0..\src\Library.cpp"
if errorlevel 1 exit /b 3
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DSTOUTWALL_STATIC_LINK /I"%~dp0..\src" /Fo"%OUT%\repair-probe.obj" "%~dp0repair_gallery_probe.cpp" "%OUT%\repair-library.obj" /Fe"%OUT%\repair-probe.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 /OPT:REF /OPT:ICF windowscodecs.lib ole32.lib user32.lib
exit /b %ERRORLEVEL%
