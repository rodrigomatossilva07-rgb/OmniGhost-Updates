@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem RobRun IL2CPP Dumper - Build Script
set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
set "CONFIG=Release"
if not "%~1"=="" set "CONFIG=%~1"

if /I not "!CONFIG!"=="Debug" if /I not "!CONFIG!"=="Release" (
    echo [ERRO] Configuracao invalida: !CONFIG!
    echo Uso: build.bat [Debug^|Release]
    pause
    exit /b 2
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VS_INSTALL="
if exist "!VSWHERE!" for /f "usebackq delims=" %%P in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_INSTALL=%%P"

if not defined VS_INSTALL (
    echo [ERRO] Nao foi encontrada uma instalacao do Visual Studio com compilador C++ x64.
    echo Instala "Desktop development with C++" no Visual Studio ou Build Tools.
    pause
    exit /b 4
)

set "VCVARS=!VS_INSTALL!\VC\Auxiliary\Build\vcvarsall.bat"
if not exist "!VCVARS!" (
    echo [ERRO] vcvarsall.bat nao encontrado em !VCVARS!
    pause
    exit /b 4
)

call "!VCVARS!" x64 >nul 2>&1
if errorlevel 1 (
    echo [ERRO] Nao foi possivel preparar o compilador C++ x64.
    pause
    exit /b 5
)

where cl.exe >nul 2>&1
if errorlevel 1 (
    echo [ERRO] cl.exe nao encontrado depois de preparar o Visual Studio.
    pause
    exit /b 9
)

set "CMAKE_EXE=!VS_INSTALL!\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "!CMAKE_EXE!" (
    set "CMAKE_EXE="
    for %%P in (
        "%ProgramFiles%\CMake\bin\cmake.exe"
        "!LOCALAPPDATA!\Programs\CMake\bin\cmake.exe"
    ) do if not defined CMAKE_EXE if exist "%%~P" set "CMAKE_EXE=%%~P"
)
if not defined CMAKE_EXE for /f "delims=" %%P in ('where cmake 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%P"

if not defined CMAKE_EXE (
    echo [ERRO] CMake nao encontrado. Instala CMake ou o componente CMake tools do Visual Studio.
    echo https://cmake.org/download/
    pause
    exit /b 3
)

set "VS_MAJOR=17"
for /f "usebackq delims=" %%V in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion`) do for /f "tokens=1 delims=." %%M in ("%%V") do set "VS_MAJOR=%%M"
if "!VS_MAJOR!"=="18" (set "CMAKE_GENERATOR=Visual Studio 18 2026") else (set "CMAKE_GENERATOR=Visual Studio 17 2022")

set "BUILD_DIR=!ROOT!\build\!CONFIG!"
set "EXPECTED_EXE=!BUILD_DIR!\bin\!CONFIG!\RobRunDumper.exe"
if /I "!CONFIG!"=="Release" set "EXPECTED_EXE=!BUILD_DIR!\bin\Release\RobRunDumper.exe"
if /I "!CONFIG!"=="Debug" set "EXPECTED_EXE=!BUILD_DIR!\bin\Debug\RobRunDumper.exe"

echo [RobRun Dumper] Visual Studio: !VS_INSTALL!
echo [RobRun Dumper] Gerador: !CMAKE_GENERATOR!
echo [RobRun Dumper] Configuracao: !CONFIG!
echo [RobRun Dumper] A configurar CMake...
"!CMAKE_EXE!" -S "!ROOT!" -B "!BUILD_DIR!" -G "!CMAKE_GENERATOR!" -A x64
if errorlevel 1 goto :configure_failed

echo [RobRun Dumper] A compilar...
"!CMAKE_EXE!" --build "!BUILD_DIR!" --config !CONFIG! --parallel 8
if errorlevel 1 goto :build_failed

if not exist "!EXPECTED_EXE!" (
    echo [ERRO] Build terminou, mas o executavel esperado nao existe:
    echo !EXPECTED_EXE!
    pause
    exit /b 11
)

echo [OK] Build concluido: !EXPECTED_EXE!
pause
exit /b 0

:configure_failed
echo [ERRO] Falha na configuracao CMake.
pause
exit /b 7

:build_failed
echo [ERRO] Falha na compilacao.
pause
exit /b 10
