#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$LeftFile,

    [Parameter(Mandatory = $true)]
    [string]$RightFile,

    [ValidateSet('same', 'sparse', 'dense', 'length', 'custom', 'cancel')]
    [string]$Scenario = 'custom',

    [ValidateSet('same', 'different', 'canceled', 'any')]
    [string]$Expected = 'any',

    [ValidateSet('first-run', 'repeat-run', 'unknown')]
    [string]$CacheState = 'unknown',

    [ValidateSet('same-disk', 'cross-disk', 'network', 'unknown')]
    [string]$DiskLayout = 'unknown',

    [ValidateRange(1, 512)]
    [int]$BufferMiB = 64,

    [ValidateRange(1, 1000000)]
    [int]$MaxDifferences = 2000,

    [ValidateRange(0, 1048576)]
    [int]$CancelAfterMiB = 0,

    [ValidateRange(1, 20)]
    [int]$Repeat = 3,

    [string]$OutputDirectory,

    [switch]$StopAfterLimit
)

$ErrorActionPreference = 'Stop'

$leftPath = (Get-Item -LiteralPath $LeftFile).FullName
$rightPath = (Get-Item -LiteralPath $RightFile).FullName
if (-not (Test-Path -LiteralPath $leftPath -PathType Leaf) -or
    -not (Test-Path -LiteralPath $rightPath -PathType Leaf)) {
    throw '左侧文件和右侧文件都必须是已存在的普通文件。'
}
if ($Expected -eq 'canceled' -and $CancelAfterMiB -eq 0) {
    throw '预期结果为“已取消”时，CancelAfterMiB 必须大于 0。'
}

$packageRoot = Split-Path $PSScriptRoot -Parent
$tool = Join-Path $packageRoot 'CompareLargeFileValidation.exe'
if (-not (Test-Path -LiteralPath $tool -PathType Leaf)) {
    throw "找不到客户大文件验证工具：$tool"
}
if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    $OutputDirectory = Join-Path (Get-Location) ('CompareLargeFileEvidence_' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
}
$outputRoot = [IO.Path]::GetFullPath($OutputDirectory)
if (Test-Path -LiteralPath $outputRoot) {
    throw "输出目录已存在，为避免覆盖证据已停止：$outputRoot"
}
[void](New-Item -ItemType Directory -Path $outputRoot)

for ($run = 1; $run -le $Repeat; ++$run) {
    $runDirectory = Join-Path $outputRoot ('run_{0:D2}' -f $run)
    [void](New-Item -ItemType Directory -Path $runDirectory)
    $effectiveCacheState = if ($CacheState -eq 'first-run' -and $run -gt 1) {
        'repeat-run'
    } else {
        $CacheState
    }
    $arguments = @(
        '--left-file', $leftPath,
        '--right-file', $rightPath,
        '--output', $runDirectory,
        '--scenario', $Scenario,
        '--expected', $Expected,
        '--cache-state', $effectiveCacheState,
        '--disk-layout', $DiskLayout,
        '--buffer-mib', $BufferMiB,
        '--max-differences', $MaxDifferences,
        '--cancel-after-mib', $CancelAfterMiB
    )
    if ($StopAfterLimit) {
        $arguments += '--stop-after-limit'
    }
    & $tool @arguments | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "第 $run 轮客户验证失败，退出码为 $LASTEXITCODE。"
    }
    $reportPath = Join-Path $runDirectory 'customer_validation.json'
    $report = Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if (-not $report.resultValid -or -not $report.inputMetadataUnchanged) {
        throw "第 $run 轮客户验证结果不符合声明的预期，或输入元数据发生变化。"
    }
}

Write-Output "RESULT=VALIDATION_EVIDENCE_READY; runs=$Repeat; directory=$outputRoot"
