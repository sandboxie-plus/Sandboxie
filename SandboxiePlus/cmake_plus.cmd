@echo off
setlocal

rem
rem Builds the Qt part of Sandboxie-Plus with CMake and Ninja, in place of qmake_plus.cmd
rem
rem   cmake_plus.cmd x64|ARM64 [build_qt6]
rem
rem The second argument is only handed on to Installer\buildVariables.cmd, if there is one.
rem
rem   SBIE_QT_DIR       the Qt to build with, default: ..\..\Qt\<qt6_version>\msvc2022_64
rem   SBIE_QT_HOST_DIR  for ARM64: the x64 Qt whose tools are run during the build
rem   SBIE_CMAKE_ARGS   anything more for cmake
rem
rem The programs land in Bin\<arch>\Release.
rem

if exist "%~dp0..\Installer\buildVariables.cmd" call "%~dp0..\Installer\buildVariables.cmd" %*
@echo off
if "%qt6_version%" == "" set "qt6_version=6.8.3"

set "build_arch=%~1"
set "vc_arch="
if /i "%~1" == "x64"   ( set "build_arch=x64"   & set "vc_arch=x64"         & set "qt_kit=msvc2022_64" )
if /i "%~1" == "ARM64" ( set "build_arch=ARM64" & set "vc_arch=amd64_arm64" & set "qt_kit=msvc2022_arm64" )
if "%vc_arch%" == "" (
  echo Usage: %~nx0 x64^|ARM64
  exit /b 1
)

for %%I in ("%~dp0..") do set "repo_root=%%~fI"
for %%I in ("%~dp0..\..\Qt\%qt6_version%") do set "qt_root=%%~fI"
if "%SBIE_QT_DIR%" == "" set "SBIE_QT_DIR=%qt_root%\%qt_kit%"
if "%SBIE_QT_HOST_DIR%" == "" set "SBIE_QT_HOST_DIR=%qt_root%\msvc2022_64"

if not exist "%SBIE_QT_DIR%\lib\cmake\Qt6\Qt6Config.cmake" (
  echo No Qt 6 found in "%SBIE_QT_DIR%", set SBIE_QT_DIR
  exit /b 1
)

rem The same toolset as in the Visual Studio projects, v143, also when a newer one is installed
set "vs_installer=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
set "PATH=%PATH%;%vs_installer%"
set "vs_path="
for /f "usebackq delims=" %%I in (`vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs_path=%%I"
if "%vs_path%" == "" (
  echo Visual Studio not found
  exit /b 1
)
call "%vs_path%\VC\Auxiliary\Build\vcvarsall.bat" %vc_arch% -vcvars_ver=14.44
@echo off
where cl >nul 2>nul
if errorlevel 1 (
  echo The v143 toolset ^(14.44^) for %build_arch% is not installed
  exit /b 1
)

set "vs_cmake=%vs_path%\Common7\IDE\CommonExtensions\Microsoft\CMake"
where cmake >nul 2>nul || set "PATH=%PATH%;%vs_cmake%\CMake\bin"
where ninja >nul 2>nul || set "PATH=%PATH%;%vs_cmake%\Ninja"

set "cross_args="
if "%build_arch%" == "ARM64" set cross_args=-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=ARM64 "-DQT_HOST_PATH=%SBIE_QT_HOST_DIR%"

set "build_dir=%~dp0Build_CMake_%build_arch%"

cmake -S "%repo_root%" -B "%build_dir%" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=%SBIE_QT_DIR%" %cross_args% %SBIE_CMAKE_ARGS%
if errorlevel 1 goto :error

cmake --build "%build_dir%"
if errorlevel 1 goto :error

for %%F in (CoreHelpers.dll GuiHelpers.dll qextwidgets.dll QBoxAPI.dll QSbieAPI.dll QtSingleApp.dll UGlobalHotkey.dll SandMan.exe SbieMcp.exe) do (
  if not exist "%~dp0Bin\%build_arch%\Release\%%F" (
    echo Missing: %%F
    goto :error
  )
)

exit /b 0

:error
echo Build failed
exit /b 1
