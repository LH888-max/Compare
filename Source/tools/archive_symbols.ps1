#Requires -Version 7.0

[CmdletBinding()]
param(
    [string]$BuildBinDir,
    [string]$OutputDir,
    [switch]$RequireSymbols
)

$ErrorActionPreference = 'Stop'

$sourceDir = Split-Path $PSScriptRoot -Parent
$workDir = Split-Path $sourceDir -Parent
$versionFile = Join-Path $sourceDir 'VERSION.txt'
$versionText = Get-Content -LiteralPath $versionFile -Raw -Encoding utf8
if ($versionText -notmatch '(?m)^Software-Version: (v\d+\.\d+\.\d+)\r?$') {
    throw 'VERSION.txt 版本号无效。'
}
$versionLabel = $Matches[1]
if ($versionText -notmatch '(?m)^Build: (\d{8}_\d{6})\r?$') {
    throw 'VERSION.txt 构建号无效。'
}
$buildId = $Matches[1]
$releaseKey = "${versionLabel}_${buildId}"

if ([string]::IsNullOrWhiteSpace($BuildBinDir)) {
    $BuildBinDir = Join-Path $workDir '_build\v3-msvc2022-release\bin'
}
if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $workDir (Join-Path '_symbols' $releaseKey)
}

$expectedPdbs = @('Compare.pdb', 'CompareCli.pdb', 'CompareShellExt.pdb')
$found = [System.Collections.Generic.List[System.IO.FileInfo]]::new()
$missing = [System.Collections.Generic.List[string]]::new()

if (Test-Path -LiteralPath $BuildBinDir -PathType Container) {
    foreach ($name in $expectedPdbs) {
        $candidate = Join-Path $BuildBinDir $name
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $found.Add((Get-Item -LiteralPath $candidate))
        } else {
            $missing.Add($name)
        }
    }
} else {
    foreach ($name in $expectedPdbs) {
        $missing.Add($name)
    }
}

if ($found.Count -eq 0) {
    if ($RequireSymbols) {
        throw "未在构建目录找到任何发布 PDB 符号文件：$BuildBinDir（缺少：$($missing -join ', ')；请确认配置启用 -DBFC_EMIT_RELEASE_PDB=ON）"
    }
    Write-Output ("RESULT=SYMBOLS_SKIPPED_NO_PDB; buildBinDir={0}; version={1}" -f $BuildBinDir, $releaseKey)
    exit 0
}
if ($RequireSymbols -and $missing.Count -gt 0) {
    throw "发布 PDB 符号不完整，缺少：$($missing -join ', ')（目录：$BuildBinDir）"
}

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
$resolvedOut = (Resolve-Path -LiteralPath $OutputDir).Path
$hashLines = [System.Collections.Generic.List[string]]::new()
$manifestEntries = [System.Collections.Generic.List[object]]::new()
$totalBytes = [long]0

foreach ($pdb in $found) {
    $dst = Join-Path $resolvedOut $pdb.Name
    Copy-Item -LiteralPath $pdb.FullName -Destination $dst -Force
    $copied = Get-Item -LiteralPath $dst
    $sha = (Get-FileHash -LiteralPath $dst -Algorithm SHA256).Hash
    $totalBytes += $copied.Length
    $hashLines.Add("$sha  $($copied.Length)  $($copied.Name)")
    $manifestEntries.Add([ordered]@{
        name = $copied.Name
        bytes = $copied.Length
        sha256 = $sha
    })
}

$shaFile = Join-Path $resolvedOut 'SYMBOLS_SHA256.txt'
Set-Content -LiteralPath $shaFile -Value $hashLines -Encoding utf8

$manifest = [ordered]@{
    schema = 'bfc.symbols.v1'
    version = $versionLabel
    build = $buildId
    releaseKey = $releaseKey
    archivedAtUtc = [DateTime]::UtcNow.ToString('o')
    symbols = $manifestEntries
    missingOptional = @($missing)
}
$manifestFile = Join-Path $resolvedOut 'SYMBOL_MANIFEST.json'
Set-Content -LiteralPath $manifestFile -Value ($manifest | ConvertTo-Json -Depth 5) -Encoding utf8

Write-Output ("RESULT=SYMBOLS_ARCHIVED; release={0}; count={1}; bytes={2}; missing={3}; dir={4}" -f `
    $releaseKey, $found.Count, $totalBytes, $missing.Count, $resolvedOut)
exit 0
