[CmdletBinding()]
param(
    [string]$RageKitRoot = "C:\Users\Rodrigo Silva\Downloads\ragekit",
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$WindowsSdkVersion = ''
)

$ErrorActionPreference = 'Stop'
$toolRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildRoot = Join-Path $toolRoot 'build'

$cmakeCandidates = @(
    (Get-Command cmake -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue),
    'C:\Program Files\CMake\bin\cmake.exe',
    'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe',
    'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
) | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1

if (-not $cmakeCandidates) {
    throw 'CMake não foi encontrado. Instala o componente CMake do Visual Studio ou adiciona cmake.exe ao PATH.'
}
$rageKitOverride = ''
if ($RageKitRoot) {
    if (Test-Path -LiteralPath (Join-Path $RageKitRoot 'CMakeLists.txt')) {
        $rageKitOverride = $RageKitRoot
    } elseif ($PSBoundParameters.ContainsKey('RageKitRoot')) {
        throw "RageKit não encontrado em: $RageKitRoot"
    }
}

$projectSdk = '10.0.26100.0'
$projectSdkHeader = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\Include\$projectSdk\ucrt\crtdbg.h"
if (-not $WindowsSdkVersion -and (Test-Path -LiteralPath $projectSdkHeader)) {
    $WindowsSdkVersion = $projectSdk
}
$platform = 'x64'
if ($WindowsSdkVersion) { $platform += ",version=$WindowsSdkVersion" }
$cache = Join-Path $buildRoot 'CMakeCache.txt'
$configureOptions = @()
if ((Test-Path -LiteralPath $cache) -and
    -not (Select-String -LiteralPath $cache -SimpleMatch -Pattern "CMAKE_GENERATOR_PLATFORM:INTERNAL=$platform" -Quiet)) {
    $configureOptions += '--fresh'
}
& $cmakeCandidates -S $toolRoot -B $buildRoot -A $platform '-DCMAKE_POLICY_DEFAULT_CMP0168=NEW' "-DRAGEKIT_ROOT=$rageKitOverride" @configureOptions
if ($LASTEXITCODE -ne 0) { throw 'A configuração CMake falhou.' }
& $cmakeCandidates --build $buildRoot --config $Configuration
if ($LASTEXITCODE -ne 0) { throw 'A compilação falhou.' }

$exe = Join-Path $buildRoot "$Configuration\FiveMCollisionBuilder.exe"
Write-Host "FiveMCollisionBuilder: $exe"


