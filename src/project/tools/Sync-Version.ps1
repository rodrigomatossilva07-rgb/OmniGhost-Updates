# Sync-Version.ps1
# Sincroniza a versao do projeto com a tag mais recente do GitHub.
#
# Consulta a API do GitHub (releases/tags), identifica a versao mais recente
# semver, calcula a proxima versao (patch por defeito) e atualiza:
#   - CMakeLists.txt (project VERSION)
#   - src/project/config/release/development-version.txt
#   - src/project/config/release/release-publish.json (minimumSupportedVersion)
#
# Uso:
#   .\Sync-Version.ps1 -ProjectDir <raiz> -Bump patch          # 1.5.6 -> 1.5.7
#   .\Sync-Version.ps1 -ProjectDir <raiz> -NextVersion 3.0.0   # versao exata
#   .\Sync-Version.ps1 -ProjectDir <raiz> -DryRun              # so mostra o que faria
#
# Parametros:
#   -ProjectDir    - Diretorio raiz do projeto (obrigatorio)
#   -Owner         - Owner do repositorio GitHub (padrão: rodrigomatossilva07-rgb)
#   -Repo          - Nome do repositorio (padrão: OmniGhost-Updates)
#   -Bump          - Tipo de incremento: major, minor, patch (padrão: patch)
#   -NextVersion   - Versao exata a usar (ignora o calculo automatico)
#   -UpdateFiles   - Se deve gravar os arquivos de versao (padrao: true)
#   -CreateTag     - Se deve criar a tag git apos atualizar (padrao: false)
#   -DryRun        - Nao grava nada, apenas exibe o plano (padrao: false)
#   -Force         - Nao pede confirmacao

[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectDir,

    [string]$Owner = "rodrigomatossilva07-rgb",
    [string]$Repo = "OmniGhost-Updates",

    [ValidateSet("major", "minor", "patch")]
    [string]$Bump = "patch",

    [string]$NextVersion,

    [switch]$UpdateFiles = $true,
    [switch]$CreateTag = $false,
    [switch]$DryRun,
    [switch]$Force
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

try {
    $projectRoot = Resolve-Path -LiteralPath $ProjectDir -ErrorAction Stop
} catch {
    Write-Error "ProjectDir nao encontrado: $ProjectDir"
    exit 1
}

$cmakeFile       = Join-Path $projectRoot "CMakeLists.txt"
$devVersionFile  = Join-Path $projectRoot "src\project\config\release\development-version.txt"
$publishJsonFile = Join-Path $projectRoot "src\project\config\release\release-publish.json"

# ---------------------------------------------------------------------------
# Helper: comparacao de versoes semver
# ---------------------------------------------------------------------------
function Parse-SemVer {
    param([string]$Version)
    if ($Version -match "^v?(?<major>\d+)\.(?<minor>\d+)\.(?<patch>\d+)(?:-.+)?$") {
        return [pscustomobject]@{
            Major = [int]$matches['major']
            Minor = [int]$matches['minor']
            Patch = [int]$matches['patch']
            Original = $Version
        }
    }
    return $null
}

function Format-SemVer {
    param([int]$Major, [int]$Minor, [int]$Patch)
    return "{0}.{1}.{2}" -f $Major, $Minor, $Patch
}

# ---------------------------------------------------------------------------
# Obter tags do GitHub
# ---------------------------------------------------------------------------
function Get-GitHubLatestTag {
    param([string]$Owner, [string]$Repo)

    $apiUrl = "https://api.github.com/repos/{0}/{1}/tags" -f $Owner, $Repo
    Write-Host "[VERSION] Consultando tags do GitHub: $apiUrl"

    try {
        $response = Invoke-RestMethod -Uri $apiUrl -Method Get -TimeoutSec 15 -ErrorAction Stop
        if ($null -eq $response -or $response.Count -eq 0) {
            Write-Warning "Nenhuma tag encontrada no GitHub."
            return $null
        }

        $tags = @()
        foreach ($item in $response) {
            $tagName = $item.name
            $parsed = Parse-SemVer -Version $tagName
            if ($parsed) {
                $tags += $parsed
            }
        }

        if ($tags.Count -eq 0) {
            Write-Warning "Nenhuma tag semver valida encontrada no GitHub."
            return $null
        }

        # Ordenar por Major, Minor, Patch descendente
        $sorted = $tags | Sort-Object -Property Major, Minor, Patch -Descending
        return $sorted[0]
    } catch {
        Write-Warning "Falha ao consultar o GitHub: $($_.Exception.Message)"
        return $null
    }
}

# ---------------------------------------------------------------------------
# Obter tag local mais recente
# ---------------------------------------------------------------------------
function Get-LocalLatestTag {
    try {
        $output = git describe --tags --abbrev=0 2>$null
        if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($output)) {
            return $null
        }
        return $output.Trim()
    } catch {
        return $null
    }
}

# ---------------------------------------------------------------------------
# Calcular proxima versao
# ---------------------------------------------------------------------------
function Compute-NextVersion {
    param([object]$Latest, [string]$Bump, [string]$NextVersion)

    if (-not [string]::IsNullOrWhiteSpace($NextVersion)) {
        $parsed = Parse-SemVer -Version $NextVersion
        if (-not $parsed) {
            throw "NextVersion invalida: $NextVersion (esperado formato X.Y.Z)"
        }
        return $parsed
    }

    if (-not $Latest) {
        # Sem tag local nem remota: começar em 1.0.0
        return [pscustomobject]@{ Major = 1; Minor = 0; Patch = 0; Original = "1.0.0" }
    }

    switch ($Bump) {
        "major" {
            return [pscustomobject]@{
                Major = $Latest.Major + 1
                Minor = 0
                Patch = 0
                Original = $Latest.Original
            }
        }
        "minor" {
            return [pscustomobject]@{
                Major = $Latest.Major
                Minor = $Latest.Minor + 1
                Patch = 0
                Original = $Latest.Original
            }
        }
        "patch" {
            return [pscustomobject]@{
                Major = $Latest.Major
                Minor = $Latest.Minor
                Patch = $Latest.Patch + 1
                Original = $Latest.Original
            }
        }
    }
}

# ---------------------------------------------------------------------------
# Atualizar CMakeLists.txt
# ---------------------------------------------------------------------------
function Update-CMakeVersion {
    param([string]$File, [string]$NewVersion)

    if (-not (Test-Path -LiteralPath $File)) {
        throw "CMakeLists.txt nao encontrado: $File"
    }

    $content = Get-Content -LiteralPath $File -Raw
    $pattern = '(project\s*\(OmniGhost\s*\n\s*VERSION\s+)\d+\.\d+\.\d+'
    $replacement = '${1}' + $NewVersion
    $newContent = [regex]::Replace($content, $pattern, $replacement)

    if ($content -eq $newContent) {
        Write-Host "[VERSION] CMakeLists.txt ja esta na versao $NewVersion."
        return $false
    }

    if ($DryRun) {
        Write-Host "[DRYRUN] Atualizaria CMakeLists.txt para VERSION $NewVersion"
        return $true
    }

    Set-Content -LiteralPath $File -Value $newContent -Encoding UTF8
    Write-Host "[OK] CMakeLists.txt atualizado para VERSION $NewVersion"
    return $true
}

# ---------------------------------------------------------------------------
# Atualizar development-version.txt
# ---------------------------------------------------------------------------
function Update-DevVersion {
    param([string]$File, [string]$NewVersion)

    if (-not (Test-Path -LiteralPath $File)) {
        # Criar se nao existir
        $dir = Split-Path -Parent $File
        if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    }

    $expected = "{0}-dev.1" -f $NewVersion
    if (Test-Path -LiteralPath $File) {
        $current = (Get-Content -LiteralPath $File -Raw).Trim()
        if ($current -eq $expected) {
            Write-Host "[VERSION] development-version.txt ja esta em $expected."
            return $false
        }
    }

    if ($DryRun) {
        Write-Host "[DRYRUN] Atualizaria development-version.txt para $expected"
        return $true
    }

    Set-Content -LiteralPath $File -Value ($expected + "`n") -Encoding UTF8
    Write-Host "[OK] development-version.txt atualizado para $expected"
    return $true
}

# ---------------------------------------------------------------------------
# Atualizar release-publish.json
# ---------------------------------------------------------------------------
function Update-PublishJson {
    param([string]$File, [string]$NewVersion)

    if (-not (Test-Path -LiteralPath $File)) {
        throw "release-publish.json nao encontrado: $File"
    }

    $content = Get-Content -LiteralPath $File -Raw | ConvertFrom-Json -ErrorAction Stop
    $current = $content.minimumSupportedVersion

    if ($current -eq $NewVersion) {
        Write-Host "[VERSION] release-publish.json ja esta em minimumSupportedVersion $NewVersion."
        return $false
    }

    if ($DryRun) {
        Write-Host "[DRYRUN] Atualizaria release-publish.json minimumSupportedVersion de $current para $NewVersion"
        return $true
    }

    $content.minimumSupportedVersion = $NewVersion
    $json = $content | ConvertTo-Json -Depth 10
    Set-Content -LiteralPath $File -Value $json -Encoding UTF8
    Write-Host "[OK] release-publish.json atualizado: minimumSupportedVersion = $NewVersion"
    return $true
}

# ---------------------------------------------------------------------------
# Fluxo principal
# ---------------------------------------------------------------------------

Write-Host "=== OmniGhost - Sync-Version ==="
Write-Host "Projeto: $projectRoot"
Write-Host ""

# Determinar versao mais recente (local primeiro, depois GitHub)
$localTag = Get-LocalLatestTag
$remoteTag = Get-GitHubLatestTag -Owner $Owner -Repo $Repo

$latest = $null
$latestSource = "nenhuma"

if ($remoteTag) {
    $latest = $remoteTag
    $latestSource = "GitHub ({0}/{1})" -f $Owner, $Repo
    Write-Host "[VERSION] Tag mais recente no GitHub: $($latest.Original)"
} elseif ($localTag) {
    $parsedLocal = Parse-SemVer -Version $localTag
    if ($parsedLocal) {
        $latest = $parsedLocal
        $latestSource = "local"
        Write-Host "[VERSION] Tag mais recente local: $($latest.Original)"
    }
}

if (-not $latest) {
    Write-Host "[VERSION] Nenhuma tag encontrada (local ou GitHub). Iniciando em 1.0.0."
}

# ---------------------------------------------------------------------------
# Limpeza automatica de tags orfas (nao referenciadas por nenhum branch ou HEAD)
# ---------------------------------------------------------------------------
function Get-ReferencedTagNames {
    $referenced = @()

    # Tag apontada por HEAD
    try {
        $headDesc = git describe --tags --exact-match --abbrev=0 2>$null
        if ($LASTEXITCODE -eq 0 -and $headDesc) {
            $referenced += $headDesc.Trim()
        }
    } catch {}

    # Tags apontadas por branches locais e remotos
    try {
        $branchTags = git for-each-ref --format='%(refname:short)' refs/tags refs/heads refs/remotes 2>$null | Where-Object { $_ -match '^v?\d+\.\d+\.\d+' }
        $referenced += $branchTags
    } catch {}

    return $referenced | Select-Object -Unique
}

function Remove-OrphanTags {
    param([switch]$DryRun, [switch]$Force)

    $allTags = git tag --list --sort='-version:refname' 2>$null
    if (-not $allTags) { return }

    $referenced = Get-ReferencedTagNames

    $orphanCount = 0
    foreach ($tag in $allTags) {
        $tagName = $tag.Trim()

        # Pula tags versao-corrente ou proxima (estao em uso ou serao usadas)
        if ($tagName -in $referenced) { continue }

        # Verifica se o commit da tag ainda eh alcançavel por algum branch
        $isReachable = $false
        try {
            $tagCommit = git rev-list -n1 "$tagName" 2>$null
            if ($tagCommit) {
                foreach ($branch in $(git branch --format='%(refname:short)' 2>$null)) {
                    $merged = git merge-base --is-ancestor "$tagCommit" "$branch" 2>$null
                    if ($LASTEXITCODE -eq 0) { $isReachable = $true; break }
                }
                # Tambem verifica remotes
                foreach ($remote in $(git branch -r --format='%(refname:short)' 2>$null)) {
                    $merged = git merge-base --is-ancestor "$tagCommit" "$remote" 2>$null
                    if ($LASTEXITCODE -eq 0) { $isReachable = $true; break }
                }
            }
        } catch {}

        if ($isReachable) { continue }

        $orphanCount++
        if ($DryRun) {
            Write-Host "[DRYRUN] Removeria tag orfa: $tagName"
        } else {
            Write-Host "[TAGS] Removendo tag orfa (nao referenciada): $tagName"
            git tag -d "$tagName" 2>$null | Out-Null
        }
    }

    if ($orphanCount -eq 0) {
        Write-Host "[TAGS] Nenhuma tag orfa para remover."
    } else {
        Write-Host "[TAGS] $orphanCount tag(s) orfa(s) processada(s)."
    }
}

# Executar limpeza (apenas se nao for dry-run forçado sem escrita)
if (-not $DryRun) {
    Remove-OrphanTags -Force:$Force
} else {
    Remove-OrphanTags -DryRun -Force:$Force
}

$next = Compute-NextVersion -Latest $latest -Bump $Bump -NextVersion $NextVersion
$nextVersionString = Format-SemVer -Major $next.Major -Minor $next.Minor -Patch $next.Patch

Write-Host ""
Write-Host "[VERSION] Proxima versao: $nextVersionString (bump: $Bump)"
Write-Host ""

# Confirmacao
if (-not $Force -and -not $DryRun) {
    $confirm = Read-Host "Confirmar atualizacao para a versao $nextVersionString? (s/N)"
    if ($confirm -ne "s" -and $confirm -ne "S") {
        Write-Host "Cancelado pelo usuario."
        exit 0
    }
}

# Atualizar arquivos
if ($UpdateFiles) {
    $changed = $false

    if (Update-CMakeVersion -File $cmakeFile -NewVersion $nextVersionString) { $changed = $true }
    if (Update-DevVersion -File $devVersionFile -NewVersion $nextVersionString) { $changed = $true }
    if (Update-PublishJson -File $publishJsonFile -NewVersion $nextVersionString) { $changed = $true }

    if (-not $changed) {
        Write-Host "[VERSION] Nenhum arquivo precisou ser atualizado."
    }
}

# Criar tag git
if ($CreateTag -and -not $DryRun) {
    $tagName = "v$nextVersionString"
    $existingTag = git tag --list "$tagName" 2>$null
    if ($existingTag) {
        Write-Warning "Tag $tagName ja existe localmente."
    } else {
        try {
            git tag -a "$tagName" -m "release: $tagName" 2>$null
            if ($LASTEXITCODE -eq 0) {
                Write-Host "[OK] Tag git criada: $tagName"
            } else {
                Write-Warning "Falha ao criar tag git $tagName."
            }
        } catch {
            Write-Warning "Falha ao criar tag git: $($_.Exception.Message)"
        }
    }
} elseif ($CreateTag -and $DryRun) {
    Write-Host "[DRYRUN] Criaria tag git v$nextVersionString"
}

Write-Host ""
Write-Host "=== Sync-Version concluido ==="
exit 0
