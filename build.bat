@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem ============================================================================
rem OmniGhost - CMake launcher build
rem Usage: build.bat [Debug|Release|Development|Publish] [compile-only] [sync-version]
rem ============================================================================
rem
rem CAMINHOS DAS FERRAMENTAS DE COMPILACAO (para IA):
rem   - cl.exe / cl64:
rem       C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\cl.exe
rem       C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x86\cl.exe
rem   - vcvarsall.bat (ambiente x64):
rem       C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat
rem   - cmake.exe:
rem       C:\Users\Rodrigo Silva\AppData\Local\Microsoft\WinGet\Packages\...\cmake.exe (via PATH)
rem   - msbuild.exe:
rem       C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe
rem
rem ============================================================================

set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"

set "PS_EXE=powershell"

rem ============================================================================
rem Configurar ambiente Visual Studio x64
rem ============================================================================
set "VCVARS_ALL=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
if exist "%VCVARS_ALL%" (
    call "%VCVARS_ALL%" x64 >nul 2>&1
    if errorlevel 1 (
        echo [ERRO] Nao foi possivel inicializar o ambiente Visual Studio x64.
        pause
        exit /b 5
    )
) else (
    echo [ERRO] vcvarsall.bat nao encontrado em: !VCVARS_ALL!
    echo Instale o Visual Studio Build Tools 2022 com "Desktop development with C++".
    pause
    exit /b 4
)

set "CMAKE_EXE="
set "MSBUILD_EXE="

rem ProgramFiles(x86) e expandido em tempo de parse e o ")" dentro do
rem valor fecharia a lista do for. Guarda-se o caminho e usa-se
rem delayed expansion para evitar isso.
set "PF86=%ProgramFiles(x86)%"

rem Localizar CMake
for %%P in (
    "%ProgramFiles%\CMake\bin\cmake.exe"
    "!PF86!\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    "%LOCALAPPDATA%\Programs\CMake\bin\cmake.exe"
    "%LOCALAPPDATA%\Microsoft\WinGet\Packages\Kitware.CMake_Microsoft.Winget.Source_8wekyb3d8bbwe\cmake-*-windows-x86_64\bin\cmake.exe"
) do if not defined CMAKE_EXE if exist "%%~P" set "CMAKE_EXE=%%~P"

if not defined CMAKE_EXE (
    for /f "delims=" %%C in ('where cmake.exe 2^>nul') do if not defined CMAKE_EXE set "CMAKE_EXE=%%~C"
)
if not defined CMAKE_EXE (
    echo [ERRO] CMake nao encontrado.
    pause
    exit /b 3
)

rem Localizar MSBuild
for %%P in (
    "!PF86!\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe"
    "!PF86!\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe"
    "%ProgramFiles%\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
    "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe"
) do if not defined MSBUILD_EXE if exist "%%~P" set "MSBUILD_EXE=%%~P"

if not defined MSBUILD_EXE (
    echo [ERRO] MSBuild nao encontrado.
    pause
    exit /b 4
)

echo [OmniGhost] CMake: %CMAKE_EXE%
echo [OmniGhost] MSBuild: %MSBUILD_EXE%

rem ============================================================================
rem Selecionar configuracao
rem ============================================================================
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
if errorlevel 4 set "CONFIG=Publish" & set "ACTION=" & goto :build
if errorlevel 3 set "CONFIG=Development" & set "ACTION=" & goto :build
if errorlevel 2 set "CONFIG=Debug" & set "ACTION=" & goto :build
if errorlevel 1 set "CONFIG=Release" & set "ACTION=" & goto :build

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
    echo [OmniGhost] Sincronizando versao com o GitHub, bump: !SYNC_BUMP!...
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
set "VS_GENERATOR=Visual Studio 17 2022"
set "LOCK_DIR=%ROOT%\.omnighost-build.lock"

rem Impede que os workers MSBuild sobrevivam a uma compilacao normal.
set "MSBUILDDISABLENODEREUSE=1"

rem O modo compile-only preserva a compilacao e a cache existentes.
if /I not "%ACTION%"=="compile-only" (
    call :stop_previous_builds
    if errorlevel 1 exit /b 6
)

rem Serializa todas as configuracoes.
mkdir "%LOCK_DIR%" >nul 2>&1
if errorlevel 1 (
    echo [ERRO] Ja existe uma compilacao OmniGhost em execucao.
    echo Aguarda que termine antes de iniciar outra compilacao.
    pause
    exit /b 6
)
set "LOCK_HELD=1"

if /I not "%ACTION%"=="compile-only" (
    call :clear_cache
    if errorlevel 1 (
        echo.
        echo [ERRO] Nao foi possivel limpar a cache antes da compilacao.
        rmdir "%LOCK_DIR%" >nul 2>&1
        pause
        exit /b 1
    )
)

if not exist "%LOG_DIR%" mkdir "%LOG_DIR%" >nul 2>&1
if errorlevel 1 (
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

set "DMA_DEP_ACTION=-EnsureLatest -SkipCompatCheck"
if /I "%ACTION%"=="compile-only" set "DMA_DEP_ACTION=-Validate -SkipCompatCheck"
echo [OmniGhost] A verificar dependencias DMA (MemProcFS, LeechCore, PCILeech)...
set "BUILD_PHASE=deps-check"
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Update-DmaDependencies.ps1" %DMA_DEP_ACTION% > "%LOG_DIR%\dma-deps-%CONFIG%.log" 2>&1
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
echo Executavel: %ROOT%\build\%OUTPUT_CONFIG%\OmniGhost.exe

if /I "%CONFIG%"=="Publish" if /I not "%ACTION%"=="compile-only" (
    echo [OmniGhost] A renovar estado de publicacao: commit residual + metadata...
    "%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Refresh-PublishState.ps1" -ProjectDir "%ROOT%"
    if errorlevel 1 (
        echo [ERRO] Falha a renovar o estado de publicacao.
        goto :failure
    )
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

rem Limpar locks temporarios, preservando o cache entre builds.
rmdir "%LOCK_DIR%" >nul 2>&1
exit /b 0

:failure
echo.
if /I "%BUILD_PHASE%"=="deps-check" (
    echo [ERRO] Nao foi possivel verificar/atualizar as dependencias DMA. Detalhes:
    call :show_log "%LOG_DIR%\dma-deps-%CONFIG%.log" all
    echo Log: .cache\logs\dma-deps-%CONFIG%.log
) else if /I "%BUILD_PHASE%"=="cloudflared-check" (
    echo [ERRO] Nao foi possivel verificar cloudflared. Detalhes:
    call :show_log "%LOG_DIR%\cloudflared-deps-%CONFIG%.log" all
    echo Log: .cache\logs\cloudflared-deps-%CONFIG%.log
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
"%PS_EXE%" -NoProfile -Command "$bytes = [IO.File]::ReadAllBytes($env:OG_DIAGNOSTIC_LOG); try { $utf8 = New-Object System.Text.UTF8Encoding($false, $true); $log = $utf8.GetString($bytes) } catch { $log = [Text.Encoding]::Default.GetString($bytes) }; $lines = $log -split '\r?\n'; if ($env:OG_DIAGNOSTIC_MODE -eq 'diagnostics') { $matches = $lines | Select-String -Pattern 'error\s|warning\s|fatal\s'; if ($matches) { $matches | ForEach-Object { Write-Host ('{0}: {1}' -f $_.LineNumber, $_.Line) } } else { $lines | Select-Object -Last 40 | ForEach-Object { Write-Host $_ } } } else { Write-Host $log }"
exit /b %errorlevel%

:clear_cache
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Clear-BuildCache.ps1" -ProjectDir "%ROOT%" -Scope All -RemoveArtifacts -Force -PreserveLock
exit /b %errorlevel%

:stop_previous_builds
echo [OmniGhost] A encerrar processos de compilacoes anteriores...
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -File "%ROOT%\src\project\tools\Stop-ProjectBuildProcesses.ps1" -ProjectDir "%ROOT%"
if errorlevel 1 (
    echo [ERRO] Nao foi possivel encerrar todos os processos anteriores.
    pause
    exit /b 1
)
rem O lock do build antigo e vazio; nunca remover recursivamente.
if exist "%LOCK_DIR%" rmdir "%LOCK_DIR%" >nul 2>&1
if exist "%LOCK_DIR%" (
    echo [ERRO] Nao foi possivel libertar o lock anterior.
    pause
    exit /b 1
)
exit /b 0

:clean
echo [OmniGhost] A limpar cache e artifacts do projeto...
set "LOCK_DIR=%ROOT%\.omnighost-build.lock"
call :stop_previous_builds
if errorlevel 1 exit /b 6
mkdir "%LOCK_DIR%" >nul 2>&1
if errorlevel 1 (
    echo [ERRO] Ja existe uma compilacao OmniGhost em execucao.
    echo Aguarda que termine antes de limpar a cache.
    pause
    exit /b 6
)
call :clear_cache
if errorlevel 1 (
    rmdir "%LOCK_DIR%" >nul 2>&1
    pause
    exit /b 1
)
rmdir "%LOCK_DIR%" >nul 2>&1
echo [OK] Cache e artifacts limpos.
exit /b 0
