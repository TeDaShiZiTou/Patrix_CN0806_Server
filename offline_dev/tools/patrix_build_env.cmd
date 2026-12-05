@echo off
if defined VSCMD_ARG_TGT_ARCH if /I not "%VSCMD_ARG_TGT_ARCH%"=="x86" (echo Use an x86 Developer Command Prompt. 1>&2& exit /b 1)
where cl.exe >nul 2>nul
if not errorlevel 1 goto sdk
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (echo Install Visual Studio 2022 C++ Build Tools and Windows SDK. 1>&2& exit /b 1)
set "PATRIX_VS_ROOT="
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "PATRIX_VS_ROOT=%%I"
if not defined PATRIX_VS_ROOT (echo Visual C++ tools not found. 1>&2& exit /b 1)
call "%PATRIX_VS_ROOT%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
:sdk
rem The SDK is installed even when VS cannot resolve its registered root.
if defined WindowsSdkDir if exist "%WindowsSdkDir%Include\%WindowsSDKVersion%um\Windows.h" exit /b 0
set "PATRIX_SDK_ROOT=%ProgramFiles(x86)%\Windows Kits\10"
set "PATRIX_SDK_VERSION="
for /f "delims=" %%V in ('dir /b /ad /o-n "%PATRIX_SDK_ROOT%\Include"') do if not defined PATRIX_SDK_VERSION if exist "%PATRIX_SDK_ROOT%\Include\%%V\um\Windows.h" if exist "%PATRIX_SDK_ROOT%\Lib\%%V\um\x86\user32.lib" set "PATRIX_SDK_VERSION=%%V"
if not defined PATRIX_SDK_VERSION exit /b 1
set "WindowsSdkDir=%PATRIX_SDK_ROOT%\"
set "WindowsSDKVersion=%PATRIX_SDK_VERSION%\"
set "INCLUDE=%INCLUDE%;%PATRIX_SDK_ROOT%\Include\%PATRIX_SDK_VERSION%\ucrt;%PATRIX_SDK_ROOT%\Include\%PATRIX_SDK_VERSION%\shared;%PATRIX_SDK_ROOT%\Include\%PATRIX_SDK_VERSION%\um;%PATRIX_SDK_ROOT%\Include\%PATRIX_SDK_VERSION%\winrt"
set "LIB=%LIB%;%PATRIX_SDK_ROOT%\Lib\%PATRIX_SDK_VERSION%\ucrt\x86;%PATRIX_SDK_ROOT%\Lib\%PATRIX_SDK_VERSION%\um\x86"
set "PATH=%PATRIX_SDK_ROOT%\bin\%PATRIX_SDK_VERSION%\x86;%PATH%"
exit /b 0
