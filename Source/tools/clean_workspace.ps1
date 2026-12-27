#Requires -Version 7.0
<#
.SYNOPSIS
    Fast, safe multi-threaded workspace cleanup for rebuildable directories (_build, _install, _staging_*).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/clean_workspace.ps1
    pwsh -NoProfile -File Source/tools/clean_workspace.ps1 -Scope Build -DryRun
#>
[CmdletBinding()]
param(
    [ValidateSet('All', 'Build', 'Install', 'Staging')]
    [string]$Scope = 'All',
    [int]$Threads = 0,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
if ($Threads -le 0) {
    $Threads = [Math]::Max(4, [Math]::Min(16, [Environment]::ProcessorCount))
}

$targets = [System.Collections.Generic.List[string]]::new()
if ($Scope -in @('All', 'Build')) {
    $p = Join-Path $repoRoot '_build'
    if (Test-Path -LiteralPath $p -PathType Container) { $targets.Add($p) }
}
if ($Scope -in @('All', 'Install')) {
    $p = Join-Path $repoRoot '_install'
    if (Test-Path -LiteralPath $p -PathType Container) { $targets.Add($p) }
}
if ($Scope -in @('All', 'Staging')) {
    foreach ($d in @(Get-ChildItem -LiteralPath $repoRoot -Directory -Filter '_staging_*' -ErrorAction SilentlyContinue)) {
        $targets.Add($d.FullName)
    }
}

if ($targets.Count -eq 0) {
    Write-Output "RESULT=CLEAN_OK; scope=$Scope; removed=0; elapsedMs=0"
    exit 0
}

if ($DryRun) {
    foreach ($t in $targets) { Write-Output "[DryRun] WOULD_REMOVE: $t" }
    Write-Output "RESULT=CLEAN_DRYRUN; scope=$Scope; count=$($targets.Count)"
    exit 0
}

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$robo = Join-Path $env:SystemRoot 'System32\robocopy.exe'
$emptyDir = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_empty_" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $emptyDir -Force | Out-Null

try {
    foreach ($t in $targets) {
        # Safety invariant: never touch anything outside repoRoot or outside whitelisted rebuildable names.
        $leaf = Split-Path $t -Leaf
        if ($leaf -notin @('_build', '_install') -and -not $leaf.StartsWith('_staging_')) {
            throw "拒绝清理非白名单目录：$t"
        }
        if (Test-Path -LiteralPath $robo -PathType Leaf) {
            $null = & $robo $emptyDir $t /MIR /MT:$Threads /NFL /NDL /NJH /NJS /NP /R:1 /W:1
            if ($LASTEXITCODE -ge 8) {
                throw "robocopy 清空目录失败（exit=$LASTEXITCODE）：$t"
            }
        }
        Remove-Item -LiteralPath $t -Recurse -Force
        Write-Output "REMOVED: $leaf"
    }
} finally {
    Remove-Item -LiteralPath $emptyDir -Recurse -Force -ErrorAction SilentlyContinue
}

$sw.Stop()
Write-Output ("RESULT=CLEAN_OK; scope={0}; removed={1}; elapsedMs={2}" -f $Scope, $targets.Count, $sw.ElapsedMilliseconds)
exit 0
