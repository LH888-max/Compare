#Requires -Version 7.0
$ErrorActionPreference = 'Stop'
$root = 'D:\BinaryFileComparer_Releases'
$targets = Get-ChildItem -LiteralPath $root -Directory | Where-Object {
    $_.Name -like '_staging_V3.99_*' -or $_.Name -like '_extracted_V3.99_*'
}
foreach ($target in $targets) {
    $full = [IO.Path]::GetFullPath($target.FullName)
    if (-not $full.StartsWith($root + '\', [StringComparison]::OrdinalIgnoreCase)) { throw "拒绝越界路径：$full" }
    Remove-Item -LiteralPath $full -Recurse -Force
    Write-Output "已清理：$full"
}
Write-Output "RESULT=V399_REBUILD_CLEAN_READY; count=$($targets.Count)"
