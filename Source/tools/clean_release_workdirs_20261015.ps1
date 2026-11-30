#Requires -Version 7.0

[CmdletBinding()]
param(
    [string]$Workspace = 'D:\software\BinaryFileComparer_Releases'
)

$ErrorActionPreference = 'Stop'
$resolvedWorkspace = [IO.Path]::GetFullPath($Workspace).TrimEnd('\')
$targets = @(
    (Join-Path $resolvedWorkspace '_build'),
    (Join-Path $resolvedWorkspace '_install'),
    (Join-Path $resolvedWorkspace '_staging_V4.01_20261015_000000'),
    (Join-Path $resolvedWorkspace '_extracted_V4.01_20261015_000000')
)

foreach ($target in $targets) {
    $resolvedTarget = [IO.Path]::GetFullPath($target).TrimEnd('\')
    if (-not $resolvedTarget.StartsWith($resolvedWorkspace + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw "拒绝越界清理路径：$resolvedTarget"
    }
    if (Test-Path -LiteralPath $resolvedTarget) {
        Remove-Item -LiteralPath $resolvedTarget -Recurse -Force
        Write-Output "已清理：$resolvedTarget"
    }
}

Write-Output 'RESULT=RELEASE_WORKDIRS_CLEAN_READY'
