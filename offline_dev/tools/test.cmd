@echo off
setlocal
cd /d "%~dp0../.."
call offline_dev\tools\patrix_build_env.cmd
if errorlevel 1 exit /b 1
if not exist build\tests mkdir build\tests
echo [TEST] bots
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\tools\pve_pvp_bots_unit_test.cpp /Fo:build\tests\bots.obj /Fe:build\tests\bots.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\bots.exe
if errorlevel 1 exit /b 1
echo [TEST] hud-melee
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\tools\hud_melee_unit_test.cpp /Fo:build\tests\hud-melee.obj /Fe:build\tests\hud-melee.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\hud-melee.exe
if errorlevel 1 exit /b 1
echo [TEST] cooperative
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\src\cooperative_pve_test.cpp /Fo:build\tests\cooperative.obj /Fe:build\tests\cooperative.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\cooperative.exe
if errorlevel 1 exit /b 1
echo [TEST] bot-fire
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\tools\pve_bot_fire_test.cpp /Fo:build\tests\bot-fire.obj /Fe:build\tests\bot-fire.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\bot-fire.exe
if errorlevel 1 exit /b 1
echo [TEST] spread
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\src\solo_spread_test.cpp /Fo:build\tests\spread.obj /Fe:build\tests\spread.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\spread.exe
if errorlevel 1 exit /b 1
echo [TEST] dx9
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\tools\dx9_unit_test.cpp /Fo:build\tests\dx9.obj /Fe:build\tests\dx9.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\dx9.exe
if errorlevel 1 exit /b 1
echo [TEST] frame-pacing
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\src\frame_pacing_test.cpp /Fo:build\tests\frame-pacing.obj /Fe:build\tests\frame-pacing.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\frame-pacing.exe
if errorlevel 1 exit /b 1
echo [TEST] startup-exit
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\tools\startup_exit_lifecycle_unit_test.cpp /Fo:build\tests\startup-exit.obj /Fe:build\tests\startup-exit.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\startup-exit.exe
if errorlevel 1 exit /b 1
echo [TEST] repair
cl /nologo /std:c++17 /W4 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Ioffline_dev\src offline_dev\src\repair_checks.cpp /Fo:build\tests\repair.obj /Fe:build\tests\repair.exe /link user32.lib ws2_32.lib bcrypt.lib winmm.lib
if errorlevel 1 exit /b 1
build\tests\repair.exe
if errorlevel 1 exit /b 1
echo All 9 C++ test suites passed.
exit /b 0
