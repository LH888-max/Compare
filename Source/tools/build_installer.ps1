#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RuntimeDir,

    [Parameter(Mandatory = $true)]
    [string]$OutputDir,

    [string]$IsccPath
)

$ErrorActionPreference = 'Stop'

$sourceDir = Split-Path $PSScriptRoot -Parent
$versionFile = Join-Path $sourceDir 'VERSION.txt'
$versionText = Get-Content -LiteralPath $versionFile -Raw -Encoding utf8
if ($versionText -notmatch '(?m)^Software-Version: (v(\d+\.\d+\.\d+))\r?$') {
    throw 'VERSION.txt 版本号无效（需符合 SemVer 格式，如 v6.0.0）。'
}
$versionLabel = $Matches[1]
$versionNumeric = $Matches[2]
if ($versionText -notmatch '(?m)^Build: (\d{8}_\d{6})\r?$') {
    throw 'VERSION.txt 构建号无效。'
}
$buildId = $Matches[1]

$resolvedRuntime = (Resolve-Path -LiteralPath $RuntimeDir).Path
if (-not (Test-Path -LiteralPath (Join-Path $resolvedRuntime 'Compare.exe') -PathType Leaf)) {
    throw "运行目录缺少 Compare.exe：$resolvedRuntime"
}

if (-not $IsccPath) {
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        'C:\Program Files (x86)\Inno Setup 6\ISCC.exe',
        'C:\Program Files\Inno Setup 6\ISCC.exe'
    )
    $IsccPath = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (-not $IsccPath) {
        $cmd = Get-Command 'ISCC.exe' -ErrorAction SilentlyContinue
        if ($cmd) {
            $IsccPath = $cmd.Source
        }
    }
}
if (-not $IsccPath -or -not (Test-Path -LiteralPath $IsccPath -PathType Leaf)) {
    throw '未找到 Inno Setup 6 编译器 ISCC.exe；请安装 JRSoftware.InnoSetup。'
}

$issFile = Join-Path $sourceDir 'installer\Compare.iss'
$iconFile = Join-Path $sourceDir 'assets\app_icon.ico'
if (-not (Test-Path -LiteralPath $issFile -PathType Leaf)) {
    throw "找不到 Inno Setup 脚本：$issFile"
}
if (-not (Test-Path -LiteralPath $iconFile -PathType Leaf)) {
    throw "找不到应用图标：$iconFile"
}

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$resolvedOutput = (Resolve-Path -LiteralPath $OutputDir).Path
$baseName = "Compare_${versionLabel}_Setup_x64"
$installerExe = Join-Path $resolvedOutput ($baseName + '.exe')
if (Test-Path -LiteralPath $installerExe) {
    Remove-Item -LiteralPath $installerExe -Force
}

$isccArgs = @(
    '/Qp',
    "/DMyAppVersion=$versionNumeric",
    "/DMyAppVersionLabel=$versionLabel",
    "/DMyAppBuild=$buildId",
    "/DMyRuntimeDir=$resolvedRuntime",
    "/DMyIconFile=$iconFile",
    "/DMyOutputDir=$resolvedOutput",
    "/DMyOutputBaseFilename=$baseName",
    $issFile
)

& $IsccPath @isccArgs
if ($LASTEXITCODE -ne 0) {
    throw "ISCC.exe 打包失败，退出码 $LASTEXITCODE"
}
if (-not (Test-Path -LiteralPath $installerExe -PathType Leaf)) {
    throw "安装包未生成：$installerExe"
}

$item = Get-Item -LiteralPath $installerExe
$hash = (Get-FileHash -LiteralPath $installerExe -Algorithm SHA256).Hash
$hashFile = Join-Path $resolvedOutput 'INSTALLER_SHA256.txt'
Set-Content -LiteralPath $hashFile -Value ("$hash  $($item.Length)  $($item.Name)") -Encoding utf8

Write-Output "RESULT=INSTALLER_READY; installer=$installerExe; bytes=$($item.Length); sha256=$hash"
