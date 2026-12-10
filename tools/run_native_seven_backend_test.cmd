@echo off
setlocal EnableExtensions
set "ROOT=%~dp0.."
if not defined STOUTWALL_OUT set "STOUTWALL_OUT=%ROOT%\build\native-seven-20261210\bin"
if not defined STOUTWALL_OBJ set "STOUTWALL_OBJ=%ROOT%\build\native-seven-20261210\obj"
if not defined STOUTWALL_TEST_ROOT set "STOUTWALL_TEST_ROOT=%ROOT%\build\tests\native-seven-%RANDOM%"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 10.0.26100.0 -vcvars_ver=14.44 >nul
if errorlevel 1 exit /b 2
cl /nologo /std:c++17 /EHsc /W4 /WX /utf-8 /MT /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0601 /Fo"%STOUTWALL_OBJ%\NativeSevenBackendTest.obj" "%ROOT%\tools\native_seven_backend_test.cpp" "%STOUTWALL_OBJ%\ProductBackend.obj" "%STOUTWALL_OBJ%\platform.lib" "%STOUTWALL_OBJ%\library.lib" /Fe"%STOUTWALL_OBJ%\native-seven-backend-test.exe" /link /MACHINE:X86 /SUBSYSTEM:CONSOLE,6.01 shell32.lib ole32.lib user32.lib advapi32.lib windowscodecs.lib winhttp.lib
if errorlevel 1 exit /b 3
"%STOUTWALL_OBJ%\native-seven-backend-test.exe" "%STOUTWALL_OUT%" "%ROOT%\build\tests\isolated-current-20261121-01\Gallery" "%STOUTWALL_TEST_ROOT%"
exit /b %ERRORLEVEL%
