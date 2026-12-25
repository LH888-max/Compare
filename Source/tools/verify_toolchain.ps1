#Requires -Version 7.0

[CmdletBinding()]
param(
    [switch]$AllowMissingImageFormats
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force
$missing = New-Object System.Collections.Generic.List[string]

function Report([string]$name, [bool]$ok, [string]$detail) {
    $state = if ($ok) { 'OK' } else { 'MISSING' }
    Write-Output ("[{0}] {1}: {2}" -f $state, $name, $detail)
    if (-not $ok) {
        $missing.Add($name)
    }
}

$powerShellScriptIssues = New-Object System.Collections.Generic.List[string]
$powerShellScripts = @(Get-ChildItem -LiteralPath $PSScriptRoot -File | Where-Object { $_.Extension -in @('.ps1', '.psm1') })
foreach ($script in $powerShellScripts) {
    $content = Get-Content -LiteralPath $script.FullName -Raw
    if ($content -notmatch '(?im)^\s*#Requires\s+-Version\s+7(?:\.0)?\s*$') {
        $powerShellScriptIssues.Add("$($script.Name)：缺少 PowerShell 7 版本要求")
    }
    if ($content -match '(?i)\bpowershell\.exe\b|#Requires\s+-Version\s+5(?:\.1)?') {
        $powerShellScriptIssues.Add("$($script.Name)：仍包含 Windows PowerShell 5.1 入口")
    }
    try {
        $null = [ScriptBlock]::Create($content)
    }
    catch {
        $powerShellScriptIssues.Add("$($script.Name)：语法解析失败：$($_.Exception.Message)")
    }
}
$powerShellScriptDetail = if ($powerShellScriptIssues.Count -eq 0) {
    "$($powerShellScripts.Count) 个活动脚本均通过 PowerShell 7 语法与旧入口审计"
} else {
    $powerShellScriptIssues -join '；'
}
Report 'PowerShell 7 active scripts' ($powerShellScriptIssues.Count -eq 0) $powerShellScriptDetail

function Get-PeMachine([string]$path) {
    $stream = [System.IO.File]::OpenRead($path)
    try {
        $reader = New-Object System.IO.BinaryReader($stream)
        $stream.Position = 0x3c
        $peOffset = $reader.ReadInt32()
        $stream.Position = $peOffset
        if ($reader.ReadUInt32() -ne 0x00004550) {
            return $null
        }
        return $reader.ReadUInt16()
    } finally {
        $stream.Dispose()
    }
}

$vsPath = Resolve-BfcVsInstallation
$cmakePath = Resolve-BfcCmake -VsPath $vsPath
if ($cmakePath) {
    $cmakeVersion = (& $cmakePath --version | Select-Object -First 1)
    Report 'CMake >= 3.25' ($cmakeVersion -match 'cmake version (3\.(2[5-9]|[3-9][0-9])|[4-9]\.)') ("{0}; {1}" -f $cmakePath, $cmakeVersion)
} else {
    Report 'CMake >= 3.25' $false 'cmake.exe was not found via toolchain_env.psm1'
}

$ninjaPath = Resolve-BfcNinja -VsPath $vsPath
$ninjaVersion = if ($ninjaPath) { (& $ninjaPath --version | Select-Object -First 1) } else { '' }
$ninjaReady = $false
if ($ninjaVersion) {
    $ninjaReady = ([version]$ninjaVersion -ge [version]'1.10.0')
}
Report 'Ninja >= 1.10' $ninjaReady $(if ($ninjaPath) { "{0}; {1}" -f $ninjaPath, $ninjaVersion } else { 'ninja.exe was not found via toolchain_env.psm1' })

Report 'Visual Studio 2022 C++' (-not [string]::IsNullOrWhiteSpace($vsPath)) $(if ($vsPath) { $vsPath } else { 'No VS2022 instance with x64 C++ tools was found' })

$msvcBinDir = Resolve-BfcMsvcBinDir -VsPath $vsPath
$cl = if ($msvcBinDir) { Join-Path $msvcBinDir 'cl.exe' } else { $null }
$clVersion = if ($cl) { [System.Diagnostics.FileVersionInfo]::GetVersionInfo($cl).FileVersion } else { '' }
Report 'MSVC v143 x64' ($clVersion -match '^19\.(3[0-9]|[4-9][0-9])\.') $(if ($cl) { "{0}; {1}" -f $cl, $clVersion } else { 'Hostx64\x64\cl.exe was not found' })

$sdkRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
$rc = $null
$rcVersion = ''
if (Test-Path -LiteralPath $sdkRoot) {
    $rcInfo = Get-ChildItem -LiteralPath $sdkRoot -Recurse -Filter 'rc.exe' -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Directory.Name -eq 'x64' } |
        ForEach-Object {
            $versionText = ([System.Diagnostics.FileVersionInfo]::GetVersionInfo($_.FullName).FileVersion -split ' ')[0]
            [pscustomobject]@{ Path = $_.FullName; Version = [version]$versionText }
        } |
        Sort-Object Version -Descending |
        Select-Object -First 1
    if ($rcInfo) {
        $rc = $rcInfo.Path
        $rcVersion = $rcInfo.Version.ToString()
    }
}
$sdkReady = $false
if ($rcVersion) {
    $sdkReady = ([version]$rcVersion -ge [version]'10.0.19041.0')
}
Report 'Windows SDK >= 10.0.19041 x64' $sdkReady $(if ($rc) { "{0}; {1}" -f $rc, $rcVersion } else { 'x64\rc.exe was not found' })

$qtPrefix = Resolve-BfcQtPrefix -RequireCmakeConfig
$qmake = if ($qtPrefix) { Join-Path $qtPrefix 'bin\qmake.exe' } else { $null }
$qtVersion = if ($qmake -and (Test-Path -LiteralPath $qmake)) { (& $qmake -query QT_VERSION | Select-Object -First 1) } else { '' }
$qtCore = if ($qtPrefix) { Join-Path $qtPrefix 'bin\Qt6Core.dll' } else { $null }
$qtMachine = if ($qtCore -and (Test-Path -LiteralPath $qtCore)) { Get-PeMachine $qtCore } else { $null }
$qtSpec = if ($qmake -and (Test-Path -LiteralPath $qmake)) { (& $qmake -query QMAKE_SPEC | Select-Object -First 1) } else { '' }
$qtReady = $false
if ($qtVersion) {
    $parsedQtVersion = [version]$qtVersion
    $qtReady = ($parsedQtVersion -ge [version]'6.8.0' -and $parsedQtVersion -lt [version]'7.0.0' -and $qtMachine -eq 0x8664 -and $qtSpec -eq 'win32-msvc')
}
Report 'Qt 6.8+ (<7.0) MSVC2022 x64' $qtReady $(if ($qtPrefix) { "{0}; version={1}; PE machine=0x{2:X4}; spec={3}" -f $qtPrefix, $qtVersion, $qtMachine, $qtSpec } else { 'Qt6Config.cmake was not found' })

$core5Compat = if ($qtPrefix) { Join-Path $qtPrefix 'lib\cmake\Qt6Core5Compat\Qt6Core5CompatConfig.cmake' } else { $null }
Report 'Qt 6 Core5Compat' ($core5Compat -and (Test-Path -LiteralPath $core5Compat)) $(if ($core5Compat) { $core5Compat } else { 'A Qt 6.8 prefix was not found' })

$quickComponents = @(
    'Qt6Qml\Qt6QmlConfig.cmake',
    'Qt6Quick\Qt6QuickConfig.cmake',
    'Qt6QuickControls2\Qt6QuickControls2Config.cmake',
    'Qt6QuickWidgets\Qt6QuickWidgetsConfig.cmake',
    'Qt6ShaderTools\Qt6ShaderToolsConfig.cmake'
)
$missingQuickComponents = @($quickComponents | Where-Object {
    -not $qtPrefix -or -not (Test-Path -LiteralPath (Join-Path $qtPrefix (Join-Path 'lib\cmake' $_)))
})
Report 'Qt Quick/QML toolchain' ($missingQuickComponents.Count -eq 0) $(
    if ($qtPrefix) {
        if ($missingQuickComponents.Count -eq 0) { $qtPrefix } else { $missingQuickComponents -join ', ' }
    } else {
        'A Qt 6.8 prefix was not found'
    }
)

$windeployqt = if ($qtPrefix) { Join-Path $qtPrefix 'bin\windeployqt.exe' } else { $null }
Report 'Qt deployment tool' ($windeployqt -and (Test-Path -LiteralPath $windeployqt)) $(if ($windeployqt) { $windeployqt } else { 'A Qt 6.8 prefix was not found' })

$imagePluginDir = if ($qtPrefix) { Join-Path $qtPrefix 'plugins\imageformats' } else { $null }
$webpPlugin = if ($imagePluginDir) { Join-Path $imagePluginDir 'qwebp.dll' } else { $null }
$tiffPlugin = if ($imagePluginDir) { Join-Path $imagePluginDir 'qtiff.dll' } else { $null }
$imagePluginsReady = $webpPlugin -and $tiffPlugin -and (Test-Path -LiteralPath $webpPlugin) -and (Test-Path -LiteralPath $tiffPlugin)
if ($AllowMissingImageFormats -and -not $imagePluginsReady) {
    Write-Output ("[WARNING] Qt Image Formats: {0}; build/test may continue, but release is blocked" -f $(if ($imagePluginDir) { $imagePluginDir } else { 'A Qt 6.8 prefix was not found' }))
} else {
    Report 'Qt Image Formats' $imagePluginsReady $(if ($imagePluginDir) { $imagePluginDir } else { 'A Qt 6.8 prefix was not found' })
}

if ($missing.Count -gt 0) {
    Write-Output ("RESULT=NOT_READY; missing={0}" -f ($missing -join ', '))
    exit 1
}

Write-Output 'RESULT=READY'
exit 0
