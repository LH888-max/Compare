#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Stage', 'Publish', 'FormalAudit')]
    [string]$Phase,
    [string]$ReleaseName
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$versionFile = Join-Path $sourceDir 'VERSION.txt'
$versionText = Get-Content -LiteralPath $versionFile -Raw -Encoding utf8
if ($versionText -notmatch '(?m)^Software-Version: V(\d+)\.(\d+)\r?$') { throw 'VERSION.txt 版本号无效。' }
$label = 'V{0}.{1:d2}' -f $Matches[1], [int]$Matches[2]
if ($versionText -notmatch '(?m)^Build: (\d{8}_\d{6})\r?$') { throw 'VERSION.txt 构建号无效。' }
$expected = $label + '_' + $Matches[1]
if (-not $ReleaseName) { $ReleaseName = $expected }
if ($ReleaseName -cne $expected) { throw "发布目录名和源码版本不一致：$ReleaseName / $expected" }

$docsDir = Join-Path $sourceDir "release/$label"
$workDir = Split-Path $sourceDir -Parent
$installDir = Join-Path $workDir '_install\v3-msvc2022-release'
$stagingDir = Join-Path $workDir ("_staging_" + $ReleaseName)
$formalDir = Join-Path $workDir ("Final_Releases\" + $ReleaseName)
$runtimeDir = Join-Path $stagingDir 'Compare'
$stagedSourceDir = Join-Path $stagingDir 'Source'
$runtimeManifest = Join-Path $stagingDir 'RUNTIME_MANIFEST.txt'
$sourceManifest = Join-Path $stagingDir 'SOURCE_MANIFEST.txt'
$requiredDocs = @('README.md', 'TASK_CHECKLIST.md', 'BUILD_INFO.txt')
$requiredItems = @('Compare', 'Source', 'RUNTIME_MANIFEST.txt', 'SOURCE_MANIFEST.txt', 'VERSION.txt') + $requiredDocs

function Get-RelPath {
    param(
        [Parameter(Mandatory = $true)][string]$BasePath,
        [Parameter(Mandatory = $true)][string]$FullPath
    )
    return [System.IO.Path]::GetRelativePath($BasePath, $FullPath).Replace('\', '/')
}

function Assert-CleanTrees {
    param(
        [Parameter(Mandatory = $true)][string]$ComparePath,
        [Parameter(Mandatory = $true)][string]$SourcePath,
        [Parameter(Mandatory = $true)][string]$RootPath
    )
    $generated = Get-ChildItem -LiteralPath $SourcePath -Recurse -File | Where-Object {
        $_.Extension -in @('.exe', '.dll', '.obj', '.pdb', '.ilk', '.lib', '.exp', '.pyc') -or
        $_.Name -in @('CMakeCache.txt', 'build.ninja', '.ninja_deps', '.ninja_log')
    } | Select-Object -First 1
    if ($generated) {
        throw "源码树含生成或二进制产物：$($generated.FullName)"
    }
    if (Test-Path -LiteralPath (Join-Path $ComparePath 'docs\references')) {
        throw '运行树不应包含 docs/references。'
    }
    $zip = Get-ChildItem -LiteralPath $RootPath -Recurse -File -Filter '*.zip' | Select-Object -First 1
    if ($zip) {
        throw "发布目录不得包含 ZIP：$($zip.FullName)"
    }
}

function Write-TreeManifest {
    param(
        [Parameter(Mandatory = $true)][string]$TreePath,
        [Parameter(Mandatory = $true)][string]$ManifestPath
    )
    $files = Get-ChildItem -LiteralPath $TreePath -Recurse -File | Sort-Object FullName
    $totalBytes = [long]0
    $lines = foreach ($file in $files) {
        $rel = Get-RelPath -BasePath $TreePath -FullPath $file.FullName
        $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        $totalBytes += $file.Length
        "$hash  $($file.Length)  $rel"
    }
    Set-Content -LiteralPath $ManifestPath -Value $lines -Encoding utf8
    return [pscustomobject]@{ Count = $files.Count; Bytes = $totalBytes }
}

function Test-TreeManifest {
    param(
        [Parameter(Mandatory = $true)][string]$TreePath,
        [Parameter(Mandatory = $true)][string]$ManifestPath
    )
    if (-not (Test-Path -LiteralPath $ManifestPath -PathType Leaf)) {
        throw "发布清单缺失：$ManifestPath"
    }
    $expected = [System.Collections.Generic.Dictionary[string, object]]::new([System.StringComparer]::Ordinal)
    foreach ($line in [System.IO.File]::ReadLines($ManifestPath)) {
        if ($line -cnotmatch '^([A-F0-9]{64})  (\d+)  (.+)$') {
            throw "清单行格式无效：$ManifestPath"
        }
        $name = $Matches[3]
        if ($expected.ContainsKey($name)) {
            throw "清单包含重复项：$ManifestPath / $name"
        }
        $expected.Add($name, [pscustomobject]@{
            Hash = $Matches[1]
            Length = [long]$Matches[2]
        })
    }
    $seen = 0
    $totalBytes = [long]0
    foreach ($file in (Get-ChildItem -LiteralPath $TreePath -Recurse -File)) {
        $rel = Get-RelPath -BasePath $TreePath -FullPath $file.FullName
        if (-not $expected.ContainsKey($rel)) {
            throw "目录包含清单外文件：$TreePath / $rel"
        }
        $entry = $expected[$rel]
        if ($file.Length -ne $entry.Length) {
            throw "文件长度与清单不符：$TreePath / $rel"
        }
        $actualHash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        if ($actualHash -cne $entry.Hash) {
            throw "文件 SHA-256 与清单不符：$TreePath / $rel"
        }
        $seen++
        $totalBytes += $file.Length
    }
    if ($seen -ne $expected.Count) {
        throw "目录缺少清单中登记的文件：$TreePath（实际 $seen，清单 $($expected.Count)）"
    }
    return [pscustomobject]@{ Count = $seen; Bytes = $totalBytes }
}

switch ($Phase) {
    'Stage' {
        if (-not (Test-Path -LiteralPath $installDir -PathType Container)) {
            throw "安装树不存在：$installDir"
        }
        if (Test-Path -LiteralPath $stagingDir) {
            throw "暂存目录已存在，拒绝覆盖：$stagingDir"
        }
        if (Test-Path -LiteralPath $formalDir) {
            throw "正式目录已存在，拒绝覆盖：$formalDir"
        }
        New-Item -ItemType Directory -Path $stagingDir | Out-Null
        Copy-Item -LiteralPath $installDir -Destination $runtimeDir -Recurse
        Copy-Item -LiteralPath $sourceDir -Destination $stagedSourceDir -Recurse
        Copy-Item -LiteralPath $versionFile -Destination (Join-Path $stagingDir 'VERSION.txt')
        foreach ($doc in $requiredDocs) {
            $docPath = Join-Path $docsDir $doc
            if (-not (Test-Path -LiteralPath $docPath -PathType Leaf)) {
                throw "发布文档缺少：$docPath"
            }
            Copy-Item -LiteralPath $docPath -Destination (Join-Path $stagingDir $doc)
        }
        Assert-CleanTrees -ComparePath $runtimeDir -SourcePath $stagedSourceDir -RootPath $stagingDir
        $runtimeStats = Write-TreeManifest -TreePath $runtimeDir -ManifestPath $runtimeManifest
        $sourceStats = Write-TreeManifest -TreePath $stagedSourceDir -ManifestPath $sourceManifest
        Write-Output "RESULT=STAGE_READY; staging=$stagingDir; runtimeFiles=$($runtimeStats.Count); runtimeBytes=$($runtimeStats.Bytes); sourceFiles=$($sourceStats.Count); sourceBytes=$($sourceStats.Bytes); zipFiles=0"
    }
    'Publish' {
        foreach ($item in $requiredItems) {
            if (-not (Test-Path -LiteralPath (Join-Path $stagingDir $item))) {
                throw "暂存发布缺少：$item"
            }
        }
        if (Test-Path -LiteralPath $formalDir) {
            throw "正式目录已存在，拒绝覆盖：$formalDir"
        }
        Copy-Item -LiteralPath $stagingDir -Destination $formalDir -Recurse
        Write-Output "RESULT=PUBLISH_READY; formal=$formalDir"
    }
    'FormalAudit' {
        if (-not (Test-Path -LiteralPath $formalDir -PathType Container)) {
            throw "正式目录不存在：$formalDir"
        }
        foreach ($item in $requiredItems) {
            if (-not (Test-Path -LiteralPath (Join-Path $formalDir $item))) {
                throw "正式目录缺少：$item"
            }
        }
        $formalCompare = Join-Path $formalDir 'Compare'
        $formalSource = Join-Path $formalDir 'Source'
        Assert-CleanTrees -ComparePath $formalCompare -SourcePath $formalSource -RootPath $formalDir
        $runtimeStats = Test-TreeManifest -TreePath $formalCompare -ManifestPath (Join-Path $formalDir 'RUNTIME_MANIFEST.txt')
        $sourceStats = Test-TreeManifest -TreePath $formalSource -ManifestPath (Join-Path $formalDir 'SOURCE_MANIFEST.txt')
        $totalFiles = $runtimeStats.Count + $sourceStats.Count + 6
        Write-Output "RESULT=FORMAL_AUDIT_READY; runtimeFiles=$($runtimeStats.Count); runtimeBytes=$($runtimeStats.Bytes); sourceFiles=$($sourceStats.Count); sourceBytes=$($sourceStats.Bytes); totalFiles=$totalFiles; zipFiles=0; formal=$formalDir"
    }
}
