# Resolve o dotnet SDK necessario para compilar/executor os extratores de colisao.
# Se nenhum SDK suficiente existir na maquina (PATH ou install dir local), instala
# automaticamente o SDK oficial em user-scope (%LOCALAPPDATA%\OmniGhost\tools\dotnet)
# via dotnet-install.ps1 da Microsoft, sem exigir admin.

function Resolve-OmniGhostDotNetSdk {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)]
        [int]$RequiredMajor
    )

    $ErrorActionPreference = 'Stop'
    $installDir = Join-Path $env:LOCALAPPDATA 'OmniGhost\tools\dotnet'
    $installExe = Join-Path $installDir 'dotnet.exe'

    $candidates = @()
    if (Test-Path -LiteralPath $installExe -PathType Leaf) { $candidates += $installExe }
    $onPath = Get-Command dotnet -ErrorAction SilentlyContinue
    if ($onPath) { $candidates += $onPath.Source }

    foreach ($candidate in $candidates) {
        $previousPreference = $ErrorActionPreference
        $ErrorActionPreference = 'Continue'
        $sdks = @()
        try {
            $sdks = @(& $candidate --list-sdks 2>$null | ForEach-Object {
                $line = [string]$_
                $major = 0
                if ($line -match '^(\d+)\.') { $major = [int]$Matches[1] }
                if ($major -gt 0) { $major }
            })
        } catch {
            $sdks = @()
        } finally {
            $ErrorActionPreference = $previousPreference
        }
        foreach ($major in $sdks) {
            if ($major -ge $RequiredMajor) {
                Write-Host ("  [dotnet] SDK {0} ja disponivel em {1}" -f $major, $candidate) -ForegroundColor DarkGray
                return $candidate
            }
        }
    }

    Write-Host ("  [dotnet] Sem SDK {0}+ instalado - a instalar .NET SDK {1}.0 automaticamente..." -f $RequiredMajor, $RequiredMajor) -ForegroundColor Yellow
    $installer = Join-Path $env:TEMP 'dotnet-install-omnighost.ps1'
    try {
        Invoke-WebRequest -Uri 'https://dot.net/v1/dotnet-install.ps1' -OutFile $installer -UseBasicParsing
    } catch {
        throw ("Nao foi possivel descarregar o instalador oficial do .NET: " + $_.Exception.Message)
    }
    if (-not (Test-Path -LiteralPath $installDir)) {
        New-Item -ItemType Directory -Force -Path $installDir | Out-Null
    }

    & $installer -Channel ("{0}.0" -f $RequiredMajor) -InstallDir $installDir -NoPath -Quality ga
    $installerExit = $LASTEXITCODE
    Remove-Item -LiteralPath $installer -Force -ErrorAction SilentlyContinue
    if ($installerExit -ne 0 -or -not (Test-Path -LiteralPath $installExe -PathType Leaf)) {
        throw ("A instalacao automatica do .NET SDK {0} falhou (exit {1})." -f $RequiredMajor, $installerExit)
    }

    Write-Host ("  [dotnet] SDK instalado em {0}" -f $installDir) -ForegroundColor Green
    return $installExe
}