# Clear-BuildCache.ps1
# Limpa a cache de build, artifacts temporários e o lock do build do OmniGhost.
# Uso: Clear-BuildCache.ps1 -ProjectDir <caminho> [-Scope All|BuildOnly|ArtifactsOnly] [-RemoveArtifacts] [-Force]
#
# Escopos:
#   All            - Limpa cache CMake, artifacts e remove o lock (padrão)
#   BuildOnly      - Apenas cache CMake (.cache\cmake) + lock
#   ArtifactsOnly  - Apenas artifacts de saída (build/, publish/, artifacts/)
#
# Parâmetros:
#   -ProjectDir    - Diretório raiz do projeto OmniGhost (obrigatório)
#   -Scope         - Escopo da limpeza (padrão: All)
#   -RemoveArtifacts - Remove também os binários de saída
#   -Force         - Não pede confirmação; remove arquivos bloqueados quando possível

[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectDir,

    [ValidateSet("All", "BuildOnly", "ArtifactsOnly")]
    [string]$Scope = "All",

    [switch]$RemoveArtifacts,

    [switch]$Force
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

try {
    $projectRoot = Resolve-Path -LiteralPath $ProjectDir -ErrorAction Stop
} catch {
    Write-Error "ProjectDir não encontrado: $ProjectDir"
    exit 1
}

$cacheDir    = Join-Path $projectRoot ".cache"
$cmakeCache  = Join-Path $cacheDir "cmake"
$buildDir    = Join-Path $projectRoot "build"
$publishDir  = Join-Path $projectRoot "publish"
$artifactsDir= Join-Path $projectRoot "artifacts"
$lockDir     = Join-Path $projectRoot ".omnighost-build.lock"
$logsDir     = Join-Path $cacheDir "logs"

function Remove-PathForce {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { return $true }
    try {
        if ($PSCmdlet.ShouldProcess($Path, "Remover")) {
            Remove-Item -LiteralPath $Path -Recurse -Force -ErrorAction Stop
        }
        return $true
    } catch {
        Write-Warning "Falha ao remover '$Path': $($_.Exception.Message)"
        return $false
    }
}

$removedAny = $false

# ---------------------------------------------------------------------------
# Escopo BuildOnly / All: limpa cache CMake e lock
# ---------------------------------------------------------------------------
if ($Scope -in @("BuildOnly", "All")) {
    if ($RemoveArtifacts -or $Scope -eq "All") {
        # Remove a cache de cmake por configuração
        if (Test-Path -LiteralPath $cmakeCache -PathType Container) {
            Get-ChildItem -LiteralPath $cmakeCache -Directory | ForEach-Object {
                $removedAny = $(Remove-PathForce $_.FullName) -or $removedAny
            }
        }
    }

    # Remove logs antigos de build
    if (Test-Path -LiteralPath $logsDir -PathType Container) {
        $removedAny = $(Remove-PathForce $logsDir) -or $removedAny
    }

    # Remove o diretório de lock (libera qualquer build travado)
    if (Test-Path -LiteralPath $lockDir -PathType Container) {
        $removedAny = $(Remove-PathForce $lockDir) -or $removedAny
    }
}

# ---------------------------------------------------------------------------
# Escopo ArtifactsOnly / All: limpa binários de saída
# ---------------------------------------------------------------------------
if ($Scope -in @("ArtifactsOnly", "All") -or $RemoveArtifacts) {
    foreach ($dir in @($buildDir, $publishDir, $artifactsDir)) {
        if (Test-Path -LiteralPath $dir -PathType Container) {
            $removedAny = $(Remove-PathForce $dir) -or $removedAny
        }
    }
}

if (-not $removedAny) {
    Write-Host "[OK] Nada para limpar em '$ProjectDir' (escopo: $Scope)."
} else {
    Write-Host "[OK] Cache e artifacts limpos em '$ProjectDir' (escopo: $Scope)."
}

exit 0
} catch {
    Write-Error "Clear-BuildCache falhou: $($_.Exception.Message)"
    exit 1
}
