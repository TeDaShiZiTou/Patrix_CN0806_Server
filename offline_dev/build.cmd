@echo off
setlocal
cd /d "%~dp0.."
call offline_dev\tools\patrix_build_env.cmd
if errorlevel 1 exit /b 1
if not exist build\obj mkdir build\obj
if not exist build\bin mkdir build\bin
call offline_dev\build_lan.cmd
if errorlevel 1 exit /b 1
rc /nologo /fo build\obj\reborn.res offline_dev\resources\reborn.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /LD offline_dev\src\native_backend.cpp build\obj\reborn.res /Fo:build\obj\native_backend.obj /Fe:build\bin\RebornNative.dll /link user32.lib /IMPLIB:build\obj\RebornNative.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS offline_dev\src\offline_host.cpp build\obj\reborn.res /Fo:build\obj\offline_host.obj /Fe:build\bin\PatrixReborn.exe /link /SUBSYSTEM:WINDOWS user32.lib ws2_32.lib shell32.lib bcrypt.lib
if errorlevel 1 exit /b 1
copy /y build\bin\PatrixReborn.exe build\bin\PatrixLauncher.exe >nul
exit /b %errorlevel%
