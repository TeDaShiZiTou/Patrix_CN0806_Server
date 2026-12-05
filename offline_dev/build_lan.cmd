@echo off
setlocal
cd /d "%~dp0.."
call offline_dev\tools\patrix_build_env.cmd
if errorlevel 1 exit /b 1
if not exist build\obj mkdir build\obj
if not exist build\bin mkdir build\bin
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS offline_dev\lan\server.cpp /Fo:build\obj\lan_server.obj /Fe:build\bin\PatrixLanServer.exe /link ws2_32.lib
exit /b %errorlevel%
