@echo off
rem SPDX-FileCopyrightText: 2026 RedW contributors
rem SPDX-License-Identifier: GPL-3.0-or-later
rem
rem Native Windows build of RedW. From WSL use port/windows/build.sh instead.
rem   build.cmd [configure^|build^|test^|test-gui^|deploy^|portable^|installer^|run^|all^|clean]   (default: build)
rem   installer: also <root>\RedW-<version>-setup-x64.exe (Inno Setup 6, per-user install).
rem   portable: <root>\RedW-<version>-portable-x64.zip, self-contained (VC runtime, ffmpeg,
rem   yt-dlp, QuickJS; settings and data in a data\ folder next to red.exe), and
rem   <root>\RedW-<version>-minimal-portable-x64.zip: the same without the download tools, which
rem   the app takes from the system or fetches on first launch. installer: both flavours.
rem Expects this file at <root>\src\port\windows\; uses <root>\build and <root>\deploy.
rem Needs: Visual Studio 2022 (Build Tools) with the C++ workload, Qt 6.11+ msvc2022_64
rem with Qt WebEngine, under C:\dev\Qt (or C:\Qt). REDW_QT overrides the Qt kit directory.
setlocal EnableExtensions EnableDelayedExpansion

for %%I in ("%~dp0..\..") do set "SRC=%%~fI"
for %%I in ("%SRC%\..") do set "ROOT=%%~fI"
set "BUILD=%ROOT%\build"
set "DEPLOY=%ROOT%\deploy"
set "STEP=%~1"
if "%STEP%"=="" set "STEP=build"

rem --- Qt kit ---------------------------------------------------------------
if not defined REDW_QT (
    for /d %%D in (C:\Qt\6.* C:\dev\Qt\6.*) do (
        if exist "%%D\msvc2022_64\bin\windeployqt.exe" set "REDW_QT=%%D\msvc2022_64"
    )
)
if not defined REDW_QT (
    echo ERROR: no Qt kit found. Install Qt 6.11+ msvc2022_64 with Qt WebEngine under C:\dev\Qt, or set REDW_QT.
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
if "%STEP%"=="test-gui"  ( call :build && call :testgui & exit /b !errorlevel! )
if "%STEP%"=="deploy"    ( call :build && call :deploy & exit /b !errorlevel! )
if "%STEP%"=="run"       ( call :build && call :deploy && start "" "%DEPLOY%\red.exe" & exit /b !errorlevel! )
if "%STEP%"=="portable"  ( call :build && call :deploy && call :portable & exit /b !errorlevel! )
if "%STEP%"=="installer" ( call :build && call :deploy && call :portable && call :installer & exit /b !errorlevel! )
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

:testgui
ctest --test-dir "%BUILD%" -L gui --output-on-failure
exit /b %errorlevel%

:deploy
if not exist "%DEPLOY%" mkdir "%DEPLOY%"
copy /y "%BUILD%\red.exe" "%DEPLOY%\" >nul || exit /b 1
if exist "%BUILD%\red.pdb" copy /y "%BUILD%\red.pdb" "%DEPLOY%\" >nul
windeployqt --release --no-compiler-runtime "%DEPLOY%\red.exe" || exit /b 1
rem Web inspector resources: Red never opens DevTools.
if exist "%DEPLOY%\resources\qtwebengine_devtools_resources.pak" del "%DEPLOY%\resources\qtwebengine_devtools_resources.pak"
echo deployed to %DEPLOY%
exit /b 0

:portable
set "PYEXE=python"
where python >nul 2>nul || set "PYEXE=py -3"
for /f "tokens=2 delims==" %%V in ('findstr /b "CMAKE_PROJECT_VERSION:STATIC=" "%BUILD%\CMakeCache.txt"') do set "REDVER=%%V"
set /p PORTREV=<"%SRC%\port\VERSION"
set "VERSION=%REDVER%-%PORTREV%"
set "STAGE=%ROOT%\portable\RedW"
set "ZIP=%ROOT%\RedW-%VERSION%-portable-x64.zip"
if exist "%ROOT%\portable" rmdir /s /q "%ROOT%\portable"
mkdir "%STAGE%" || exit /b 1
xcopy /e /i /q /y "%DEPLOY%" "%STAGE%" >nul || exit /b 1
if exist "%STAGE%\red.pdb" del "%STAGE%\red.pdb"
rem App-local Visual C++ runtime: no redistributable to install.
copy /y "%VCToolsRedistDir%x64\Microsoft.VC143.CRT\*.dll" "%STAGE%\" >nul || exit /b 1
rem Download engine, JS runtime and media converter, seeded where the app keeps its own copies.
%PYEXE% -I "%SRC%\port\windows\fetch-deps.py" --out "%ROOT%\deps" || exit /b 1
xcopy /e /i /q /y "%ROOT%\deps\engine" "%STAGE%\data\app\engine" >nul || exit /b 1
xcopy /e /i /q /y "%ROOT%\deps\licenses" "%STAGE%\licenses" >nul || exit /b 1
copy /y "%SRC%\LICENSE" "%STAGE%\licenses\RedW-GPL-3.0.txt" >nul
echo This file makes RedW portable: settings and data live in the data folder next to red.exe.> "%STAGE%\portable.txt"
if exist "%ZIP%" del "%ZIP%"
"%SystemRoot%\System32\tar.exe" -a -c -f "%ZIP%" -C "%ROOT%\portable" RedW || exit /b 1
echo portable package: %ZIP%
rem Minimal package: no data\ folder (so no download tools); unzipped over an existing copy it
rem updates the app and leaves the user's data and tools alone.
set "MSTAGE=%ROOT%\portable-minimal\RedW"
set "MZIP=%ROOT%\RedW-%VERSION%-minimal-portable-x64.zip"
if exist "%ROOT%\portable-minimal" rmdir /s /q "%ROOT%\portable-minimal"
xcopy /e /i /q /y "%STAGE%" "%MSTAGE%" >nul || exit /b 1
rmdir /s /q "%MSTAGE%\data" || exit /b 1
for %%F in ("%ROOT%\deps\licenses\*") do if exist "%MSTAGE%\licenses\%%~nxF" del "%MSTAGE%\licenses\%%~nxF"
if exist "%MZIP%" del "%MZIP%"
"%SystemRoot%\System32\tar.exe" -a -c -f "%MZIP%" -C "%ROOT%\portable-minimal" RedW || exit /b 1
echo minimal portable package: %MZIP%
exit /b 0

:installer
rem Inno Setup 6: REDW_ISCC, PATH, the usual install dirs, or C:\dev\InnoSetup6.
if not defined REDW_ISCC for %%P in (ISCC.exe) do if not "%%~$PATH:P"=="" set "REDW_ISCC=%%~$PATH:P"
for %%D in ("%ProgramFiles(x86)%\Inno Setup 6" "%ProgramFiles%\Inno Setup 6" "%LOCALAPPDATA%\Programs\Inno Setup 6" "C:\dev\InnoSetup6") do (
    if not defined REDW_ISCC if exist "%%~D\ISCC.exe" set "REDW_ISCC=%%~D\ISCC.exe"
)
if not defined REDW_ISCC (
    echo build.cmd: Inno Setup 6 not found ^(winget install JRSoftware.InnoSetup, or set REDW_ISCC^)
    exit /b 1
)
"%REDW_ISCC%" /Q "/DAppVersion=%VERSION%" "/DSourceDir=%STAGE%" "/DOutputDir=%ROOT%" "%SRC%\port\windows\installer.iss" || exit /b 1
echo installer: %ROOT%\RedW-%VERSION%-setup-x64.exe
"%REDW_ISCC%" /Q "/DAppVersion=%VERSION%" "/DSourceDir=%MSTAGE%" "/DOutputDir=%ROOT%" "/DFlavor=-minimal" "%SRC%\port\windows\installer.iss" || exit /b 1
echo installer: %ROOT%\RedW-%VERSION%-minimal-setup-x64.exe
exit /b 0
