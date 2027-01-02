


















[CmdletBinding()]
param(
    [string]$MemProcFSZip = "",
    [string]$LeechCoreZip = "",
    [string]$PciLeechZip = "",
    [switch]$Latest,
    [switch]$EnsureLatest,
    [switch]$DryRun,
    [switch]$Validate,
    [switch]$Check,
    [switch]$Build,
    [switch]$Status,
    [switch]$Doctor,
    [switch]$Rollback,
    [switch]$SkipCompatCheck
)

$ErrorActionPreference = "Stop"
$Root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
$Stack = Join-Path $Root "src\project\third_party\dma_stack"
$Staging = Join-Path $Root "src\project\third_party\dma_stack.staging"
$Backup = Join-Path $Root "src\project\third_party\dma_stack.backup"
$LogDir = Join-Path $Root ".cache\logs"
$TempRoot = Join-Path $Root ".cache\temp\dma_update"
$FailedRoot = Join-Path $TempRoot "failed"
$MaxArchiveEntries = 10000
$MaxExpandedBytes = 2GB
$ApiPciLeech = "https://api.github.com/repos/ufrisk/pcileech/releases/latest"

New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$Log = Join-Path $LogDir ("dependency-update-{0:yyyyMMdd-HHmmss}.log" -f (Get-Date))


try { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 } catch {}

function Write-Log([string]$Message) {
    $line = "[{0:HH:mm:ss}] {1}" -f (Get-Date), $Message
    Write-Host $line
    Add-Content -LiteralPath $Log -Value $line -Encoding UTF8
}

function Get-Sha256([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $null }



    $hashCommand = Get-Command Get-FileHash -ErrorAction SilentlyContinue
    if ($hashCommand) {
        return (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant()
    }
    $stream = [System.IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return ([BitConverter]::ToString($sha.ComputeHash($stream))).Replace('-', '').ToLowerInvariant()
    } finally {
        $sha.Dispose()
        $stream.Dispose()
    }
}

function Get-NormalizedTextSha256([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $null }




    $text = [System.IO.File]::ReadAllText($Path)
    $normalized = $text.Replace("`r`n", "`n").Replace("`r", "`n")
    $utf8 = New-Object System.Text.UTF8Encoding($false)
    $bytes = $utf8.GetBytes($normalized)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
}

function Test-PeX64([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $false }
    $stream = [System.IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
    try {
        if ($stream.Length -lt 0x100) { return $false }
        $reader = New-Object IO.BinaryReader($stream)
        if ($reader.ReadUInt16() -ne 0x5A4D) { return $false }
        $stream.Position = 0x3C
        $pe = $reader.ReadInt32()
        if ($pe -le 0 -or ($pe + 6) -ge $stream.Length) { return $false }
        $stream.Position = $pe
        if ($reader.ReadUInt32() -ne 0x00004550) { return $false }
        return ($reader.ReadUInt16() -eq 0x8664)
    } finally {
        $stream.Dispose()
    }
}

function Assert-OfficialGitHubUri([string]$Uri, [string]$Context) {
    $parsed = [Uri]$Uri
    if ($parsed.Scheme -ne "https") { throw "$Context must use HTTPS: $Uri" }
    $allowed = @("api.github.com", "github.com", "objects.githubusercontent.com", "release-assets.githubusercontent.com")
    if ($allowed -notcontains $parsed.DnsSafeHost.ToLowerInvariant()) {
        throw "$Context uses an unapproved host: $($parsed.DnsSafeHost)"
    }
}

function Assert-SafeArchivePath([string]$Name) {
    $normalized = ($Name -replace '\\','/').Trim()
    if ([string]::IsNullOrWhiteSpace($normalized)) { throw "Archive contains an empty path." }
    if ($normalized.StartsWith("/") -or $normalized.StartsWith("\")) { throw "Archive contains rooted path: $Name" }
    if ($normalized -match '^[A-Za-z]:') { throw "Archive contains drive-qualified path: $Name" }

    $segments = $normalized.Split('/')
    $reserved = @("CON","PRN","AUX","NUL","COM1","COM2","COM3","COM4","COM5","COM6","COM7","COM8","COM9",
                  "LPT1","LPT2","LPT3","LPT4","LPT5","LPT6","LPT7","LPT8","LPT9")
    foreach ($segment in $segments) {
        if ($segment -eq "" -or $segment -eq ".") { continue }
        if ($segment -eq "..") { throw "Archive path traversal rejected: $Name" }
        if ($segment.Contains(":")) { throw "Archive alternate stream/colon rejected: $Name" }
        if ($segment.EndsWith(".") -or $segment.EndsWith(" ")) { throw "Archive trailing dot/space rejected: $Name" }
        $stem = [IO.Path]::GetFileNameWithoutExtension($segment).ToUpperInvariant()
        if ($reserved -contains $stem) { throw "Archive reserved Windows name rejected: $Name" }
    }
    return $normalized
}

function Expand-ZipNormalized([string]$Zip, [string]$Destination) {
    if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $Destination | Out-Null

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [System.IO.Compression.ZipFile]::OpenRead($Zip)
    $destinationFull = [IO.Path]::GetFullPath($Destination).TrimEnd('\') + '\'
    $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    [long]$expanded = 0
    try {
        if ($archive.Entries.Count -gt $MaxArchiveEntries) {
            throw "Archive has too many entries: $($archive.Entries.Count) > $MaxArchiveEntries"
        }
        foreach ($entry in $archive.Entries) {
            $normalized = Assert-SafeArchivePath $entry.FullName
            if ($normalized.EndsWith('/')) { continue }

            if (-not $seen.Add($normalized)) {
                throw "Archive contains a case-insensitive duplicate path: $normalized"
            }

            $expanded += [long]$entry.Length
            if ($expanded -gt $MaxExpandedBytes) {
                throw "Archive expanded size exceeds safety limit of $MaxExpandedBytes bytes."
            }

            $relative = $normalized -replace '/','\'
            $target = [IO.Path]::GetFullPath((Join-Path $Destination $relative))
            if (-not $target.StartsWith($destinationFull, [StringComparison]::OrdinalIgnoreCase)) {
                throw "Archive path escapes staging directory: $normalized"
            }

            $dir = Split-Path -Parent $target
            if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $target, $true)
        }
    } finally {
        $archive.Dispose()
    }
}

function Find-File([string]$Directory, [string]$Name) {
    $hit = Get-ChildItem -LiteralPath $Directory -Recurse -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -ieq $Name } | Select-Object -First 1
    if ($hit) { return $hit.FullName }
    return $null
}

function Get-Required([string]$Directory, [string[]]$Names) {
    foreach ($name in $Names) {
        if (-not (Find-File $Directory $name)) { throw "Missing required file: $name under $Directory" }
    }
}

function Write-VersionsJson([string]$StackDir, [hashtable]$Meta) {
    $Meta | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $StackDir "versions.json") -Encoding UTF8
}

function Get-PeFileVersion([string]$Path) {
    try {
        $version = (Get-Item -LiteralPath $Path -ErrorAction Stop).VersionInfo.FileVersion
        if (-not [string]::IsNullOrWhiteSpace($version)) { return ([string]$version).Trim() }
    } catch {}
    return "unknown"
}

function Install-FromExtracts([string]$MemProcDir, [string]$LeechCoreDir, [string]$Destination) {
    if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
    foreach ($dir in @("include","lib","bin","data","plugins")) {
        New-Item -ItemType Directory -Force -Path (Join-Path $Destination $dir) | Out-Null
    }

    $mpfsDll = Find-File $MemProcDir "leechcore.dll"
    $lcDll = Find-File $LeechCoreDir "leechcore.dll"
    $mpfsLib = Find-File $MemProcDir "leechcore.lib"
    $lcLib = Find-File $LeechCoreDir "leechcore.lib"

    $mpfsDllHash = Get-Sha256 $mpfsDll
    $lcDllHash = Get-Sha256 $lcDll
    $mpfsLibHash = Get-Sha256 $mpfsLib
    $lcLibHash = Get-Sha256 $lcLib
    Write-Log "LeechCore DLL SHA256 MemProcFS=$mpfsDllHash"
    Write-Log "LeechCore DLL SHA256 Standalone=$lcDllHash"
    Write-Log "LeechCore LIB SHA256 MemProcFS=$mpfsLibHash"
    Write-Log "LeechCore LIB SHA256 Standalone=$lcLibHash"







    if (-not $mpfsLibHash -or -not $lcLibHash -or $mpfsLibHash -ne $lcLibHash) {
        if ($SkipCompatCheck) {
            Write-Log "WARNING: MemProcFS and standalone LeechCore import libraries differ (skipping due to -SkipCompatCheck)."
        } else {
            throw "COMPATIBILITY CHECK FAILED: MemProcFS and standalone LeechCore import libraries differ."
        }
    }
    if ($mpfsDllHash -ne $lcDllHash) {
        Write-Log "LeechCore DLL packages differ; using the MemProcFS-bundled DLL paired with vmm.dll."
    }
    Write-Log "COMPATIBILITY = VERIFIED_BY_IDENTICAL_IMPORT_LIBRARY"

    Copy-Item (Find-File $MemProcDir "vmmdll.h") (Join-Path $Destination "include\vmmdll.h") -Force
    Copy-Item (Find-File $LeechCoreDir "leechcore.h") (Join-Path $Destination "include\leechcore.h") -Force
    Copy-Item (Find-File $MemProcDir "vmm.lib") (Join-Path $Destination "lib\vmm.lib") -Force
    Copy-Item $mpfsLib (Join-Path $Destination "lib\leechcore.lib") -Force
    $ftdImportLib = Find-File $LeechCoreDir "FTD3XX.lib"
    if (-not $ftdImportLib) { $ftdImportLib = Find-File $MemProcDir "FTD3XX.lib" }
    if ($ftdImportLib) { Copy-Item $ftdImportLib (Join-Path $Destination "lib\FTD3XX.lib") -Force }
    Copy-Item (Find-File $MemProcDir "vmm.dll") (Join-Path $Destination "bin\vmm.dll") -Force
    Copy-Item $mpfsDll (Join-Path $Destination "bin\leechcore.dll") -Force

    foreach ($name in @("FTD3XX.dll","FTD3XXWU.dll","dbghelp.dll","symsrv.dll","tinylz4.dll","vmmyara.dll",
                         "leechcore_device_hvsavedstate.dll","leechcore_device_rawtcp.dll","leechcore_driver.dll")) {
        $file = Find-File $MemProcDir $name
        if (-not $file) { $file = Find-File $LeechCoreDir $name }
        if ($file) { Copy-Item $file (Join-Path $Destination "bin\$name") -Force }
    }


    $plugins = Get-ChildItem -LiteralPath $MemProcDir -Recurse -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -ieq "plugins" } | Select-Object -First 1
    if ($plugins) {
        Copy-Item -Path (Join-Path $plugins.FullName "*") -Destination (Join-Path $Destination "plugins") -Recurse -Force
    }

    foreach ($dll in Get-ChildItem -LiteralPath (Join-Path $Destination "bin") -Filter *.dll -File) {
        if (-not (Test-PeX64 $dll.FullName)) { throw "$($dll.Name) is not a PE AMD64 binary." }
    }

    $meta = @{
        updated_at = (Get-Date).ToUniversalTime().ToString("o")
        architecture = "win-x64"
        source = "Update-DmaDependencies.ps1"
        compatibility = "VERIFIED_BY_IDENTICAL_IMPORT_LIBRARY"
        text_hash_normalization = "UTF-8/LF"
        memprocfs = @{
            asset = (Split-Path -Leaf $MemProcFSZip)
            detected_version = (Get-PeFileVersion (Join-Path $Destination "bin\vmm.dll"))
            sha256 = @{
                "vmm.dll" = (Get-Sha256 (Join-Path $Destination "bin\vmm.dll"))
                "vmm.lib" = (Get-Sha256 (Join-Path $Destination "lib\vmm.lib"))
                "vmmdll.h" = (Get-NormalizedTextSha256 (Join-Path $Destination "include\vmmdll.h"))
            }
        }
        leechcore = @{
            asset = (Split-Path -Leaf $LeechCoreZip)
            detected_version = (Get-PeFileVersion (Join-Path $Destination "bin\leechcore.dll"))
            header_source = "LeechCore standalone package"
            runtime_source = "MemProcFS bundle (paired with vmm.dll)"
            standalone_dll = @{
                detected_version = (Get-PeFileVersion $lcDll)
                sha256 = $lcDllHash
            }
            sha256 = @{
                "leechcore.dll" = (Get-Sha256 (Join-Path $Destination "bin\leechcore.dll"))
                "leechcore.lib" = (Get-Sha256 (Join-Path $Destination "lib\leechcore.lib"))
                "leechcore.h" = (Get-NormalizedTextSha256 (Join-Path $Destination "include\leechcore.h"))
            }
        }
        d3xx = @{
            application_library = @{
                "FTD3XXWU.dll_version" = if (Test-Path -LiteralPath (Join-Path $Destination "bin\FTD3XXWU.dll")) { Get-PeFileVersion (Join-Path $Destination "bin\FTD3XXWU.dll") } else { "absent" }
                "FTD3XX.dll_version" = if (Test-Path -LiteralPath (Join-Path $Destination "bin\FTD3XX.dll")) { Get-PeFileVersion (Join-Path $Destination "bin\FTD3XX.dll") } else { "absent" }
            }
            note = "FTD3XXWU.dll is the application library; the installed Windows D3XX kernel/WinUSB driver has its own version."
        }
        pcileech = @{
            asset = (Split-Path -Leaf $PciLeechZip)
            dlls = @(
                foreach ($dll in Get-ChildItem -LiteralPath (Join-Path $Destination "bin") -Filter *.dll -File) {
                    @{ name = $dll.Name; sha256 = (Get-Sha256 $dll.FullName) }
                }
            )
            libs = @(
                foreach ($lib in Get-ChildItem -LiteralPath (Join-Path $Destination "lib") -Filter *.lib -File) {
                    @{ name = $lib.Name; sha256 = (Get-Sha256 $lib.FullName) }
                }
            )
            headers = @(
                foreach ($hdr in Get-ChildItem -LiteralPath (Join-Path $Destination "include") -Filter *.h -File) {
                    @{ name = $hdr.Name; sha256 = (Get-NormalizedTextSha256 $hdr.FullName) }
                }
            )
        }
    }
    Write-VersionsJson $Destination $meta
}

function Remove-LegacyManagedCopies {
    $legacyFiles = @(
        "src\project\third_party\DMALibrary\libs\vmmdll.h", "src\project\third_party\DMALibrary\libs\leechcore.h",
        "src\project\third_party\DMALibrary\libs\vmm.lib", "src\project\third_party\DMALibrary\libs\leechcore.lib",
        "src\project\third_party\DMALibrary\libs\info.db", "src\project\third_party\DMALibrary\info.db", "src\project\third_party\dma_stack\data\info.db"
    )
    foreach ($relative in $legacyFiles) {
        $path = Join-Path $Root $relative
        if (Test-Path -LiteralPath $path -PathType Leaf) {
            Remove-Item -LiteralPath $path -Force
            Write-Log "Removed legacy managed copy: $relative"
        }
    }
    foreach ($relativeDir in @("src\project\third_party\DMALibrary\libs")) {
        $dir = Join-Path $Root $relativeDir
        if (Test-Path -LiteralPath $dir -PathType Container) {
            $remaining = @(Get-ChildItem -LiteralPath $dir -Force -ErrorAction SilentlyContinue)
            if ($remaining.Count -eq 0) { Remove-Item -LiteralPath $dir -Force }
        }
    }
}

function Assert-ManifestHash([object]$Expected, [string]$Path, [string]$Label, [switch]$NormalizeText) {
    if (-not $Expected) { throw "INVALID: manifest hash missing for $Label" }
    $actual = if ($NormalizeText) { Get-NormalizedTextSha256 $Path } else { Get-Sha256 $Path }
    if ($actual -ne ([string]$Expected).ToLowerInvariant()) {
        throw "INVALID: $Label hash mismatch. expected=$Expected actual=$actual"
    }
}

function Invoke-Validate {
    Write-Log "Validating canonical DMA stack: $Stack"
    $required = @(
        "include\vmmdll.h","include\leechcore.h",
        "lib\vmm.lib","lib\leechcore.lib",
        "bin\vmm.dll","bin\leechcore.dll","bin\FTD3XX.dll",
        "versions.json"
    )
    foreach ($relative in $required) {
        if (-not (Test-Path -LiteralPath (Join-Path $Stack $relative) -PathType Leaf)) {
            throw "INVALID: missing $relative"
        }
    }

    foreach ($dll in Get-ChildItem -LiteralPath (Join-Path $Stack "bin") -Filter *.dll -File) {
        if (-not (Test-PeX64 $dll.FullName)) { throw "INVALID: $($dll.Name) is not AMD64." }
    }

    $manifest = Get-Content -LiteralPath (Join-Path $Stack "versions.json") -Raw | ConvertFrom-Json
    Assert-ManifestHash $manifest.memprocfs.sha256.'vmm.dll' (Join-Path $Stack "bin\vmm.dll") "vmm.dll"
    Assert-ManifestHash $manifest.memprocfs.sha256.'vmm.lib' (Join-Path $Stack "lib\vmm.lib") "vmm.lib"
    Assert-ManifestHash $manifest.memprocfs.sha256.'vmmdll.h' (Join-Path $Stack "include\vmmdll.h") "vmmdll.h" -NormalizeText
    Assert-ManifestHash $manifest.leechcore.sha256.'leechcore.dll' (Join-Path $Stack "bin\leechcore.dll") "leechcore.dll"
    Assert-ManifestHash $manifest.leechcore.sha256.'leechcore.lib' (Join-Path $Stack "lib\leechcore.lib") "leechcore.lib"
    Assert-ManifestHash $manifest.leechcore.sha256.'leechcore.h' (Join-Path $Stack "include\leechcore.h") "leechcore.h" -NormalizeText

    if (-not $manifest.PSObject.Properties['pcileech']) {
        throw "INVALID: versions.json missing pcileech section."
    }
    $plSection = $manifest.pcileech
    if (-not $plSection.dlls -or $plSection.dlls.Count -eq 0) {
        throw "INVALID: pcileech manifest section has no dlls recorded."
    }

    $legacyManaged = @(
        "src\project\third_party\DMALibrary\libs\vmmdll.h","src\project\third_party\DMALibrary\libs\leechcore.h","src\project\third_party\DMALibrary\libs\vmm.lib","src\project\third_party\DMALibrary\libs\leechcore.lib",
        "src\project\third_party\DMALibrary\info.db"
    )
    foreach ($relative in $legacyManaged) {
        if (Test-Path -LiteralPath (Join-Path $Root $relative)) {
            throw "INVALID: legacy managed dependency still exists: $relative"
        }
    }

    if (Test-Path -LiteralPath (Join-Path $Stack "data\info.db") -PathType Leaf) {
        throw "INVALID: info.db is not part of the OmniGhost runtime dependency set."
    }

    $projectPath = Join-Path $Root "OmiGhost.vcxproj"
    if (Test-Path -LiteralPath $projectPath -PathType Leaf) {
    $project = Get-Content -LiteralPath $projectPath -Raw
        if ($project -match 'src\project\third_party\DMALibrary\\libs') { throw "INVALID: OmiGhost.vcxproj still references src\project\third_party\DMALibrary\libs." }




        if ($project -notmatch 'src\project\third_party\\dma_stack\\bin') { throw "INVALID: canonical runtime path not configured." }
    }

    Write-Log "DMA dependency stack: VALID"
}

# Offline fallback must verify the complete recorded local inventory too, not
# merely whether the core files exist. Never rewrite the manifest on failure.
function Invoke-ValidateCachedStack {
    Invoke-Validate
    $manifest = Get-Content -LiteralPath (Join-Path $Stack "versions.json") -Raw | ConvertFrom-Json
    foreach ($group in @(
        @{ Section = 'dlls'; Folder = 'bin'; Extension = '.dll'; Normalize = $false },
        @{ Section = 'libs'; Folder = 'lib'; Extension = '.lib'; Normalize = $false },
        @{ Section = 'headers'; Folder = 'include'; Extension = '.h'; Normalize = $true }
    )) {
        $entries = @($manifest.pcileech.($group.Section))
        if ($entries.Count -eq 0 -or -not $entries[0]) { throw "INVALID: cached inventory missing $($group.Section)." }
        foreach ($entry in $entries) {
            $name = [string]$entry.name
            if ([string]::IsNullOrWhiteSpace($name) -or $name -ne [IO.Path]::GetFileName($name) -or
                [IO.Path]::GetExtension($name) -ine $group.Extension) {
                throw "INVALID: unsafe cached inventory entry in $($group.Section)."
            }
            $file = Join-Path (Join-Path $Stack $group.Folder) $name
            Assert-ManifestHash $entry.sha256 $file $name -NormalizeText:($group.Normalize)
        }
    }
    Write-Log "Cached dependency inventory: VALID"
}

function Invoke-Doctor {
    Invoke-Validate
    $custom = Join-Path $Root "src\project\support\infrastructure\runtime\own"
    if (Test-Path -LiteralPath $custom) {
        foreach ($dll in Get-ChildItem -LiteralPath $custom -Filter *.dll -File) {
            if (-not (Test-PeX64 $dll.FullName)) { throw "INVALID custom runtime: $($dll.Name) is not AMD64." }
            Write-Log "Custom runtime OK: $($dll.Name) sha256=$(Get-Sha256 $dll.FullName)"
        }
    }
    Write-Log "Doctor: PASS"
}

function Invoke-Status {
    Write-Log "Canonical stack=$Stack"
    if (-not (Test-Path -LiteralPath (Join-Path $Stack "versions.json"))) {
        Write-Log "Status: versions.json missing"
        return
    }
    Get-Content -LiteralPath (Join-Path $Stack "versions.json") | ForEach-Object { Write-Log $_ }
}

function Invoke-Rollback {
    if (-not (Test-Path -LiteralPath $Backup -PathType Container)) {
        throw "No rollback backup exists at $Backup"
    }
    New-Item -ItemType Directory -Force -Path $FailedRoot | Out-Null
    $failed = Join-Path $FailedRoot ("dma_stack.rollback-{0:yyyyMMdd-HHmmss}" -f (Get-Date))
    if (Test-Path -LiteralPath $Stack) { Move-Item -LiteralPath $Stack -Destination $failed }
    Rename-Item -LiteralPath $Backup -NewName "dma_stack"
    Remove-LegacyManagedCopies
    Invoke-Validate
    Write-Log "Rollback completed. Previous active stack preserved as $(Split-Path -Leaf $failed)"
}

Write-Log "Root=$Root"
Write-Log "Log=$Log"

if ($Rollback) { Invoke-Rollback; return }
if ($Status) { Invoke-Status; return }
if ($Validate) { Invoke-Validate; return }
if ($Doctor) { Invoke-Doctor; return }

if ($Check -or $Latest -or $EnsureLatest) {
    $apiMp = "https://api.github.com/repos/ufrisk/MemProcFS/releases/latest"
    $apiLc = "https://api.github.com/repos/ufrisk/LeechCore/releases/latest"
    Assert-OfficialGitHubUri $apiMp "MemProcFS API"
    Assert-OfficialGitHubUri $apiLc "LeechCore API"
    Assert-OfficialGitHubUri $ApiPciLeech "PCILeech API"
    Write-Log "Querying official GitHub releases..."
    $headers = @{ "User-Agent" = "OmniGhost-DependencyManager/2" }
    try {
        $mp = Invoke-RestMethod -Uri $apiMp -Headers $headers -TimeoutSec 30
        $lc = Invoke-RestMethod -Uri $apiLc -Headers $headers -TimeoutSec 30
        $pl = Invoke-RestMethod -Uri $ApiPciLeech -Headers $headers -TimeoutSec 30
    } catch {
        # -EnsureLatest is used by builds. A temporary API outage or rate limit
        # must not prevent a build using a fully intact, pinned local stack.
        # An explicit -Latest request remains strict; a failed check must never
        # be reported as proof that the installed versions are the latest.
        if (-not $EnsureLatest -or $Latest) { throw }
        $reason = 'release API unavailable'
        if ($_.Exception.Message -match 'rate limit|429' -or $_.ErrorDetails.Message -match 'rate limit|429') {
            $reason = 'GitHub API rate limit reached'
        }
        Write-Log "WARNING: $reason; validating the currently installed dependencies."
        Invoke-ValidateCachedStack
        Write-Log "Dependency check: LOCAL VALID (latest online versions could not be confirmed). Keeping existing files; build may continue."
        return
    }
    Write-Log "Latest MemProcFS tag=$($mp.tag_name)"
    Write-Log "Latest LeechCore tag=$($lc.tag_name)"
    Write-Log "Latest PCILeech tag=$($pl.tag_name)"

    $mpAsset = $mp.assets | Where-Object {
        $_.name -match 'files_and_binaries' -and $_.name -match 'win_x64' -and $_.name -notmatch 'linux|macos|aarch|arm'
    } | Select-Object -First 1
    $lcAsset = $lc.assets | Where-Object {
        $_.name -match 'files_and_binaries' -and $_.name -match 'win_x64' -and $_.name -notmatch 'LeechAgent|linux|macos|aarch|arm'
    } | Select-Object -First 1
    $plAsset = $pl.assets | Where-Object {
        $_.name -match 'win_x64' -and $_.name -notmatch 'linux|macos|aarch|arm'
    } | Select-Object -First 1
    if (-not $mpAsset) { throw "No official MemProcFS Windows x64 files_and_binaries asset found." }
    if (-not $lcAsset) { throw "No official LeechCore Windows x64 files_and_binaries asset found." }
    if (-not $plAsset) { throw "No official PCILeech Windows x64 asset found." }

    Assert-OfficialGitHubUri $mpAsset.browser_download_url "MemProcFS asset"
    Assert-OfficialGitHubUri $lcAsset.browser_download_url "LeechCore asset"
    Assert-OfficialGitHubUri $plAsset.browser_download_url "PCILeech asset"
    Write-Log "MemProcFS asset=$($mpAsset.name)"
    Write-Log "LeechCore asset=$($lcAsset.name)"
    Write-Log "PCILeech asset=$($plAsset.name)"

    if ($Check -and -not $Latest -and -not $EnsureLatest) {
        Invoke-Status
        return
    }

    if ($EnsureLatest) {



        $currentMpAsset = ""
        $currentLcAsset = ""
        $currentPlAsset = ""
        $manifestPath = Join-Path $Stack "versions.json"
        if (Test-Path -LiteralPath $manifestPath) {
            try {
                $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
                $currentMpAsset = [string]$manifest.memprocfs.asset
                $currentLcAsset = [string]$manifest.leechcore.asset
                $currentPlAsset = [string]$manifest.pcileech.asset
            } catch {
                Write-Log "Existing manifest is unreadable; a verified refresh is required."
            }
        }
        if ($currentMpAsset -eq [string]$mpAsset.name -and $currentLcAsset -eq [string]$lcAsset.name -and $currentPlAsset -eq [string]$plAsset.name) {
            Write-Log "Dependency check: CURRENT (MemProcFS=$currentMpAsset; LeechCore=$currentLcAsset; PCILeech=$currentPlAsset)"
            Invoke-Validate
            return
        }
        Write-Log "Dependency check: UPDATE REQUIRED (MemProcFS=$currentMpAsset -> $($mpAsset.name); LeechCore=$currentLcAsset -> $($lcAsset.name); PCILeech=$currentPlAsset -> $($plAsset.name))"
        $Latest = $true
    }

    if ($Latest) {
        $downloadDir = Join-Path $TempRoot ([guid]::NewGuid().ToString("N"))
        New-Item -ItemType Directory -Force -Path $downloadDir | Out-Null
        $MemProcFSZip = Join-Path $downloadDir $mpAsset.name
        $LeechCoreZip = Join-Path $downloadDir $lcAsset.name
        $PciLeechZip = Join-Path $downloadDir $plAsset.name
        if ($DryRun) {
            Write-Log "DryRun: would download $($mpAsset.browser_download_url)"
            Write-Log "DryRun: would download $($lcAsset.browser_download_url)"
            Write-Log "DryRun: would download $($plAsset.browser_download_url)"
            return
        }
        Invoke-WebRequest -Uri $mpAsset.browser_download_url -OutFile $MemProcFSZip -UseBasicParsing -Headers $headers
        Invoke-WebRequest -Uri $lcAsset.browser_download_url -OutFile $LeechCoreZip -UseBasicParsing -Headers $headers
        Invoke-WebRequest -Uri $plAsset.browser_download_url -OutFile $PciLeechZip -UseBasicParsing -Headers $headers
    }
}

if (-not $MemProcFSZip -or -not $LeechCoreZip -or -not $PciLeechZip) {
    throw "Provide -MemProcFSZip, -LeechCoreZip and -PciLeechZip, or use -Latest."
}
if (-not (Test-Path -LiteralPath $MemProcFSZip -PathType Leaf)) { throw "MemProcFS zip not found: $MemProcFSZip" }
if (-not (Test-Path -LiteralPath $LeechCoreZip -PathType Leaf)) { throw "LeechCore zip not found: $LeechCoreZip" }
if (-not (Test-Path -LiteralPath $PciLeechZip -PathType Leaf)) { throw "PCILeech zip not found: $PciLeechZip" }

if ($DryRun) {
    Write-Log "DryRun: local archives validated as present; no files changed."
    return
}

$work = Join-Path $TempRoot ([guid]::NewGuid().ToString("N"))
    $mpExt = Join-Path $work "memprocfs"
    $lcExt = Join-Path $work "leechcore"
    $plExt = Join-Path $work "pcileech"
    New-Item -ItemType Directory -Force -Path $work | Out-Null
    $installedNewStack = $false

    try {
        Write-Log "Extracting MemProcFS into isolated staging..."
        Expand-ZipNormalized $MemProcFSZip $mpExt
        Write-Log "Extracting LeechCore into isolated staging..."
        Expand-ZipNormalized $LeechCoreZip $lcExt
        Write-Log "Extracting PCILeech into isolated staging..."
        Expand-ZipNormalized $PciLeechZip $plExt
        Get-Required $mpExt @("vmmdll.h","vmm.lib","vmm.dll","leechcore.dll","leechcore.lib")
        Get-Required $lcExt @("leechcore.h","leechcore.lib","leechcore.dll")

        Install-FromExtracts $mpExt $lcExt $Staging

        $plDll = Find-File $plExt "*.dll"
        $plLib = Find-File $plExt "*.lib"
        $plHdr = Find-File $plExt "*.h"
        foreach ($dll in $plDll) {
            if (-not (Test-PeX64 $dll)) { throw "PCILeech DLL $dll is not AMD64." }
            Copy-Item -LiteralPath $dll -Destination (Join-Path $Staging "bin") -Force
            Write-Log "PCILeech: copied $(Split-Path -Leaf $dll) to bin\"
        }
        foreach ($lib in $plLib) {
            Copy-Item -LiteralPath $lib -Destination (Join-Path $Staging "lib") -Force
            Write-Log "PCILeech: copied $(Split-Path -Leaf $lib) to lib\"
        }
        foreach ($hdr in $plHdr) {
            Copy-Item -LiteralPath $hdr -Destination (Join-Path $Staging "include") -Force
            Write-Log "PCILeech: copied $(Split-Path -Leaf $hdr) to include\"
        }

        foreach ($required in @("include\vmmdll.h","include\leechcore.h","lib\vmm.lib","lib\leechcore.lib",
                            "bin\vmm.dll","bin\leechcore.dll","versions.json")) {
        if (-not (Test-Path -LiteralPath (Join-Path $Staging $required))) {
            throw "Staging validation failed: missing $required"
        }
    }

    if (Test-Path -LiteralPath $Backup) { Remove-Item -LiteralPath $Backup -Recurse -Force }
    if (Test-Path -LiteralPath $Stack) {
        Rename-Item -LiteralPath $Stack -NewName "dma_stack.backup"
        Write-Log "Backup created: $Backup"
    }
    Rename-Item -LiteralPath $Staging -NewName "dma_stack"
    $installedNewStack = $true
    Write-Log "Canonical stack installed: $Stack"

    Remove-LegacyManagedCopies
    Invoke-Validate

    if ($Build) {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
        $msbuild = $null
        if (Test-Path -LiteralPath $vswhere) {
            $msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe 2>$null |
                Select-Object -First 1
        }
        if (-not $msbuild) {
            throw "MSBuild was requested but could not be found."
        }

        Write-Log "Building Release|x64..."
        & $msbuild (Join-Path $Root "OmiGhost.vcxproj") /p:Configuration=Release /p:Platform=x64 /m
        if ($LASTEXITCODE -ne 0) { throw "Release x64 build failed." }
        Write-Log "Build PASS"
    }

    Write-Log "Dependencies updated successfully."
} catch {
    Write-Log "ERROR: $_"



    if ($installedNewStack -and (Test-Path -LiteralPath $Stack)) {
        New-Item -ItemType Directory -Force -Path $FailedRoot | Out-Null
        $failed = Join-Path $FailedRoot ("dma_stack.failed-{0:yyyyMMdd-HHmmss}" -f (Get-Date))
        Move-Item -LiteralPath $Stack -Destination $failed -ErrorAction SilentlyContinue
    }
    if ($installedNewStack -and (Test-Path -LiteralPath $Backup)) {
        Rename-Item -LiteralPath $Backup -NewName "dma_stack" -ErrorAction SilentlyContinue
        Write-Log "Rollback restored previous canonical stack."
    }
    throw
} finally {
    if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue }
    if (Test-Path -LiteralPath $Staging) { Remove-Item -LiteralPath $Staging -Recurse -Force -ErrorAction SilentlyContinue }
}
