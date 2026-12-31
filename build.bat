@echo off
rem Builds bin\ColorLens.exe and bin\ColorLensCli.exe.
rem   build.bat [release^|debug]
rem VCVARS_ARGS, when set, is passed on to vcvars64.bat, for example to choose a toolset version.
setlocal
set "PRESET=%~1"
if "%PRESET%"=="" set "PRESET=release"

set "INSTALLER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
set "VS="
for /f "usebackq delims=" %%i in (`"%INSTALLER%\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS (
  echo Visual Studio with the C++ desktop tools was not found. 1>&2
  exit /b 1
)
set "PATH=%PATH%;%INSTALLER%"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" %VCVARS_ARGS% >nul || exit /b 1

pushd "%~dp0"
cmake --preset %PRESET% && cmake --build --preset %PRESET%
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
