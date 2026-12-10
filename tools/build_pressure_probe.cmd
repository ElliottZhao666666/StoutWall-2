@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /DSTOUTWALL_STATIC_LINK /I"%~2\..\include" /I"%~dp0..\src" /Fo"%~2\pressure.obj" "%~dp0library_pressure_probe.cpp" "%~2\ProductBackend.obj" "%~2\TaskRunner.obj" "%~2\stoutwall-ui.lib" "%~2\network.lib" "%~2\platform.lib" "%~2\library.lib" /Fe"%~1\pressure-probe.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 d2d1.lib dwrite.lib windowscodecs.lib shell32.lib ole32.lib user32.lib gdi32.lib advapi32.lib winhttp.lib
exit /b %ERRORLEVEL%
