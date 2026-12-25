@echo off
setlocal

:: RobRun IL2CPP Dumper - Build Script
:: Compila o dumper em C++ usando CMake

set "ROOT=%~dp0"

echo [RobRun Dumper] Build script iniciado
echo [RobRun Dumper] Diretorio raiz: %ROOT%

:: Verificar PowerShell
where powershell >nul 2>&1 || where pwsh >nul 2>&1
if errorlevel 1 (
    echo [ERRO] PowerShell nao encontrado.
    echo Instale o Windows PowerShell 5.1 ou o PowerShell 7 (pwsh).
    pause
    exit /b 8
)

:: Detectar Visual Studio
set "VCVARS="
for %%P in (
    "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Professional\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles(x86)%\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
) do if not defined VCVARS if exist "%%~P" set "VCVARS=%%~P"

if not defined VCVARS (
    echo [ERRO] Nao foi encontrado o compilador C++ x64 (cl.exe).
    echo Instale "Desktop development with C++" no Visual Studio ou Build Tools.
    echo https://aka.ms/vs/17/release/vs_buildtools.exe
    pause
    exit /b 4
)

echo [RobRun Dumper] Usando: %VCVARS%

:: Preparar ambiente x64
call "%VCVARS%" x64 >nul 2>&1
if errorlevel 1 (
    echo [ERRO] Nao foi possivel preparar o compilador C++ x64.
    pause
    exit /b 5
)

where cl.exe >nul 2>&1
if errorlevel 1 (
    echo [ERRO] cl.exe nao encontrado no PATH apos vcvarsall.bat.
    pause
    exit /b 9
)

:: Detectar CMake
set "CMAKE_EXE="
where cmake >nul 2>&1
if not errorlevel 1 (
    for /f "delims=" %%P in ('where cmake 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%P"
)

if not defined CMAKE_EXE (
    echo [RobRun Dumper] CMake nao encontrado. Tentando instalacao automatica...

    where winget >nul 2>&1
    if not errorlevel 1 (
        echo [RobRun Dumper] Instalando CMake via winget...
        winget install Kitware.CMake --accept-package-agreements --accept-source-agreements >nul 2>&1
        if not errorlevel 1 (
            echo [RobRun Dumper] CMake instalado com sucesso via winget.
            for /f "delims=" %%P in ('where cmake 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%P"
        )
    )
)

if not defined CMAKE_EXE (
    echo [ERRO] CMake nao encontrado e nao foi possivel instalar automaticamente.
    echo Instale o CMake em https://cmake.org/download/
    pause
    exit /b 3
)

echo [RobRun Dumper] CMake localizado em: %CMAKE_EXE%

:: Configuracao de build
set "CONFIG=Release"
if not "%~1"=="" set "CONFIG=%~1"

set "BUILD_DIR=%ROOT%build\%CONFIG%"
set "CMAKE_GENERATOR=Visual Studio 17 2022"

:: Verificar versao do VS
set "VS_MAJOR=17"
for /f "usebackq delims=" %%V in (`where vswhere 2^>nul`) do (
    for /f "tokens=1 delims=." %%M in (%%V) do set "VS_MAJOR=%%M"
)
if "%VS_MAJOR%"=="18" (set "CMAKE_GENERATOR=Visual Studio 18 2026") else (set "CMAKE_GENERATOR=Visual Studio 17 2022")

echo [RobRun Dumper] Gerador CMake: %CMAKE_GENERATOR%
echo [RobRun Dumper] Configuracao: %CONFIG%
echo [RobRun Dumper] Diretorio de build: %BUILD_DIR%

:: Criar diretorio de build
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"
if errorlevel 1 (
    echo [ERRO] Nao foi possivel criar o diretorio de build.
    pause
    exit /b 6
)

:: Configurar CMake
echo [RobRun Dumper] Configurando CMake...
%CMAKE_EXE% -S "%ROOT%" -B "%BUILD_DIR%" -G "%CMAKE_GENERATOR%" -DCMAKE_BUILD_TYPE=%CONFIG% -A x64
if errorlevel 1 (
    echo [ERRO] Falha na configuracao do CMake.
    pause
    exit /b 7
)

:: Compilar
echo [RobRun Dumper] Compilando...
%CMAKE_EXE% --build "%BUILD_DIR%" --config %CONFIG% --parallel 16
if errorlevel 1 (
    echo [ERRO] Falha na compilacao.
    pause
    exit /b 10
)

echo [RobRun Dumper] Build concluido com sucesso!
echo [RobRun Dumper] Executavel: %BUILD_DIR%\bin\RobRunDumper.exe

pause
exit /b 0
