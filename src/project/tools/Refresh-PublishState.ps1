[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectDir
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$ProjectDir = [IO.Path]::GetFullPath($ProjectDir)

# Anything written between the pre-compile commit and this point (concurrent
# edits, generated files) would fail release validation. Commit the leftovers
# first, then regenerate the build metadata so it describes the clean tree and
# the new HEAD instead of the dirty mid-build state.

& (Join-Path $PSScriptRoot 'Prepare-PublishCommit.ps1') -ProjectDir $ProjectDir

$metadataPath = Join-Path $ProjectDir '.cache\generated\Publish\x64\build-metadata.json'
$channel = 'stable'
$windowsSdk = '10.0.26100.0'
if (Test-Path -LiteralPath $metadataPath -PathType Leaf) {
    $existing = Get-Content -LiteralPath $metadataPath -Raw | ConvertFrom-Json
    if ($existing.PSObject.Properties.Name -contains 'release_channel' -and
        -not [string]::IsNullOrWhiteSpace([string]$existing.release_channel)) {
        $channel = [string]$existing.release_channel
    }
    if ($existing.PSObject.Properties.Name -contains 'toolchain' -and
        $existing.toolchain.PSObject.Properties.Name -contains 'windows_sdk_version' -and
        -not [string]::IsNullOrWhiteSpace([string]$existing.toolchain.windows_sdk_version)) {
        $windowsSdk = [string]$existing.toolchain.windows_sdk_version
    }
}

& (Join-Path $PSScriptRoot 'Generate-BuildMetadata.ps1') `
    -ProjectDir $ProjectDir `
    -Configuration 'Publish' `
    -Architecture 'x64' `
    -ReleaseChannel $channel `
    -WindowsSdkVersion $windowsSdk

if (-not (Test-Path -LiteralPath $metadataPath -PathType Leaf)) {
    throw "build-metadata.json not found after regeneration: $metadataPath"
}

$metadata = Get-Content -LiteralPath $metadataPath -Raw | ConvertFrom-Json
if ($metadata.PSObject.Properties.Name -contains 'dirty' -and $metadata.dirty -eq $true) {
    throw 'Build metadata still reports a dirty tree after the leftover commit.'
}

$git = Get-Command git -ErrorAction Stop
$head = @(& $git.Source -C $ProjectDir rev-parse HEAD) | Select-Object -Last 1
$head = ([string]$head).Trim()
if ([string]$metadata.commit_id -ne $head) {
    throw ("build-metadata commit_id '{0}' does not match HEAD '{1}'." -f $metadata.commit_id, $head)
}

Write-Host '[OmniGhost Publish] Estado renovado: árvore limpa e metadata coerente com HEAD.'