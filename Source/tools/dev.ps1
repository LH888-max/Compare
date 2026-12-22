#Requires -Version 7.0
<#
.SYNOPSIS
    Fast local incremental build & targeted CTest runner (auto-loads vcvars64 + VSLANG=1033 + Qt).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/dev.ps1 -Targets test_comparewindow_ui,Compare -TestRegex "^test_comparewindow_ui$"
#>
[CmdletBinding()]
param(
    [string]$BuildDir = '',
    [string]$Targets = '',
    [string]$TestRegex = '',
    [string]$QtPrefix = '',
    [int]$Jobs = 0,
    [switch]$Offscreen = $true
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $repoRoot '_build\gate-check'
}
if ($Jobs -le 0) {
    $Jobs = [Math]::Max(2, [Math]::Min(6, [Environment]::ProcessorCount))
}

function Resolve-QtPrefixLocal([string]$Requested) {
    $candidates = [System.Collections.Generic.List[string]]::new()
    if (-not [string]::IsNullOrWhiteSpace($Requested)) { $candidates.Add($Requested.Trim()) }
    if (-not [string]::IsNullOrWhiteSpace($env:Qt6_DIR)) { $candidates.Add($env:Qt6_DIR.Trim()) }
    if (-not [string]::IsNullOrWhiteSpace($env:CMAKE_PREFIX_PATH)) {
        foreach ($e in ($env:CMAKE_PREFIX_PATH -split ';')) {
            if (-not [string]::IsNullOrWhiteSpace($e)) { $candidates.Add($e.Trim()) }
        }
    }
    foreach ($base in @('C:\Qt', 'D:\Qt', 'E:\Qt')) {
        if (Test-Path -LiteralPath $base) {
            Get-ChildItem -LiteralPath $base -Directory -Filter '6.8*' -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending |
                ForEach-Object { Join-Path $_.FullName 'msvc2022_64' } |
                Where-Object { Test-Path -LiteralPath (Join-Path $_ 'lib\cmake\Qt6\Qt6Config.cmake') } |
                ForEach-Object { $candidates.Add($_) }
        }
    }
    foreach ($c in ($candidates | Select-Object -Unique)) {
        if (Test-Path -LiteralPath (Join-Path $c 'lib\cmake\Qt6\Qt6Config.cmake') -PathType Leaf) {
            return $c
        }
    }
    throw '未找到 Qt 6.8.x 路径，请通过 -QtPrefix、$env:Qt6_DIR 或 $env:CMAKE_PREFIX_PATH 指定。'
}

$qtRoot = Resolve-QtPrefixLocal $QtPrefix
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vcvars = ''
if (Test-Path -LiteralPath $vswhere) {
    $vsPath = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
    if ($vsPath) {
        $cand = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
        if (Test-Path -LiteralPath $cand) { $vcvars = $cand }
    }
}

$env:VSLANG = '1033'
$env:PATH = "C:\Qt\Tools\Ninja;C:\Program Files\CMake\bin;$qtRoot\bin;$env:PATH"

$buildCmd = "cmake --build `"$BuildDir`""
$targetList = @($Targets -split ',' | ForEach-Object { $_.Trim() } | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
if ($targetList.Count -gt 0) {
    $buildCmd += ' --target ' + ($targetList -join ' ')
}

if ($vcvars -and -not $env:VSCMD_VER) {
    & cmd.exe /c "`"$vcvars`" >nul && $buildCmd"
} else {
    & cmd.exe /c "$buildCmd"
}
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

if (-not [string]::IsNullOrWhiteSpace($TestRegex)) {
    if ($Offscreen) { $env:QT_QPA_PLATFORM = 'offscreen' }
    & ctest --test-dir $BuildDir -j $Jobs -R $TestRegex --output-on-failure --timeout 180
    exit $LASTEXITCODE
}
exit 0
