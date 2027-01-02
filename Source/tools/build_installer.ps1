#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RuntimeDir,

    [Parameter(Mandatory = $true)]
    [string]$OutputDir,

    [string]$IsccPath,
    [string]$AppIdOverride,
    [switch]$E2ESandbox,
    [string]$SignCertThumbprint = $env:BFC_SIGN_CERT_SHA1,
    [string]$SignPfxPath = $env:BFC_SIGN_PFX_PATH,
    [string]$SignPfxPassword = $env:BFC_SIGN_PFX_PASSWORD,
    [string]$SignTimestampUrl = $(if ($env:BFC_SIGN_TIMESTAMP_URL) { $env:BFC_SIGN_TIMESTAMP_URL } else { 'http://timestamp.digicert.com' }),
    [string]$SignToolCommand = $env:BFC_SIGNTOOL_CMD
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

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
    $IsccPath = Resolve-BfcIscc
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

$signScript = Join-Path $PSScriptRoot 'sign_artifacts.ps1'
$hasSignConfig = (-not $E2ESandbox) -and (
    (-not [string]::IsNullOrWhiteSpace($SignToolCommand)) `
    -or (-not [string]::IsNullOrWhiteSpace($SignCertThumbprint)) `
    -or (-not [string]::IsNullOrWhiteSpace($SignPfxPath))
)
if ($hasSignConfig -and (Test-Path -LiteralPath $signScript -PathType Leaf)) {
    $binTargets = @('Compare.exe', 'Compare.com', 'CompareShellExt.dll') |
        ForEach-Object { Join-Path $resolvedRuntime $_ } |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }
    & $signScript -Files $binTargets -CertThumbprint $SignCertThumbprint -PfxPath $SignPfxPath -PfxPassword $SignPfxPassword -TimestampUrl $SignTimestampUrl -SignToolCommand $SignToolCommand
    if ($LASTEXITCODE -ne 0) {
        throw "运行时二进制 Authenticode 签名失败，退出码 $LASTEXITCODE"
    }
}

$isccArgs = [System.Collections.Generic.List[string]]::new()
$isccArgs.Add('/Qp')
$isccArgs.Add("/DMyAppVersion=$versionNumeric")
$isccArgs.Add("/DMyAppVersionLabel=$versionLabel")
$isccArgs.Add("/DMyAppBuild=$buildId")
$isccArgs.Add("/DMyRuntimeDir=$resolvedRuntime")
$isccArgs.Add("/DMyIconFile=$iconFile")
$isccArgs.Add("/DMyOutputDir=$resolvedOutput")
$isccArgs.Add("/DMyOutputBaseFilename=$baseName")
if (-not [string]::IsNullOrWhiteSpace($AppIdOverride)) {
    $rawId = $AppIdOverride.Trim()
    $escapedId = if ($rawId.StartsWith('{')) { '{' + $rawId } else { $rawId }
    $isccArgs.Add("/DMyAppId=$escapedId")
    $isccArgs.Add("/DMyAppIdRaw=$rawId")
}
if ($E2ESandbox) {
    $isccArgs.Add('/DMyE2ESandbox=1')
}
if ($hasSignConfig -and -not [string]::IsNullOrWhiteSpace($SignToolCommand)) {
    $isccArgs.Add("/Sbfc_sign=$SignToolCommand")
    $isccArgs.Add('/DMySignTool=bfc_sign')
}
$isccArgs.Add($issFile)

& $IsccPath @isccArgs
if ($LASTEXITCODE -ne 0) {
    throw "ISCC.exe 打包失败，退出码 $LASTEXITCODE"
}
if (-not (Test-Path -LiteralPath $installerExe -PathType Leaf)) {
    throw "安装包未生成：$installerExe"
}

if ($hasSignConfig -and (Test-Path -LiteralPath $signScript -PathType Leaf)) {
    & $signScript -Files @($installerExe) -CertThumbprint $SignCertThumbprint -PfxPath $SignPfxPath -PfxPassword $SignPfxPassword -TimestampUrl $SignTimestampUrl -SignToolCommand $SignToolCommand
    if ($LASTEXITCODE -ne 0) {
        throw "安装包 Authenticode 签名失败，退出码 $LASTEXITCODE"
    }
}

$item = Get-Item -LiteralPath $installerExe
$hash = (Get-FileHash -LiteralPath $installerExe -Algorithm SHA256).Hash
$hashFile = Join-Path $resolvedOutput 'INSTALLER_SHA256.txt'
Set-Content -LiteralPath $hashFile -Value ("$hash  $($item.Length)  $($item.Name)") -Encoding utf8

Write-Output "RESULT=INSTALLER_READY; installer=$installerExe; bytes=$($item.Length); sha256=$hash; signed=$hasSignConfig"
