# Clear-BuildCache.ps1 - Limpa cache de build do OmniGhost

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectDir,

    [ValidateSet("All", "BuildOnly", "ArtifactsOnly")]
    [string]$Scope = "All",

    [switch]$RemoveArtifacts,
    [switch]$Force,
    [switch]$PreserveLock
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

try {
    $projectRoot = (Resolve-Path -LiteralPath $ProjectDir -ErrorAction Stop).ProviderPath.TrimEnd('\')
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

function Kill-BuildProcesses {
    Write-Host "[OmniGhost] A encerrar processos..."
    $names = @("OmniGhost", "cmake", "msbuild", "ninja", "cl", "link", "rc", "mt", "vcvarsall", "devenv", "MSBuild", "VBCSCompiler")
    foreach ($name in $names) {
        Get-Process -Name $name -ErrorAction SilentlyContinue | Where-Object {
            try { $_.Path -like "*$projectRoot*" } catch { $false }
        } | ForEach-Object { try { $_.Kill() } catch { } }
    }
    Start-Sleep -Seconds 3
}

function Remove-Directory {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Container)) { return $true }

    $maxAttempts = 8
    for ($attempt = 1; $attempt -le $maxAttempts; $attempt++) {
        try {
            try { [System.IO.Directory]::Delete($Path, $true); if (-not (Test-Path -LiteralPath $Path -PathType Container)) { return $true } } catch { }
            $emptyDir = Join-Path $env:TEMP ("empty_" + [Guid]::NewGuid())
            New-Item -ItemType Directory -Path $emptyDir -Force | Out-Null
            robocopy $emptyDir $Path /MIR /R:1 /W:1 /NFL /NDL /NJH /NJS /NP /XJ 2>&1 | Out-Null
            Remove-Item $emptyDir -Force -ErrorAction SilentlyContinue
            if (-not (Test-Path -LiteralPath $Path -PathType Container)) { return $true }
            $cmd = 'rmdir /s /q "' + $Path + '"'
            cmd /c $cmd 2>&1 | Out-Null
            if (-not (Test-Path -LiteralPath $Path -PathType Container)) { return $true }
            Remove-Item -LiteralPath $Path -Recurse -Force -ErrorAction Stop
            if (-not (Test-Path -LiteralPath $Path -PathType Container)) { return $true }
            Start-Sleep -Seconds 1
        } catch { Start-Sleep -Seconds 1 }
    }
    return $false
}

Kill-BuildProcesses

$targetPaths = @()

# CMake cache directories (podem estar bloqueados, avisa mas continua)
$cmakeItems = @()
if ($Scope -in @("BuildOnly", "All")) {
    if ($RemoveArtifacts -or $Scope -eq "All") {
        if (Test-Path -LiteralPath $cmakeCache -PathType Container) {
            Get-ChildItem -LiteralPath $cmakeCache -Directory -ErrorAction SilentlyContinue | ForEach-Object { $targetPaths += @{ Path = $_.FullName; IsCmake = $true } }
        }
    }
    if (-not $PreserveLock) { $targetPaths += @{ Path = $lockDir; IsCmake = $false } }
}

if ($Scope -in @("ArtifactsOnly", "All") -or $RemoveArtifacts) {
    @($buildDir, $publishDir, $artifactsDir) | ForEach-Object { $targetPaths += @{ Path = $_; IsCmake = $false } }
}

$targetPaths = $targetPaths | Where-Object { Test-Path -LiteralPath $_.Path -PathType Container } | Select-Object -Unique

$removedAny = $false
$cleanupFailed = $false
$cmakeLocked = $false

foreach ($item in $targetPaths) {
    $path = $item.Path
    $isCmake = $item.IsCmake
    Write-Host "  Limpando: $path"
    if (Remove-Directory $path) { 
        $removedAny = $true 
    } else {
        if ($isCmake) {
            Write-Warning "Cache CMake bloqueado (sera regenerado): $path"
            $cmakeLocked = $true
        } else {
            $cleanupFailed = $true
        }
    }
}

if ($cmakeLocked) {
    Write-Warning "Alguns caches CMake estavam bloqueados mas o build prosseguira (cache sera regenerado)."
}

if ($cleanupFailed) {
    Write-Error "Limpeza falhou: caminhos nao removidos."
    exit 1
}

if ($WhatIfPreference) { Write-Host '[OK] Simulacao concluida.' }
elseif (-not $removedAny) { Write-Host "[OK] Nada para limpar (escopo: $Scope)." }
else { Write-Host "[OK] Cache e artifacts limpos." }

exit 0