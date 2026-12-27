@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"

set "CMAKE_EXE="
set "PF86=%ProgramFiles(x86)%"

for %%P in (
    "%ProgramFiles%\CMake\bin\cmake.exe"
    "!PF86!\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
) do (
    if not defined CMAKE_EXE if exist %%~P set "CMAKE_EXE=%%~P"
)
if not defined CMAKE_EXE (
    for /f "delims=" %%P in ('where cmake.exe 2^>nul') do (
        if not defined CMAKE_EXE set "CMAKE_EXE=%%P"
    )
)
if not defined CMAKE_EXE (
    echo [ERRO] CMake nao encontrado.
    exit /b 1
)

set "CONFIG=Release"
if not "%~1"=="" set "CONFIG=%~1"

echo [dumper] A configurar CMake (%CONFIG%)...
"%CMAKE_EXE%" -S . -B build\cmake -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 1

echo [dumper] A compilar fivem_dumper (%CONFIG%)...
"%CMAKE_EXE%" --build build\cmake --config %CONFIG% --target fivem_dumper --parallel
if errorlevel 1 exit /b 1

echo [OK] Executavel: %~dp0build\cmake\%CONFIG%\fivem_dumper.exe
endlocal