@echo off
setlocal
cd /d "%~dp0..\.." || exit /b 1
if not defined TOYLIBGAME_VCPKG_ROOT set "TOYLIBGAME_VCPKG_ROOT=%VCPKG_ROOT%"
if not defined TOYLIBGAME_VCPKG_ROOT set "TOYLIBGAME_VCPKG_ROOT=%USERPROFILE%\vcpkg"
if not exist "%TOYLIBGAME_VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake" (
    echo Set TOYLIBGAME_VCPKG_ROOT to your vcpkg directory. 1>&2
    exit /b 1
)

set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%vswhere%" goto missingVS
set "vsroot="
for /f "usebackq delims=" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath`) do set "vsroot=%%i"
if not defined vsroot goto missingVS
call "%vsroot%\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 || exit /b 1
set "tools=%vsroot%\Common7\IDE\CommonExtensions\Microsoft\CMake"
set "PATH=%tools%\CMake\bin;%tools%\Ninja;%PATH%"

if /i "%~1"=="clean" goto clean
rem Ninja must read localized MSVC /showIncludes in the encoding used by CMake.
for /f "tokens=2 delims=:" %%i in ('chcp') do set "originalCP=%%i"
if not defined originalCP exit /b 1
chcp 65001 >nul || exit /b 1
call :build "%~1"
set "result=%errorlevel%"
chcp %originalCP% >nul
exit /b %result%

:build
if /i "%~1"=="configure" goto configure
if not exist "build\ninja\build.ninja" (
    cmake --preset windows || exit /b 1
)
set "preset=%~1"
if not defined preset set "preset=debug-run"
cmake --build --preset "windows-%preset%"
exit /b %errorlevel%

:configure
cmake --preset windows
exit /b %errorlevel%

:clean
cmake -E rm -rf build/ninja
exit /b %errorlevel%

:missingVS
echo Install MSVC x64 and C++ CMake tools for Windows in Visual Studio Installer. 1>&2
exit /b 1
