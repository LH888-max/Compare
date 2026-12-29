#Requires -Version 7.0
<#
.SYNOPSIS
    Synchronize and verify Scoop and Winget package manifests (version, URLs, ReleaseDate, and SHA-256).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/sync_package_manifests.ps1 -CheckOnly
    pwsh -NoProfile -File Source/tools/sync_package_manifests.ps1 -ReleaseDir Final_Releases/v9.1.0_20261230_120000
    pwsh -NoProfile -File Source/tools/sync_package_manifests.ps1 -InstallerSha256 <HEX> -PortableSha256 <HEX>
#>
[CmdletBinding()]
param(
    [switch]$CheckOnly,
    [switch]$RequirePortableHash,
    [string]$ReleaseDir = '',
    [string]$InstallerSha256 = '',
    [string]$PortableSha256 = '',
    [string]$ReleaseDate = ''
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent

$versionFile = Join-Path $sourceDir 'VERSION.txt'
$versionText = Get-Content -LiteralPath $versionFile -Raw -Encoding utf8
if ($versionText -notmatch '(?m)^Software-Version:\s*(v(\d+\.\d+\.\d+))\r?$') {
    throw 'VERSION.txt 版本号无效（需符合 vX.Y.Z）。'
}
$versionLabel = $Matches[1]
$versionNum = $Matches[2]
if ($versionText -notmatch '(?m)^Build:\s*(\d{8}_\d{6})\r?$') {
    throw 'VERSION.txt 构建号无效。'
}
$buildId = $Matches[1]

$scoopPath = Join-Path $sourceDir 'packaging\scoop\compare.json'
$wingetVersionPath = Join-Path $sourceDir 'packaging\winget\LiHao.Compare.yaml'
$wingetInstallerPath = Join-Path $sourceDir 'packaging\winget\LiHao.Compare.installer.yaml'
$wingetLocaleEnPath = Join-Path $sourceDir 'packaging\winget\LiHao.Compare.locale.en-US.yaml'
$wingetLocaleZhPath = Join-Path $sourceDir 'packaging\winget\LiHao.Compare.locale.zh-CN.yaml'

$expectedInstallerUrl = "https://github.com/LH888-max/Compare/releases/download/$versionLabel/Compare_${versionLabel}_Setup_x64.exe"
$expectedPortableUrl = "https://github.com/LH888-max/Compare/releases/download/$versionLabel/Compare_${versionLabel}_Portable_x64.zip"
$expectedNotesUrl = "https://github.com/LH888-max/Compare/releases/tag/$versionLabel"

function Test-Sha256Hex([string]$Value) {
    return (-not [string]::IsNullOrWhiteSpace($Value)) -and ($Value -match '^[A-Fa-f0-9]{64}$')
}

function Read-InstallerHashFromDir([string]$DirPath) {
    if ([string]::IsNullOrWhiteSpace($DirPath)) { return '' }
    $hashFile = Join-Path $DirPath 'INSTALLER_SHA256.txt'
    if (-not (Test-Path -LiteralPath $hashFile -PathType Leaf)) { return '' }
    $line = (Get-Content -LiteralPath $hashFile -Raw -Encoding utf8).Trim()
    if ($line -match '^([A-Fa-f0-9]{64})\s+\d+\s+(.+)$') {
        return $Matches[1].ToUpperInvariant()
    }
    return ''
}

function Read-PortableHashFromDir([string]$DirPath) {
    if ([string]::IsNullOrWhiteSpace($DirPath)) { return '' }
    $zipName = "Compare_${versionLabel}_Portable_x64.zip"
    $zipPath = Join-Path $DirPath $zipName
    if (Test-Path -LiteralPath $zipPath -PathType Leaf) {
        return (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    $sumsFile = Join-Path $DirPath 'SHA256SUMS.txt'
    if (Test-Path -LiteralPath $sumsFile -PathType Leaf) {
        foreach ($ln in [System.IO.File]::ReadLines($sumsFile)) {
            if ($ln -match "^\s*([A-Fa-f0-9]{64})\s+\*?$([regex]::Escape($zipName))\s*$") {
                return $Matches[1].ToLowerInvariant()
            }
        }
    }
    return ''
}

if ([string]::IsNullOrWhiteSpace($ReleaseDir)) {
    $candidateDir = Join-Path $repoRoot ("Final_Releases\${versionLabel}_${buildId}")
    if (Test-Path -LiteralPath $candidateDir -PathType Container) {
        $ReleaseDir = $candidateDir
    }
}

$resolvedInstallerSha = if (-not [string]::IsNullOrWhiteSpace($InstallerSha256)) {
    $InstallerSha256.Trim().ToUpperInvariant()
} else {
    Read-InstallerHashFromDir $ReleaseDir
}
$resolvedPortableSha = if (-not [string]::IsNullOrWhiteSpace($PortableSha256)) {
    $PortableSha256.Trim().ToLowerInvariant()
} else {
    Read-PortableHashFromDir $ReleaseDir
}

if (-not $CheckOnly) {
    if (-not [string]::IsNullOrWhiteSpace($resolvedInstallerSha) -and -not (Test-Sha256Hex $resolvedInstallerSha)) {
        throw "InstallerSha256 格式无效（需为 64 位十六进制）：$resolvedInstallerSha"
    }
    if (-not [string]::IsNullOrWhiteSpace($resolvedPortableSha) -and -not (Test-Sha256Hex $resolvedPortableSha)) {
        throw "PortableSha256 格式无效（需为 64 位十六进制）：$resolvedPortableSha"
    }
    if ([string]::IsNullOrWhiteSpace($ReleaseDate)) {
        $ReleaseDate = "{0}-{1}-{2}" -f $buildId.Substring(0, 4), $buildId.Substring(4, 2), $buildId.Substring(6, 2)
    }

    # 1. Scoop manifest (JSON UTF-8 no BOM)
    $scoopRaw = Get-Content -LiteralPath $scoopPath -Raw -Encoding utf8
    $scoopRaw = [regex]::Replace($scoopRaw, '("version"\s*:\s*")[^"]+(")', "`${1}$versionNum`${2}")
    $scoopRaw = [regex]::Replace(
        $scoopRaw,
        '("url"\s*:\s*"https://github\.com/LH888-max/Compare/releases/download/)v[^/]+/Compare_v[^"]+_Portable_x64\.zip(")',
        "`${1}$versionLabel/Compare_${versionLabel}_Portable_x64.zip`${2}")
    if (-not [string]::IsNullOrWhiteSpace($resolvedPortableSha)) {
        $scoopRaw = [regex]::Replace($scoopRaw, '("hash"\s*:\s*")[^"]+(")', "`${1}$resolvedPortableSha`${2}")
    }
    [System.IO.File]::WriteAllText($scoopPath, $scoopRaw, [System.Text.UTF8Encoding]::new($false))

    # 2. Winget version manifest
    $wv = Get-Content -LiteralPath $wingetVersionPath -Raw -Encoding utf8
    $wv = [regex]::Replace($wv, '(?m)^(PackageVersion:\s*).*$', "`${1}$versionNum")
    [System.IO.File]::WriteAllText($wingetVersionPath, $wv, [System.Text.UTF8Encoding]::new($false))

    # 3. Winget installer manifest
    $wi = Get-Content -LiteralPath $wingetInstallerPath -Raw -Encoding utf8
    $wi = [regex]::Replace($wi, '(?m)^(PackageVersion:\s*).*$', "`${1}$versionNum")
    $wi = [regex]::Replace($wi, '(?m)^(ReleaseDate:\s*).*$', "`${1}$ReleaseDate")
    $wi = [regex]::Replace($wi, '(?m)^(\s*InstallerUrl:\s*).*$', "`${1}$expectedInstallerUrl")
    if (-not [string]::IsNullOrWhiteSpace($resolvedInstallerSha)) {
        $wi = [regex]::Replace($wi, '(?m)^(\s*InstallerSha256:\s*).*$', "`${1}$resolvedInstallerSha")
    }
    [System.IO.File]::WriteAllText($wingetInstallerPath, $wi, [System.Text.UTF8Encoding]::new($false))

    # 4. Winget locale manifests (en-US & zh-CN)
    foreach ($lp in @($wingetLocaleEnPath, $wingetLocaleZhPath)) {
        $lt = Get-Content -LiteralPath $lp -Raw -Encoding utf8
        $lt = [regex]::Replace($lt, '(?m)^(PackageVersion:\s*).*$', "`${1}$versionNum")
        $lt = [regex]::Replace($lt, '(?m)^(ReleaseNotesUrl:\s*).*$', "`${1}$expectedNotesUrl")
        [System.IO.File]::WriteAllText($lp, $lt, [System.Text.UTF8Encoding]::new($false))
    }
}

# Verification pass (always runs)
$issues = [System.Collections.Generic.List[string]]::new()
$scoopJson = Get-Content -LiteralPath $scoopPath -Raw -Encoding utf8 | ConvertFrom-Json
if ($scoopJson.version -cne $versionNum) {
    $issues.Add("Scoop version 不一致：期望 $versionNum，实际 '$($scoopJson.version)'")
}
if ($scoopJson.architecture.'64bit'.url -cne $expectedPortableUrl) {
    $issues.Add("Scoop 64bit.url 不一致：期望 $expectedPortableUrl，实际 '$($scoopJson.architecture.'64bit'.url)'")
}
$scoopHash = [string]$scoopJson.architecture.'64bit'.hash
$scoopHashIsPlaceholder = ($scoopHash -eq 'REPLACE_WITH_SHA256_FROM_RELEASE_SHA256SUMS')
if (-not (Test-Sha256Hex $scoopHash)) {
    if ($RequirePortableHash -or (-not $scoopHashIsPlaceholder)) {
        $issues.Add("Scoop 64bit.hash 必须为 64 位 SHA-256（实际：'$scoopHash'）")
    }
} elseif (-not [string]::IsNullOrWhiteSpace($resolvedPortableSha) -and ($scoopHash.ToLowerInvariant() -cne $resolvedPortableSha)) {
    $issues.Add("Scoop 64bit.hash 与便携包实测 SHA-256 不符：清单=$scoopHash，实测=$resolvedPortableSha")
}

$wvText = Get-Content -LiteralPath $wingetVersionPath -Raw -Encoding utf8
if ($wvText -notmatch "(?m)^PackageVersion:\s*$([regex]::Escape($versionNum))\r?$") {
    $issues.Add("Winget version manifest PackageVersion 不一致（期望 $versionNum）")
}

$wiText = Get-Content -LiteralPath $wingetInstallerPath -Raw -Encoding utf8
if ($wiText -notmatch "(?m)^PackageVersion:\s*$([regex]::Escape($versionNum))\r?$") {
    $issues.Add("Winget installer manifest PackageVersion 不一致（期望 $versionNum）")
}
if ($wiText -notmatch "(?m)^\s*InstallerUrl:\s*$([regex]::Escape($expectedInstallerUrl))\r?$") {
    $issues.Add("Winget installer manifest InstallerUrl 不一致（期望 $expectedInstallerUrl）")
}
if ($wiText -match '(?m)^\s*InstallerSha256:\s*([A-Fa-f0-9]+)\r?$') {
    $manifestInstallerSha = $Matches[1].ToUpperInvariant()
    if (-not (Test-Sha256Hex $manifestInstallerSha)) {
        $issues.Add("Winget InstallerSha256 格式无效：'$manifestInstallerSha'")
    } elseif (-not [string]::IsNullOrWhiteSpace($resolvedInstallerSha) -and ($manifestInstallerSha -cne $resolvedInstallerSha)) {
        $issues.Add("Winget InstallerSha256 与发布目录 INSTALLER_SHA256.txt 不符：清单=$manifestInstallerSha，实测=$resolvedInstallerSha")
    }
} else {
    $issues.Add('Winget installer manifest 缺少有效 InstallerSha256')
}

foreach ($lp in @($wingetLocaleEnPath, $wingetLocaleZhPath)) {
    $lt = Get-Content -LiteralPath $lp -Raw -Encoding utf8
    $name = Split-Path $lp -Leaf
    if ($lt -notmatch "(?m)^PackageVersion:\s*$([regex]::Escape($versionNum))\r?$") {
        $issues.Add("Winget $name PackageVersion 不一致（期望 $versionNum）")
    }
    if ($lt -notmatch "(?m)^ReleaseNotesUrl:\s*$([regex]::Escape($expectedNotesUrl))\r?$") {
        $issues.Add("Winget $name ReleaseNotesUrl 不一致（期望 $expectedNotesUrl）")
    }
}

if ($issues.Count -gt 0) {
    foreach ($e in $issues) { Write-Error $e }
    throw "Scoop/Winget 清单校验失败（$($issues.Count) 项问题）。"
}

$scoopHashState = if (Test-Sha256Hex $scoopHash) { 'verified' } else { 'pending_portable_zip' }
Write-Output "RESULT=PACKAGE_MANIFESTS_OK; version=$versionLabel; wingetSha256=verified; scoopHash=$scoopHashState"
