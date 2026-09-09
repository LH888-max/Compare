#Requires -Version 7.0
$ErrorActionPreference = 'Stop'
$workspacePath = 'D:\BinaryFileComparer_Releases'
$buildPath = [IO.Path]::GetFullPath((Join-Path $workspacePath '_build/v3-msvc2022-release'))
$isolatedPath = [IO.Path]::GetFullPath((Join-Path $workspacePath '_build/v3-msvc2022-release-invalid-deps'))
if (-not $buildPath.StartsWith($workspacePath + '\', [StringComparison]::OrdinalIgnoreCase) -or
    -not $isolatedPath.StartsWith($workspacePath + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw '构建隔离路径超出工作区'
}
if (Test-Path -LiteralPath $isolatedPath) { throw '隔离目录已存在，不覆盖' }
$buildItem = Get-Item -LiteralPath $buildPath
if ($buildItem.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw '不隔离重解析目录' }
Move-Item -LiteralPath $buildPath -Destination $isolatedPath
Write-Output "已隔离：$isolatedPath"
