#Requires -Version 7.0
<#
.SYNOPSIS
    Single-source version sync & integrity checker across all 5 version files + UTF-8 BOM check on .iss/.isl.
.EXAMPLE
    pwsh -NoProfile -File Source/tools/bump_version.ps1 -CheckOnly
    pwsh -NoProfile -File Source/tools/bump_version.ps1 -Version v7.7.0 -Build 20261224_100000
#>
[CmdletBinding()]
param(
    [string]$Version = '',
    [string]$Build = '',
    [switch]$CheckOnly
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent

$versionTxtPath = Join-Path $sourceDir 'VERSION.txt'
$cmakePath = Join-Path $sourceDir 'CMakeLists.txt'
$appVerPath = Join-Path $sourceDir 'src\core\appversion.h'
$issPath = Join-Path $sourceDir 'installer\Compare.iss'
$appxPath = Join-Path $sourceDir 'shell_ext\AppxManifest.xml'

function Test-Utf8Bom([string]$Path) {
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    return ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
}

function Read-VersionState {
    $vt = Get-Content -LiteralPath $versionTxtPath -Raw -Encoding utf8
    $cm = Get-Content -LiteralPath $cmakePath -Raw -Encoding utf8
    $av = Get-Content -LiteralPath $appVerPath -Raw -Encoding utf8
    $is = Get-Content -LiteralPath $issPath -Raw -Encoding utf8
    $ax = Get-Content -LiteralPath $appxPath -Raw -Encoding utf8

    $s = [ordered]@{}
    $s.VersionTxtVer = if ($vt -match '(?m)^Software-Version:\s*(v\d+\.\d+\.\d+)\r?$') { $Matches[1] } else { '' }
    $s.VersionTxtBuild = if ($vt -match '(?m)^Build:\s*(\d{8}_\d{6})\r?$') { $Matches[1] } else { '' }
    $s.CMakeVer = if ($cm -match 'project\(Compare VERSION (\d+\.\d+\.\d+)\.0 LANGUAGES') { 'v' + $Matches[1] } else { '' }
    $s.HeaderVer = if ($av -match '#define BINARY_FILE_COMPARER_VERSION "(v\d+\.\d+\.\d+)"') { $Matches[1] } else { '' }
    $s.HeaderBuild = if ($av -match '#define BINARY_FILE_COMPARER_BUILD "(\d{8}_\d{6})"') { $Matches[1] } else { '' }
    $s.IssVer = if ($is -match '#define MyAppVersion "(\d+\.\d+\.\d+)"') { 'v' + $Matches[1] } else { '' }
    $s.IssVerLabel = if ($is -match '#define MyAppVersionLabel "(v\d+\.\d+\.\d+)"') { $Matches[1] } else { '' }
    $s.IssBuild = if ($is -match '#define MyAppBuild "(\d{8}_\d{6})"') { $Matches[1] } else { '' }
    $s.IssOutput = if ($is -match '#define MyOutputBaseFilename "Compare_(v\d+\.\d+\.\d+)_Setup_x64"') { $Matches[1] } else { '' }
    $s.AppxVer = if ($ax -match '(?s)<Identity\b[^>]*\bVersion="(\d+\.\d+\.\d+)\.0"') { 'v' + $Matches[1] } else { '' }
    $s.AppxMinVer = if ($ax -match '(?s)<TargetDeviceFamily\b[^>]*\bMinVersion="(\d+\.\d+\.\d+\.\d+)"') { $Matches[1] } else { '' }
    return [pscustomobject]$s
}

if (-not $CheckOnly) {
    if ($Version -cnotmatch '^v(\d+)\.(\d+)\.(\d+)$') {
        throw "版本号格式必须为 vX.Y.Z（实际：'$Version'），或使用 -CheckOnly 仅执行校验。"
    }
    $maj = $Matches[1]
    $min = $Matches[2]
    $pat = $Matches[3]
    $num3 = "$maj.$min.$pat"
    $num4 = "$maj.$min.$pat.0"
    if ([string]::IsNullOrWhiteSpace($Build)) {
        $Build = (Get-Date).ToString('yyyyMMdd_HHmmss')
    }
    if ($Build -cnotmatch '^\d{8}_\d{6}$') {
        throw "构建号格式必须为 YYYYMMDD_HHMMSS（实际：'$Build'）。"
    }

    # 1. Source/VERSION.txt (UTF-8 no BOM)
    $vt = Get-Content -LiteralPath $versionTxtPath -Raw -Encoding utf8
    $vt = [regex]::Replace($vt, '(?m)^Software-Version:.*$', "Software-Version: $Version")
    $vt = [regex]::Replace($vt, '(?m)^Build:.*$', "Build: $Build")
    [System.IO.File]::WriteAllText($versionTxtPath, $vt, [System.Text.UTF8Encoding]::new($false))

    # 2. Source/CMakeLists.txt (UTF-8 no BOM)
    $cm = Get-Content -LiteralPath $cmakePath -Raw -Encoding utf8
    $cm = [regex]::Replace($cm, 'project\(Compare VERSION \d+\.\d+\.\d+\.0 LANGUAGES', "project(Compare VERSION $num4 LANGUAGES")
    [System.IO.File]::WriteAllText($cmakePath, $cm, [System.Text.UTF8Encoding]::new($false))

    # 3. Source/src/core/appversion.h (UTF-8 no BOM)
    $av = Get-Content -LiteralPath $appVerPath -Raw -Encoding utf8
    $av = [regex]::Replace($av, '#define BINARY_FILE_COMPARER_VERSION "[^"]+"', "#define BINARY_FILE_COMPARER_VERSION `"$Version`"")
    $av = [regex]::Replace($av, '#define BINARY_FILE_COMPARER_VERSION_MAJOR \d+', "#define BINARY_FILE_COMPARER_VERSION_MAJOR $maj")
    $av = [regex]::Replace($av, '#define BINARY_FILE_COMPARER_VERSION_MINOR \d+', "#define BINARY_FILE_COMPARER_VERSION_MINOR $min")
    $av = [regex]::Replace($av, '#define BINARY_FILE_COMPARER_VERSION_PATCH \d+', "#define BINARY_FILE_COMPARER_VERSION_PATCH $pat")
    $av = [regex]::Replace($av, '#define BINARY_FILE_COMPARER_BUILD "[^"]+"', "#define BINARY_FILE_COMPARER_BUILD `"$Build`"")
    [System.IO.File]::WriteAllText($appVerPath, $av, [System.Text.UTF8Encoding]::new($false))

    # 4. Source/installer/Compare.iss (UTF-8 WITH BOM mandatory)
    $is = Get-Content -LiteralPath $issPath -Raw -Encoding utf8
    $is = [regex]::Replace($is, '#define MyAppVersion "[^"]+"', "#define MyAppVersion `"$num3`"")
    $is = [regex]::Replace($is, '#define MyAppVersionLabel "[^"]+"', "#define MyAppVersionLabel `"$Version`"")
    $is = [regex]::Replace($is, '#define MyAppBuild "[^"]+"', "#define MyAppBuild `"$Build`"")
    $is = [regex]::Replace($is, '#define MyOutputBaseFilename "Compare_v[^"]+_Setup_x64"', "#define MyOutputBaseFilename `"Compare_${Version}_Setup_x64`"")
    [System.IO.File]::WriteAllText($issPath, $is, [System.Text.UTF8Encoding]::new($true))

    # 5. Source/shell_ext/AppxManifest.xml (UTF-8 no BOM; only update <Identity Version="...">, preserve TargetDeviceFamily MinVersion)
    $ax = Get-Content -LiteralPath $appxPath -Raw -Encoding utf8
    $ax = [regex]::Replace($ax, '(?s)(<Identity\b[^>]*?\bVersion=")\d+\.\d+\.\d+\.\d+(")', "`${1}$num4`${2}")
    [System.IO.File]::WriteAllText($appxPath, $ax, [System.Text.UTF8Encoding]::new($false))

    # 6. Sync Scoop & Winget manifest versions / URLs (SHA-256 filled by package_release.ps1 after installer build)
    $manifestSyncScript = Join-Path $PSScriptRoot 'sync_package_manifests.ps1'
    if (Test-Path -LiteralPath $manifestSyncScript -PathType Leaf) {
        & pwsh -NoProfile -File $manifestSyncScript
        if ($LASTEXITCODE -ne 0) {
            throw "Scoop/Winget 清单版本同步失败，退出码 $LASTEXITCODE"
        }
    }
}

$state = Read-VersionState
$issues = [System.Collections.Generic.List[string]]::new()
$refVer = $state.VersionTxtVer
$refBuild = $state.VersionTxtBuild
if ([string]::IsNullOrWhiteSpace($refVer)) { $issues.Add('VERSION.txt 缺少有效 Software-Version') }
if ([string]::IsNullOrWhiteSpace($refBuild)) { $issues.Add('VERSION.txt 缺少有效 Build') }

foreach ($pair in @(
    @('CMakeLists.txt', $state.CMakeVer),
    @('src/core/appversion.h', $state.HeaderVer),
    @('installer/Compare.iss (MyAppVersion)', $state.IssVer),
    @('installer/Compare.iss (MyAppVersionLabel)', $state.IssVerLabel),
    @('installer/Compare.iss (MyOutputBaseFilename)', $state.IssOutput),
    @('shell_ext/AppxManifest.xml', $state.AppxVer)
)) {
    if ($pair[1] -cne $refVer) {
        $issues.Add("$($pair[0]) 版本不一致：期望 $refVer，实际 '$($pair[1])'")
    }
}
foreach ($pair in @(
    @('src/core/appversion.h', $state.HeaderBuild),
    @('installer/Compare.iss', $state.IssBuild)
)) {
    if ($pair[1] -cne $refBuild) {
        $issues.Add("$($pair[0]) 构建号不一致：期望 $refBuild，实际 '$($pair[1])'")
    }
}
if ($state.AppxMinVer -cne '10.0.19041.0') {
    $issues.Add("shell_ext/AppxManifest.xml TargetDeviceFamily MinVersion 必须为 10.0.19041.0，实际 '$($state.AppxMinVer)'")
}

$installerScripts = Get-ChildItem -LiteralPath (Join-Path $sourceDir 'installer') -File |
    Where-Object { $_.Extension -in @('.iss', '.isl') }
foreach ($f in $installerScripts) {
    if (-not (Test-Utf8Bom $f.FullName)) {
        $issues.Add("安装脚本缺少 UTF-8 BOM：$($f.Name)")
    }
}

if ($issues.Count -gt 0) {
    foreach ($e in $issues) { Write-Error $e }
    throw "版本一致性校验失败（$($issues.Count) 项问题）。"
}

$manifestSyncScript = Join-Path $PSScriptRoot 'sync_package_manifests.ps1'
if (Test-Path -LiteralPath $manifestSyncScript -PathType Leaf) {
    & pwsh -NoProfile -File $manifestSyncScript -CheckOnly | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "Scoop/Winget 清单一致性校验失败（请运行 sync_package_manifests.ps1 校准）。"
    }
}

Write-Output "RESULT=VERSION_SYNC_OK; version=$refVer; build=$refBuild; files=5; bomChecked=$($installerScripts.Count)"
