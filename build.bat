@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem OmniGhost - CMake launcher build
rem Usage: build.bat [Debug^|Release^|Development^|Publish] [compile-only]

set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"

set "PS_EXE=powershell"

if /I "%~1"=="clean" goto :clean
if not "%~1"=="" goto :arguments

:menu
cls
echo.
echo   OMNIGHOST - CMAKE BUILD
echo.
echo   [1] Release
echo   [2] Debug
echo   [3] Development
echo   [4] Publish
echo   [5] Sair
echo.
choice /C 12345 /N /M "Escolhe a configuracao:"
if errorlevel 5 exit /b 0
if errorlevel 4 (
    set "CONFIG=Publish"
    set "ACTION="
    goto :build
)
if errorlevel 3 (
    set "CONFIG=Development"
    set "ACTION="
    goto :build
)
if errorlevel 2 (
    set "CONFIG=Debug"
    set "ACTION="
    goto :build
)
if errorlevel 1 (
    set "CONFIG=Release"
    set "ACTION="
    goto :build
)

:arguments
set "CONFIG=%~1"
set "ACTION=%~2"
if /I "%CONFIG%"=="clean" exit /b 0

:build

for %%C in (Debug Release Development Publish) do if /I "%CONFIG%"=="%%C" set "VALID_CONFIG=1"
if not defined VALID_CONFIG (
    echo [ERRO] Configuracao invalida: %CONFIG%
    echo Uso: build.bat [Debug^|Release^|Development^|Publish]
    pause
    exit /b 2
)

set "CMAKE_EXE="
if exist "!VSWHERE!" for /f "usebackq delims=" %%P in (`"!VSWHERE!" -latest -products * -property installationPath`) do if exist "%%P\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set "CMAKE_EXE=%%P\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"for %%P in (
    "%ProgramFiles%\CMake\bin\cmake.exe"
    "%ProgramFiles%\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "%ProgramFiles%\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
) do if not defined CMAKE_EXE if exist "%%~P" set "CMAKE_EXE=%%~P"
if not defined CMAKE_EXE (
    echo [OmniGhost] CMake nao encontrado. Tentando instalacao automatica...
    rem Tenta instalar via winget
    where winget >nul 2>&1
    if not errorlevel 1 (
        echo [OmniGhost] Instalando CMake via winget...
        winget install Kitware.CMake --accept-package-agreements --accept-source-agreements >nul 2>&1
        for %%P in (
            "%ProgramFiles%\CMake\bin\cmake.exe"
            "%LOCALAPPDATA%\Programs\CMake\bin\cmake.exe"
        ) do if not defined CMAKE_EXE if exist "%%~P" set "CMAKE_EXE=%%~P"
    )
    if not defined CMAKE_EXE (
        echo [ERRO] CMake nao foi encontrado e nao foi possivel instalar automaticamente.
        echo Instale manualmente o CMake ou o componente CMake tools do Visual Studio Build Tools.
        echo https://cmake.org/download/
        pause
        exit /b 3
    )
    echo [OmniGhost] CMake localizado em: !CMAKE_EXE!
)

set "VCVARS="
if exist "!VSWHERE!" for /f "usebackq delims=" %%P in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do if exist "%%P\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=%%P\VC\Auxiliary\Build\vcvarsall.bat"
if not defined VCVARS for %%P in (
    "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat"
    "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
) do if not defined VCVARS if exist "%%~P" set "VCVARS=%%~P"
if not defined VCVARS (
    echo [ERRO] Nao foi encontrado o compilador C++ x64.
    echo Instala Desktop development with C++ / Visual Studio Build Tools.
    pause
    exit /b 4
)

call "%VCVARS%" x64 >nul 2>&1
if errorlevel 1 (
    echo [ERRO] Nao foi possivel preparar o compilador C++ x64.
    pause
    exit /b 5
)

where cl.exe >nul 2>&1
if errorlevel 1 (
    echo [ERRO] cl.exe nao encontrado no PATH apos vcvarsall.bat.
    echo Verifique a instalacao do Visual C++ Build Tools.
    pause
    exit /b 9
)

set "BUILD_DIR=%ROOT%\.cache\cmake\%CONFIG%"
set "LOG_DIR=%ROOT%\.cache\logs"
set "LOG_FILE=%LOG_DIR%\cmake-%CONFIG%.log"

rem ============================================================================
rem Sincronizacao de versao com o GitHub (opcional)
rem Uso: build.bat [Config] [compile-only] sync-version [bump: major|minor|patch]
rem ============================================================================
if /I "%~3"=="sync-version" (
    set "SYNC_BUMP=%~4"
    if not defined SYNC_BUMP set "SYNC_BUMP=patch"
    echo [OmniGhost] Sincronizando versao com o GitHub (bump: !SYNC_BUMP!)...
    set "BUILD_PHASE=sync-version"
    "%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Sync-Version.ps1" -ProjectDir "%ROOT%" -Bump !SYNC_BUMP! -Force > "%LOG_DIR%\sync-version.log" 2>&1
    if errorlevel 1 (
        echo [ERRO] Falha na sincronizacao de versao. Consulte .cache\logs\sync-version.log
        pause
        exit /b 7
    )
    echo [OK] Versao sincronizada.
)

set "OUTPUT_CONFIG=%CONFIG%"
if /I "%CONFIG%"=="Publish" set "OUTPUT_CONFIG=publish"
if /I "%CONFIG%"=="Release" set "OUTPUT_CONFIG=release"
if /I "%CONFIG%"=="Debug" set "OUTPUT_CONFIG=debug"
if /I "%CONFIG%"=="Development" set "OUTPUT_CONFIG=development"
set "VS_MAJOR=17"
if defined VSWHERE for /f "usebackq delims=" %%V in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion`) do for /f "tokens=1 delims=." %%M in ("%%V") do set "VS_MAJOR=%%M"
if "%VS_MAJOR%"=="18" (set "VS_GENERATOR=Visual Studio 18 2026") else (set "VS_GENERATOR=Visual Studio 17 2022")
set "LOCK_DIR=%ROOT%\.omnighost-build.lock"

rem Encerra compilacoes anteriores automaticamente antes de travar.
taskkill /F /IM OmniGhost.exe >nul 2>&1
taskkill /F /IM cmake.exe >nul 2>&1
taskkill /F /IM MSBuild.exe >nul 2>&1
rmdir /S /Q "%LOCK_DIR%" >nul 2>&1

rem Every build clears the shared cache, so serialize all configurations.
mkdir "%LOCK_DIR%" >nul 2>&1
if errorlevel 1 (
    echo [ERRO] Ja existe uma compilacao OmniGhost em execucao.
    echo Aguarda que termine antes de iniciar outra compilacao.
    pause
    exit /b 6
)
set "LOCK_HELD=1"

call :clear_cache
if errorlevel 1 (
    echo.
    echo [ERRO] Nao foi possivel limpar a cache antes da compilacao.
    rmdir "%LOCK_DIR%" >nul 2>&1
    pause
    exit /b 1
)

if not exist "%LOG_DIR%" mkdir "%LOG_DIR%" >nul 2>&1
if not exist "%LOG_DIR%\" (
    echo [ERRO] Nao foi possivel criar o diretorio de logs: "%LOG_DIR%"
    rmdir "%LOCK_DIR%" >nul 2>&1
    pause
    exit /b 1
)
if /I "%CONFIG%"=="Publish" (
    if /I not "%ACTION%"=="compile-only" (
        echo [OmniGhost] A preparar a release...
        set "BUILD_PHASE=prepare-commit"
        "%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Prepare-PublishCommit.ps1" -ProjectDir "%ROOT%" > "%LOG_DIR%\prepare-publish-commit.log" 2>&1
        if errorlevel 1 goto :failure
        echo [OK] Fonte da release preparada.
    )
)
echo [OmniGhost] A verificar dependencias DMA (MemProcFS, LeechCore, PCILeech)...
set "BUILD_PHASE=deps-check"
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Update-DmaDependencies.ps1" -EnsureLatest > "%LOG_DIR%\dma-deps-%CONFIG%.log" 2>&1
if errorlevel 1 goto :failure
echo [OK] Dependencias DMA verificadas.
echo [OmniGhost] A verificar cloudflared...
set "BUILD_PHASE=cloudflared-check"
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Update-Cloudflared.ps1" -EnsureLatest -ProjectDir "%ROOT%" > "%LOG_DIR%\cloudflared-deps-%CONFIG%.log" 2>&1
if errorlevel 1 goto :failure
echo [OK] cloudflared verificado.

echo [OmniGhost] A configurar CMake (%CONFIG%)...
set "BUILD_PHASE=configure"
"%CMAKE_EXE%" -S "%ROOT%" -B "%BUILD_DIR%" -G "%VS_GENERATOR%" -A x64 -DCMAKE_BUILD_TYPE=%CONFIG% > "%LOG_FILE%" 2>&1
if errorlevel 1 goto :failure

echo [OmniGhost] A compilar (%CONFIG%)...
echo [OmniGhost] A usar 8 processos...
set "BUILD_PHASE=compile"
"%CMAKE_EXE%" --build "%BUILD_DIR%" --target OmniGhost --config %CONFIG% --parallel 8 > "%LOG_DIR%\build-%CONFIG%.log" 2>&1
if errorlevel 1 goto :failure

echo [OK] Compilacao concluida.
echo Executavel: build\%OUTPUT_CONFIG%\OmniGhost.exe
if /I "%CONFIG%"=="Publish" if /I not "%ACTION%"=="compile-only" (
    echo [OmniGhost] A validar e publicar a release stable...
    set "BUILD_PHASE=publish"
    "%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Publish-Build.ps1" -ProjectDir "%ROOT%" -BuildDir "%ROOT%\build\publish" -ExplicitConfirmed > "%LOG_DIR%\publish.log" 2>&1
    if errorlevel 1 goto :failure
    echo [OK] Release stable publicada no GitHub.
    echo Log: .cache\logs\publish.log
    echo.
    echo ============================================================
    echo  PUBLICACAO CONCLUIDA COM SUCESSO
    echo  Pressione qualquer tecla para fechar esta janela...
    echo ============================================================
    pause >nul
)
if /I "%CONFIG%"=="Development" if /I not "%ACTION%"=="compile-only" (
    echo [OmniGhost] A preparar a release privada Development...
    set "BUILD_PHASE=development-publish"
    "%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Publish-Development.ps1" -ProjectDir "%ROOT%" -BuildDir "%ROOT%\build\development"
    if errorlevel 1 goto :failure
    echo [OK] Release Development publicada no canal privado.
    echo.
    echo ============================================================
    echo  PUBLICACAO DEVELOPMENT CONCLUIDA COM SUCESSO
    echo  Pressione qualquer tecla para fechar esta janela...
    echo ============================================================
    pause >nul
)

rem Limpar locks temporários, preservando o cache entre builds.
rmdir "%LOCK_DIR%" >nul 2>&1
exit /b 0

:failure
echo.
if /I "%BUILD_PHASE%"=="deps-check" (
    echo [ERRO] Nao foi possivel verificar/atualizar as dependencias DMA. Detalhes:
    call :show_log "%LOG_DIR%\dma-deps-%CONFIG%.log" all
    echo Log: .cache\logs\dma-deps-%CONFIG%.log
) else if /I "%BUILD_PHASE%"=="configure" (
    echo [ERRO] A configuracao CMake falhou. Detalhes:
    call :show_log "%LOG_FILE%" all
    echo Log: .cache\logs\cmake-%CONFIG%.log
) else if /I "%BUILD_PHASE%"=="prepare-commit" (
    echo [ERRO] Nao foi possivel preparar o commit automatico da release. Detalhes:
    call :show_log "%LOG_DIR%\prepare-publish-commit.log" all
    echo Log: .cache\logs\prepare-publish-commit.log
) else if /I "%BUILD_PHASE%"=="publish" (
    echo [ERRO] A compilacao terminou, mas a publicacao stable no GitHub falhou.
    findstr /I /N /C:"[ERROR]" /C:"[FAIL]" /C:"fatal" /C:" error " "%LOG_DIR%\publish.log"
    echo Log completo: .cache\logs\publish.log
    echo A release anterior continua intacta.
) else if /I "%BUILD_PHASE%"=="development-publish" (
    echo [ERRO] A compilacao Development terminou, mas a publicacao privada falhou.
    echo Confirma as variaveis Supabase e consulta a saida acima.
) else (
    echo [ERRO] A compilacao falhou. Diagnosticos do compilador:
    call :show_log "%LOG_DIR%\build-%CONFIG%.log" diagnostics
    echo Log completo: .cache\logs\build-%CONFIG%.log
)
if defined LOCK_HELD rmdir "%LOCK_DIR%" >nul 2>&1
pause
exit /b 1

:show_log
setlocal DisableDelayedExpansion
set "OG_DIAGNOSTIC_LOG=%~1"
set "OG_DIAGNOSTIC_MODE=%~2"
if not exist "%OG_DIAGNOSTIC_LOG%" (
    echo [ERRO] O ficheiro de log nao foi criado.
    exit /b 1
)
rem Read UTF-8 logs when valid; otherwise use the Windows ANSI code page.
"%PS_EXE%" -NoProfile -Command "$bytes = [IO.File]::ReadAllBytes($env:OG_DIAGNOSTIC_LOG); try { $utf8 = New-Object System.Text.UTF8Encoding($false, $true); $log = $utf8.GetString($bytes) } catch { $log = [Text.Encoding]::Default.GetString($bytes) }; $lines = $log -split '\r?\n'; if ($env:OG_DIAGNOSTIC_MODE -eq 'diagnostics') { $matches = $lines | Select-String -Pattern 'error\s|warning\s|fatal\s'; if ($matches) { $matches | ForEach-Object { Write-Host ('{0}: {1}' -f $_.LineNumber, $_.Line) } } else { $lines | Select-Object -Last 40 | ForEach-Object { Write-Host $_ } } } else { Write-Host $log }"
exit /b %errorlevel%

:clean
echo [OmniGhost] A limpar cache e artifacts do projeto...
set "LOCK_DIR=%ROOT%\.omnighost-build.lock"
taskkill /F /IM OmniGhost.exe >nul 2>&1
taskkill /F /IM cmake.exe >nul 2>&1
taskkill /F /IM MSBuild.exe >nul 2>&1
rmdir /S /Q "%LOCK_DIR%" >nul 2>&1
mkdir "%LOCK_DIR%" >nul 2>&1
if errorlevel 1 (
    echo [ERRO] Ja existe uma compilacao OmniGhost em execucao.
    echo Aguarda que termine antes de limpar a cache.
    pause
    exit /b 6
)
if /I "%~2"=="force" (
    "%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Clear-BuildCache.ps1" -ProjectDir "%ROOT%" -Scope All -RemoveArtifacts -Force
) else (
    "%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Clear-BuildCache.ps1" -ProjectDir "%ROOT%" -Scope All -RemoveArtifacts -Force
)
if errorlevel 1 (
    rmdir "%LOCK_DIR%" >nul 2>&1
    pause
    exit /b 1
)
rmdir "%LOCK_DIR%" >nul 2>&1
echo [OK] Cache e artifacts limpos.
exit /b 0

:clear_cache
echo [OmniGhost] A limpar cache e artifacts do projeto...
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Clear-BuildCache.ps1" -ProjectDir "%ROOT%" -Scope All -RemoveArtifacts -Force
exit /b %errorlevel%
