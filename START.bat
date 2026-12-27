@echo off
rem ===========================================================================
rem  RedHeadSound - one click build and run (Visual Studio 2022, MSVC)
rem  Double click this file if you want to build the exe with your own
rem  Visual Studio compiler and start the app immediately.
rem ===========================================================================
setlocal
cd /d "%~dp0"

echo.
echo  RedHeadSound - building with Visual Studio (MSVC)...
echo.

set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if defined VSINSTALL if exist "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat"

if not defined VCVARS for %%p in (
  "%ProgramFiles%\Microsoft Visual Studio\2022\Community"
  "%ProgramFiles%\Microsoft Visual Studio\2022\Professional"
  "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise"
  "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools"
) do if exist "%%~p\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%~p\VC\Auxiliary\Build\vcvars64.bat"

if not defined VCVARS goto no_vs

call "%VCVARS%" >nul
if errorlevel 1 goto no_vs

cl /nologo /std:c++17 /utf-8 /EHsc /W4 /O2 /Fe:RedHeadSound.exe main.cpp Core.cpp Account.cpp Catalog.cpp Payment.cpp Top250.cpp Admin.cpp
if errorlevel 1 goto build_failed

del /q *.obj >nul 2>&1
echo.
echo  Build OK. Starting the application...
echo.
RedHeadSound.exe
goto end

:no_vs
echo  Visual Studio 2022 with C++ tools was not found on this PC.
echo  No problem: the ready-to-run RedHeadSound.exe is already in this folder -
echo  just double click it. (You can also open RedHeadSound.sln in any IDE.)
echo.
pause
goto end

:build_failed
echo.
echo  Build failed. Please use the ready RedHeadSound.exe from this folder,
echo  or open RedHeadSound.sln in Visual Studio 2022 and press Ctrl+Shift+B.
echo.
pause

:end
endlocal
