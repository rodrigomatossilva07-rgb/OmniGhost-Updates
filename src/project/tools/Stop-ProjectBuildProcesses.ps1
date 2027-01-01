[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectDir,

    [ValidateRange(1, 120)]
    [int]$TimeoutSeconds = 20
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path -LiteralPath $ProjectDir).ProviderPath.TrimEnd('\')
$rootPattern = [regex]::Escape($root) + '(?=$|[\\/"\s])'
$buildTools = @(
    'cmake.exe', 'msbuild.exe', 'msbuildtaskhost.exe', 'cl.exe',
    'link.exe', 'lib.exe', 'rc.exe', 'mt.exe', 'cvtres.exe',
    'mspdbsrv.exe', 'mspdbcmf.exe', 'ninja.exe', 'nmake.exe',
    'ctest.exe', 'cpack.exe', 'dotnet.exe', 'vctip.exe'
)
$shells = @('cmd.exe', 'powershell.exe', 'pwsh.exe')
$buildCommandPattern = '(?i)(?:\bbuild\.bat\b|[\\/]src[\\/]project[\\/]tools[\\/][^"\r\n]+\.ps1\b)'

function Get-BuildTargets {
    $snapshot = @(Get-CimInstance -ClassName Win32_Process)
    $byId = @{}
    foreach ($entry in $snapshot) { $byId[[int]$entry.ProcessId] = $entry }

    # Protect this invocation and the terminal that launched it.
    $protected = New-Object 'System.Collections.Generic.HashSet[int]'
    $ancestor = [int]$PID
    while ($ancestor -gt 0 -and $protected.Add($ancestor)) {
        if (-not $byId.ContainsKey($ancestor)) { break }
        $ancestor = [int]$byId[$ancestor].ParentProcessId
    }

    $selected = New-Object 'System.Collections.Generic.HashSet[int]'
    foreach ($entry in $snapshot) {
        $id = [int]$entry.ProcessId
        if ($id -le 4 -or $protected.Contains($id)) { continue }
        $name = [string]$entry.Name
        $command = ([string]$entry.CommandLine).Replace('/', '\')
        $executable = [string]$entry.ExecutablePath
        $referencesRoot = $command -match $rootPattern -or $executable -match $rootPattern

        $isProjectExe = $name -ieq 'OmniGhost.exe'
        $isProjectTool = $referencesRoot -and ($name -in $buildTools)
        $isProjectBuildShell = $referencesRoot -and ($name -in $shells) -and ($command -match $buildCommandPattern)
        if ($isProjectExe -or $isProjectTool -or $isProjectBuildShell) {
            [void]$selected.Add($id)
        }
    }

    # Compiler workers often omit the project path from their own arguments.
    # Only inherit membership from a verified older parent in this build tree.
    do {
        $changed = $false
        foreach ($entry in $snapshot) {
            $id = [int]$entry.ProcessId
            $parentId = [int]$entry.ParentProcessId
            if ($id -le 4 -or $protected.Contains($id) -or $selected.Contains($id)) { continue }
            if (-not $selected.Contains($parentId) -or -not $byId.ContainsKey($parentId)) { continue }
            $parent = $byId[$parentId]
            if ($null -eq $parent.CreationDate -or $null -eq $entry.CreationDate -or $parent.CreationDate -gt $entry.CreationDate) { continue }
            if ($selected.Add($id)) { $changed = $true }
        }
    } while ($changed)

    # Stop parent processes before their children so they cannot create new workers.
    return @($snapshot | Where-Object { $selected.Contains([int]$_.ProcessId) } | Sort-Object CreationDate)
}

$deadline = [DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
$stopped = 0

do {
    $targets = @(Get-BuildTargets)
    if ($targets.Count -eq 0) {
        Write-Host "[OK] Processos anteriores do OmniGhost encerrados ($stopped)."
        exit 0
    }

    foreach ($entry in $targets) {
        $id = [int]$entry.ProcessId
        # Recheck the process identity so a recycled PID is never terminated.
        $current = Get-CimInstance -ClassName Win32_Process -Filter "ProcessId = $id"
        if ($null -eq $current -or $null -eq $entry.CreationDate -or $current.CreationDate -ne $entry.CreationDate) { continue }
        if ($PSCmdlet.ShouldProcess("$($entry.Name) (PID $id)", 'Encerrar processo do OmniGhost')) {
            try {
                Stop-Process -Id $id -Force -ErrorAction Stop
                $stopped++
                Write-Host "[OK] Encerrado: $($entry.Name) (PID $id)."
            } catch {
                if (Get-Process -Id $id -ErrorAction SilentlyContinue) {
                    Write-Warning "Nao foi possivel encerrar $($entry.Name) (PID ${id}): $($_.Exception.Message)"
                }
            }
        }
    }

    if ($WhatIfPreference) { exit 0 }
    Start-Sleep -Milliseconds 300
} while ([DateTime]::UtcNow -lt $deadline)

$remaining = @(Get-BuildTargets)
if ($remaining.Count -gt 0) {
    foreach ($entry in $remaining) { Write-Warning "Processo ainda ativo: $($entry.Name) (PID $($entry.ProcessId))." }
    Write-Error 'Ainda existem processos do OmniGhost em execucao.'
    exit 1
}

Write-Host "[OK] Processos anteriores do OmniGhost encerrados ($stopped)."
exit 0
