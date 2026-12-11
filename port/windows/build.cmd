@echo off
rem SPDX-FileCopyrightText: 2026 RedW contributors
rem SPDX-License-Identifier: GPL-3.0-or-later
rem
rem Native Windows build of RedW. From WSL use port/windows/build.sh instead.
rem   build.cmd [configure^|build^|test^|deploy^|run^|all^|clean]   (default: build)
rem Expects this file at <root>\src\port\windows\; uses <root>\build and <root>\deploy.
rem Needs: Visual Studio 2022 (Build Tools) with the C++ workload, Qt 6.11+ msvc2022_64
rem with Qt WebEngine. REDW_QT overrides the Qt kit directory.
setlocal EnableExtensions EnableDelayedExpansion

for %%I in ("%~dp0..\..") do set "SRC=%%~fI"
for %%I in ("%SRC%\..") do set "ROOT=%%~fI"
set "BUILD=%ROOT%\build"
set "DEPLOY=%ROOT%\deploy"
set "STEP=%~1"
if "%STEP%"=="" set "STEP=build"

rem --- Qt kit ---------------------------------------------------------------
if not defined REDW_QT (
    for /d %%D in (C:\Qt\6.*) do (
        if exist "%%D\msvc2022_64\bin\windeployqt.exe" set "REDW_QT=%%D\msvc2022_64"
    )
)
if not defined REDW_QT (
    echo ERROR: no Qt kit found. Install Qt 6.11+ msvc2022_64 with Qt WebEngine under C:\Qt, or set REDW_QT.
    exit /b 1
)
echo Qt kit: %REDW_QT%

rem --- MSVC environment -----------------------------------------------------
where cl >nul 2>nul
if errorlevel 1 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    for /f "usebackq delims=" %%V in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%V"
    if not defined VSDIR (
        echo ERROR: Visual Studio with the C++ x64 tools not found.
        exit /b 1
    )
    call "!VSDIR!\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
)
set "PATH=%REDW_QT%\bin;%PATH%"

if "%STEP%"=="clean"     ( rmdir /s /q "%BUILD%" 2>nul & rmdir /s /q "%DEPLOY%" 2>nul & echo cleaned & exit /b 0 )
if "%STEP%"=="configure" ( call :configure & exit /b !errorlevel! )
if "%STEP%"=="build"     ( call :build & exit /b !errorlevel! )
if "%STEP%"=="test"      ( call :build && call :test & exit /b !errorlevel! )
if "%STEP%"=="deploy"    ( call :build && call :deploy & exit /b !errorlevel! )
if "%STEP%"=="run"       ( call :build && call :deploy && start "" "%DEPLOY%\red.exe" & exit /b !errorlevel! )
if "%STEP%"=="all"       ( call :build && call :test && call :deploy & exit /b !errorlevel! )
echo unknown step: %STEP%
exit /b 2

:configure
cmake -G Ninja -S "%SRC%" -B "%BUILD%" -DCMAKE_BUILD_TYPE=RelWithDebInfo "-DCMAKE_PREFIX_PATH=%REDW_QT%" -DRED_BUILD_TESTS=ON
exit /b %errorlevel%

:build
if not exist "%BUILD%\build.ninja" ( call :configure || exit /b 1 )
cmake --build "%BUILD%"
exit /b %errorlevel%

:test
ctest --test-dir "%BUILD%" -L unit --output-on-failure
exit /b %errorlevel%

:deploy
if not exist "%DEPLOY%" mkdir "%DEPLOY%"
copy /y "%BUILD%\src\red.exe" "%DEPLOY%\" >nul || exit /b 1
if exist "%BUILD%\src\red.pdb" copy /y "%BUILD%\src\red.pdb" "%DEPLOY%\" >nul
windeployqt --release --no-compiler-runtime "%DEPLOY%\red.exe" || exit /b 1
echo deployed to %DEPLOY%
exit /b 0
