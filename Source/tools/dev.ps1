#Requires -Version 7.0
<#
.SYNOPSIS
    Fast local incremental configure, build & targeted CTest runner (auto-loads vcvars64 + VSLANG=1033 + Qt + Ninja).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/dev.ps1 -Targets test_apptheme_kit,Compare -TestRegex "^test_apptheme_kit$"
    pwsh -NoProfile -File Source/tools/dev.ps1 -Targets test_textcomparer -Labels core_algorithms
    pwsh -NoProfile -File Source/tools/dev.ps1 -Asan -Targets test_textcomparer -TestRegex "^test_textcomparer$"
#>
[CmdletBinding()]
param(
    [string]$BuildDir = '',
    [string]$Targets = '',
    [string]$TestRegex = '',
    [string]$Labels = '',
    [string]$QtPrefix = '',
    [int]$Jobs = 0,
    [switch]$Configure,
    [switch]$Asan,
    [switch]$NoBuild,
    [switch]$KeepGoing,
    [switch]$Compact,
    [switch]$Offscreen = $true
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = if ($Asan) {
        Join-Path $repoRoot '_build\asan'
    } else {
        Join-Path $repoRoot '_build\gate-check'
    }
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
$wingetSccache = Get-ChildItem -Path (Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages') -Recurse -Filter 'sccache.exe' -ErrorAction SilentlyContinue |
    Select-Object -First 1 -ExpandProperty DirectoryName
$extraPath = @(
    (Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Links'),
    'C:\Qt\Tools\Ninja',
    'C:\Program Files\CMake\bin',
    (Join-Path $qtRoot 'bin')
)
if ($wingetSccache) { $extraPath = @($wingetSccache) + $extraPath }
if ($Asan -and $vsPath) {
    $msvcBin = Get-ChildItem -LiteralPath (Join-Path $vsPath 'VC\Tools\MSVC') -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending |
        ForEach-Object { Join-Path $_.FullName 'bin\Hostx64\x64' } |
        Where-Object { Test-Path -LiteralPath (Join-Path $_ 'clang_rt.asan_dynamic-x86_64.dll') } |
        Select-Object -First 1
    if ($msvcBin) {
        $extraPath += $msvcBin
    }
}
$env:PATH = ($extraPath -join ';') + ';' + $env:PATH

function Invoke-InMsvc([string]$CmdLine, [bool]$CompactOutput = $false) {
    $fullCmd = if ($vcvars -and -not $env:VSCMD_VER) { "`"$vcvars`" >nul && $CmdLine" } else { $CmdLine }
    if (-not $CompactOutput) {
        & cmd.exe /c $fullCmd
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        return
    }
    $lines = @(& cmd.exe /c $fullCmd 2>&1)
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        $warns = @($lines | Where-Object { $_ -match ':\s*warning C\d+' })
        Write-Output ("BUILD_OK (warnings=$($warns.Count))")
        foreach ($w in ($warns | Select-Object -First 20)) { Write-Output $w }
        return
    }
    $filtered = @($lines | Where-Object {
        ($_ -match '^(FAILED:|ninja:|CMake Error|LINK :|fatal error)') -or
        ($_ -match ':\s*(error|warning) C\d+') -or
        ($_ -match ':\s*error LNK\d+')
    })
    foreach ($l in ($filtered | Select-Object -First 60)) { Write-Output $l }
    if ($filtered.Count -eq 0) {
        foreach ($l in ($lines | Select-Object -Last 30)) { Write-Output $l }
    }
    exit $code
}

$cacheFile = Join-Path $BuildDir 'CMakeCache.txt'
if ($Configure -or -not (Test-Path -LiteralPath $cacheFile -PathType Leaf)) {
    $buildType = if ($Asan) { 'RelWithDebInfo' } else { 'Release' }
    $offscreenFlag = if ($Offscreen) { 'ON' } else { 'OFF' }
    $asanFlag = if ($Asan) { 'ON' } else { 'OFF' }
    $pchFlag = if ($Asan) { 'OFF' } else { 'ON' }
    $cfgCmd = "cmake -S `"$sourceDir`" -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=$buildType " +
              "-DBFC_OFFSCREEN_TESTS=$offscreenFlag -DBFC_ENABLE_ASAN=$asanFlag -DBFC_ENABLE_PCH=$pchFlag " +
              "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON `"-DCMAKE_PREFIX_PATH=$qtRoot`""
    Invoke-InMsvc $cfgCmd
}

if (-not $NoBuild) {
    $buildCmd = "cmake --build `"$BuildDir`""
    $targetList = @($Targets -split ',' | ForEach-Object { $_.Trim() } | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    if ($targetList.Count -eq 0 -and -not [string]::IsNullOrWhiteSpace($Labels)) {
        $listed = @(& ctest --test-dir $BuildDir -N -L $Labels)
        $targetList = @($listed | ForEach-Object {
            if ($_ -match '^\s*Test\s+#\d+:\s+(\S+)\s*$') {
                $t = $Matches[1]
                $t = $t -replace '_shard\d+$', ''
                $t = $t -replace '_150$|_200$', ''
                $t
            }
        } | Where-Object { $_ -and $_ -notmatch '^test_(large_file_validation_tool|explorer_integration_script)$' } | Select-Object -Unique)
    }
    if ($targetList.Count -gt 0) {
        $buildCmd += ' --target ' + ($targetList -join ' ')
    }
    if ($KeepGoing) {
        $buildCmd += ' -- -k 0'
    }
    Invoke-InMsvc $buildCmd $Compact.IsPresent
}

if (-not [string]::IsNullOrWhiteSpace($TestRegex) -or -not [string]::IsNullOrWhiteSpace($Labels)) {
    if ($Offscreen) { $env:QT_QPA_PLATFORM = 'offscreen' }
    $ctestArgs = @('--test-dir', $BuildDir, '-j', "$Jobs", '--output-on-failure', '--timeout', '180')
    if (-not [string]::IsNullOrWhiteSpace($TestRegex)) {
        $ctestArgs += @('-R', $TestRegex)
    }
    if (-not [string]::IsNullOrWhiteSpace($Labels)) {
        $ctestArgs += @('-L', $Labels)
    }
    & ctest @ctestArgs
    exit $LASTEXITCODE
}
exit 0
