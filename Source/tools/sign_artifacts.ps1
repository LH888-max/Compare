#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string[]]$Files,

    [string]$CertThumbprint = $env:BFC_SIGN_CERT_SHA1,
    [string]$PfxPath = $env:BFC_SIGN_PFX_PATH,
    [string]$PfxPassword = $env:BFC_SIGN_PFX_PASSWORD,
    [string]$TimestampUrl = $(if ($env:BFC_SIGN_TIMESTAMP_URL) { $env:BFC_SIGN_TIMESTAMP_URL } else { 'http://timestamp.digicert.com' }),
    [string]$SignToolCommand = $env:BFC_SIGNTOOL_CMD,
    [switch]$VerifyOnly
)

$ErrorActionPreference = 'Stop'

function Resolve-BfcSignTool {
    $cmd = Get-Command 'signtool.exe' -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $sdkRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    if (Test-Path -LiteralPath $sdkRoot -PathType Container) {
        $best = Get-ChildItem -LiteralPath $sdkRoot -Recurse -Filter 'signtool.exe' -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Directory.Name -eq 'x64' } |
            Sort-Object FullName -Descending |
            Select-Object -First 1
        if ($best) { return $best.FullName }
    }
    return $null
}

$resolvedFiles = @($Files | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | ForEach-Object {
    if (-not (Test-Path -LiteralPath $_ -PathType Leaf)) {
        throw "待签名文件不存在：$_"
    }
    (Resolve-Path -LiteralPath $_).Path
})
if ($resolvedFiles.Count -eq 0) {
    throw '未提供任何待签名文件。'
}

$hasConfig = (-not [string]::IsNullOrWhiteSpace($SignToolCommand)) `
    -or (-not [string]::IsNullOrWhiteSpace($CertThumbprint)) `
    -or (-not [string]::IsNullOrWhiteSpace($PfxPath))

if (-not $hasConfig -and -not $VerifyOnly) {
    Write-Output ("RESULT=SIGN_SKIPPED_NO_CERT; files={0}" -f $resolvedFiles.Count)
    exit 0
}

$signTool = Resolve-BfcSignTool
if (-not $signTool) {
    throw '未找到 Windows SDK signtool.exe；请安装 Windows 10/11 SDK Signing Tools。'
}

if (-not $VerifyOnly) {
    foreach ($file in $resolvedFiles) {
        if (-not [string]::IsNullOrWhiteSpace($SignToolCommand)) {
            $expanded = $SignToolCommand.Replace('$f', "`"$file`"")
            & pwsh -NoProfile -Command $expanded
            if ($LASTEXITCODE -ne 0) {
                throw "自定义签名命令失败（exit=$LASTEXITCODE）：$file"
            }
        } else {
            $signArgs = [System.Collections.Generic.List[string]]::new()
            $signArgs.Add('sign')
            $signArgs.Add('/fd')
            $signArgs.Add('SHA256')
            if (-not [string]::IsNullOrWhiteSpace($PfxPath)) {
                if (-not (Test-Path -LiteralPath $PfxPath -PathType Leaf)) {
                    throw "PFX 证书文件不存在：$PfxPath"
                }
                $signArgs.Add('/f')
                $signArgs.Add((Resolve-Path -LiteralPath $PfxPath).Path)
                if (-not [string]::IsNullOrWhiteSpace($PfxPassword)) {
                    $signArgs.Add('/p')
                    $signArgs.Add($PfxPassword)
                }
            } else {
                $signArgs.Add('/sha1')
                $signArgs.Add($CertThumbprint.Trim())
            }
            if (-not [string]::IsNullOrWhiteSpace($TimestampUrl)) {
                $signArgs.Add('/tr')
                $signArgs.Add($TimestampUrl.Trim())
                $signArgs.Add('/td')
                $signArgs.Add('SHA256')
            }
            $signArgs.Add($file)
            & $signTool @signArgs
            if ($LASTEXITCODE -ne 0) {
                throw "Authenticode 签名失败（exit=$LASTEXITCODE）：$file"
            }
        }
    }
}

foreach ($file in $resolvedFiles) {
    & $signTool verify /pa /q $file
    if ($LASTEXITCODE -ne 0) {
        throw "Authenticode 签名校验失败（exit=$LASTEXITCODE）：$file"
    }
}

Write-Output ("RESULT=SIGN_VERIFIED; files={0}; signtool={1}" -f $resolvedFiles.Count, $signTool)
exit 0
