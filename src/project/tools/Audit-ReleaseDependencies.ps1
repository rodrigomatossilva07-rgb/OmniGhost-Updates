[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectDir,

    [Parameter(Mandatory = $true)]
    [string]$RuntimeDir,

    [Parameter(Mandatory = $true)]
    [string]$SbomPath,

    [switch]$Quiet
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot 'Hashing.ps1')

$ProjectDir = [IO.Path]::GetFullPath((Join-Path $ProjectDir '.'))
$RuntimeDir = [IO.Path]::GetFullPath((Join-Path $RuntimeDir '.'))
$SbomPath = [IO.Path]::GetFullPath($SbomPath)

foreach ($required in @(
    (Join-Path $ProjectDir 'src\project\support\docs\legal\THIRD_PARTY_NOTICES.txt'),
    (Join-Path $ProjectDir 'src\project\config\release\versions.json'),
    $SbomPath
)) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Inventário/licença obrigatório em falta: $required"
    }
}

$sbom = Get-Content -LiteralPath $SbomPath -Raw | ConvertFrom-Json
$version = [IO.File]::ReadAllText((Join-Path $ProjectDir 'src\project\config\release\version.txt')).Trim()
if ([string]$sbom.bomFormat -cne 'CycloneDX' -or [string]$sbom.specVersion -cne '1.5') {
    throw 'O SBOM não é CycloneDX 1.5.'
}
if ([string]$sbom.metadata.component.name -cne 'OmniGhost' -or
    [string]$sbom.metadata.component.version -cne $version) {
    throw 'O componente principal do SBOM não corresponde à build.'
}

$componentsByPath = @{}
foreach ($component in @($sbom.components)) {
    $relativeProperty = @($component.properties |
        Where-Object name -CEQ 'omnighost:relativePath' |
        Select-Object -First 1)
    if ($relativeProperty.Count -eq 1) {
        $relative = [string]$relativeProperty[0].value
        if (-not [string]::IsNullOrWhiteSpace($relative)) {
            $componentsByPath[$relative] = $component
        }
    }
}

$runtimeBinaries = @(Get-ChildItem -LiteralPath $RuntimeDir -Recurse -Force -File |
    Where-Object { $_.Extension.ToLowerInvariant() -in @('.exe', '.dll', '.sys') })
foreach ($file in $runtimeBinaries) {
    $relative = $file.FullName.Substring($RuntimeDir.Length).TrimStart('\', '/').Replace('\', '/')
    if (-not $componentsByPath.ContainsKey($relative)) {
        throw "Binário runtime ausente do SBOM: $relative"
    }
    $expected = [string](@($componentsByPath[$relative].hashes |
        Where-Object alg -CEQ 'SHA-256' | Select-Object -First 1).content)
    $actual = Get-OmniGhostSha256 -LiteralPath $file.FullName
    if ($expected -cne $actual) {
        throw "SHA-256 do SBOM não corresponde ao runtime: $relative"
    }
}

$forbidden = @(Get-ChildItem -LiteralPath $RuntimeDir -Recurse -Force -File |
    Where-Object { $_.Extension.ToLowerInvariant() -in @(
        '.pdb', '.obj', '.tlog', '.idb', '.ilk', '.exp',
        '.partial', '.pfx', '.p12', '.pem', '.key'
    ) })
if ($forbidden.Count -gt 0) {
    throw "O runtime contém ficheiros de desenvolvimento/segredos proibidos: $($forbidden[0].FullName)"
}

$offsetText = Get-Content -LiteralPath (Join-Path $ProjectDir 'src\games\Fivem\game\offsets.cpp') -Raw
if ($offsetText -match '(?i)placeholder|provisional|unverified') {
    throw 'Os offsets FiveM de release ainda contêm marcadores não validados.'
}

$gameCatalog = Get-Content -LiteralPath (Join-Path $ProjectDir 'src\launcher\core\launcher_data.cpp') -Raw
foreach ($game in @('Warzone')) {
    $pattern = "GameId::$game,[\s\S]{0,700}?false,\s*true,"
    if ($gameCatalog -notmatch $pattern) {
        throw "$game deixou de estar marcado explicitamente como Beta no catálogo."
    }
}

$sourceRoot = Join-Path $ProjectDir 'src'
$collisionBuildRoot = Join-Path $sourceRoot 'project\tools\FiveMCollisionBuilder\build'
$pending = [System.Collections.Generic.Stack[string]]::new()
$pending.Push($sourceRoot)
while ($pending.Count -gt 0) {
    $directory = $pending.Pop()
    foreach ($entry in Get-ChildItem -LiteralPath $directory) {
        if ($entry.PSIsContainer) {
            # The standalone builder downloads RageKit into its generated build tree.
            if ($entry.FullName -ne $collisionBuildRoot -and
                -not ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                $pending.Push($entry.FullName)
            }
        } elseif ($entry.Extension -in @('.cpp', '.h', '.hpp')) {
            $text = [IO.File]::ReadAllText($entry.FullName)
            if ($text -match 'catch\s*\(\s*\.\.\.\s*\)\s*\{\s*\}') {
                throw "catch (...) vazio encontrado em código próprio: $($entry.FullName)"
            }
        }
    }
}

if (-not $Quiet) {
    Write-Host "[OmniGhost Audit] SBOM, hashes, maturidade dos jogos e política de runtime validados."
}

