# Bump-Version.ps1 - Automatic version bump for OmniGhost
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet("patch","minor","major")]
    [string]$Level,

    [Parameter(Mandatory=$false)]
    [string]$ProjectDir = "."
)

$ErrorActionPreference = "Stop"

$cmakeFile = Join-Path $ProjectDir "CMakeLists.txt"

if (!(Test-Path $cmakeFile)) {
    Write-Error "CMakeLists.txt not found at $cmakeFile"
    exit 1
}

$content = Get-Content $cmakeFile -Raw

# Match: project(OmniGhost VERSION 1.3.4 LANGUAGES CXX)
if ($content -match 'project\(OmniGhost\s+VERSION\s+(\d+)\.(\d+)\.(\d+)') {
    $major = [int]$Matches[1]
    $minor = [int]$Matches[2]
    $patch = [int]$Matches[3]

    switch ($Level) {
        "major" { $major++; $minor = 0; $patch = 0 }
        "minor" { $minor++; $patch = 0 }
        "patch" { $patch++ }
    }

    $newVersion = "$major.$minor.$patch"
    $newContent = $content -replace 'VERSION\s+\d+\.\d+\.\d+', "VERSION $newVersion"

    Set-Content -Path $cmakeFile -Value $newContent -Encoding UTF8

    Write-Host "Version bumped: $($Matches[1]).$($Matches[2]).$($Matches[3]) -> $newVersion"
    exit 0
} else {
    Write-Error "Could not find version in CMakeLists.txt"
    exit 1
}
