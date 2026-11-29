#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Stage', 'Package', 'Audit', 'Extract', 'Publish', 'FormalAudit')]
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
$docs = Join-Path $sourceDir "release/$label"
$workDir = Split-Path $sourceDir -Parent
$installDir = Join-Path $workDir '_install\v3-msvc2022-release'
$stagingDir = Join-Path $workDir ("_staging_" + $ReleaseName)
$extractedDir = Join-Path $workDir ("_extracted_" + $ReleaseName)
$formalDir = Join-Path $workDir ("Final_Releases\" + $ReleaseName)
$runtimeDir = Join-Path $stagingDir 'Compare'
$stagedSourceDir = Join-Path $stagingDir 'Source'
$runtimeManifest = Join-Path $stagingDir 'RUNTIME_MANIFEST.txt'
$sourceManifest = Join-Path $stagingDir 'SOURCE_MANIFEST.txt'

function Get-RelativePathText {
    param(
        [Parameter(Mandatory = $true)][string]$BasePath,
        [Parameter(Mandatory = $true)][string]$FullPath
    )
    return [System.IO.Path]::GetRelativePath($BasePath, $FullPath).Replace('\', '/')
}

function Get-StreamHash {
    param([Parameter(Mandatory = $true)][System.IO.Stream]$Stream)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        return [System.Convert]::ToHexString($sha.ComputeHash($Stream))
    } finally {
        $sha.Dispose()
    }
}

function New-ZipFromDirectory {
    param(
        [Parameter(Mandatory = $true)][string]$SourcePath,
        [Parameter(Mandatory = $true)][string]$ZipPath
    )
    if (Test-Path -LiteralPath $ZipPath) {
        throw "ZIP 已存在，拒绝覆盖：$ZipPath"
    }
    $archive = [System.IO.Compression.ZipFile]::Open($ZipPath, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($file in (Get-ChildItem -LiteralPath $SourcePath -Recurse -File | Sort-Object FullName)) {
            $entryName = Get-RelativePathText -BasePath $SourcePath -FullPath $file.FullName
            $entry = $archive.CreateEntry($entryName, [System.IO.Compression.CompressionLevel]::Optimal)
            $input = [System.IO.File]::OpenRead($file.FullName)
            $output = $entry.Open()
            try {
                $input.CopyTo($output)
            } finally {
                $output.Dispose()
                $input.Dispose()
            }
        }
    } finally {
        $archive.Dispose()
    }
}

function Get-TreeMap {
    param([Parameter(Mandatory = $true)][string]$TreePath)
    $map = [System.Collections.Generic.Dictionary[string, object]]::new([System.StringComparer]::Ordinal)
    foreach ($file in (Get-ChildItem -LiteralPath $TreePath -Recurse -File)) {
        $relative = Get-RelativePathText -BasePath $TreePath -FullPath $file.FullName
        $map.Add($relative, [pscustomobject]@{
            Length = $file.Length
            Hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        })
    }
    return $map
}

function Test-ZipAgainstTree {
    param(
        [Parameter(Mandatory = $true)][string]$TreePath,
        [Parameter(Mandatory = $true)][string]$ZipPath
    )
    $tree = Get-TreeMap -TreePath $TreePath
    $seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)
    $archive = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)
    try {
        foreach ($entry in $archive.Entries) {
            if ([string]::IsNullOrEmpty($entry.Name)) {
                throw "ZIP 不应包含目录条目：$($entry.FullName)"
            }
            if (($entry.FullName.Contains('\')) -or
                ($entry.FullName.StartsWith('/')) -or
                ($entry.FullName -match '^[A-Za-z]:') -or
                ($entry.FullName -match '(^|/)\.\.(/|$)')) {
                throw "ZIP 路径不安全或未使用正斜杠：$($entry.FullName)"
            }
            if (-not $seen.Add($entry.FullName)) {
                throw "ZIP 包含重复路径：$($entry.FullName)"
            }
            if (-not $tree.ContainsKey($entry.FullName)) {
                throw "ZIP 包含树中不存在的文件：$($entry.FullName)"
            }
            $expected = $tree[$entry.FullName]
            if ($entry.Length -ne $expected.Length) {
                throw "ZIP 文件长度不一致：$($entry.FullName)"
            }
            $stream = $entry.Open()
            try {
                $actualHash = Get-StreamHash -Stream $stream
            } finally {
                $stream.Dispose()
            }
            if ($actualHash -ne $expected.Hash) {
                throw "ZIP 文件 SHA-256 不一致：$($entry.FullName)"
            }
        }
    } finally {
        $archive.Dispose()
    }
    if ($seen.Count -ne $tree.Count) {
        $missing = $tree.Keys | Where-Object { -not $seen.Contains($_) } | Select-Object -First 1
        throw "ZIP 缺少文件：$missing"
    }
    $totalBytes = ($tree.Values | Measure-Object -Property Length -Sum).Sum
    return [pscustomobject]@{ Count = $tree.Count; Bytes = $totalBytes }
}

function Test-TreesEqual {
    param(
        [Parameter(Mandatory = $true)][string]$ExpectedPath,
        [Parameter(Mandatory = $true)][string]$ActualPath
    )
    $expected = Get-TreeMap -TreePath $ExpectedPath
    $actual = Get-TreeMap -TreePath $ActualPath
    if ($expected.Count -ne $actual.Count) {
        throw "目录文件数不一致：期望 $($expected.Count)，实际 $($actual.Count)。"
    }
    foreach ($relative in $expected.Keys) {
        if (-not $actual.ContainsKey($relative)) {
            throw "目录缺少文件：$relative"
        }
        if (($expected[$relative].Length -ne $actual[$relative].Length) -or
            ($expected[$relative].Hash -ne $actual[$relative].Hash)) {
            throw "目录文件不一致：$relative"
        }
    }
    return $expected.Count
}

function Test-Manifest {
    param([string]$Path, $Tree)
    $seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)
    foreach ($line in [System.IO.File]::ReadLines($Path)) {
        if ($line -cnotmatch '^([A-F0-9]{64})  (\d+)  (.+)$') { throw "清单行格式无效：$Path" }
        $name = $Matches[3]
        $entry = $Tree[$name]
        if (-not $entry -or -not $seen.Add($name) -or $entry.Hash -cne $Matches[1] -or $entry.Length -ne [long]$Matches[2]) {
            throw "清单和目录不符：$Path / $name"
        }
    }
    if ($seen.Count -ne $Tree.Count) { throw "清单没有覆盖完整目录：$Path" }
}

function Write-TreeManifest {
    param(
        [Parameter(Mandatory = $true)][string]$TreePath,
        [Parameter(Mandatory = $true)][string]$ManifestPath
    )
    $lines = foreach ($file in (Get-ChildItem -LiteralPath $TreePath -Recurse -File | Sort-Object FullName)) {
        $relative = Get-RelativePathText -BasePath $TreePath -FullPath $file.FullName
        $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        "$hash  $($file.Length)  $relative"
    }
    Set-Content -LiteralPath $ManifestPath -Value $lines -Encoding utf8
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
        Copy-Item -LiteralPath (Join-Path $sourceDir 'VERSION.txt') -Destination (Join-Path $stagingDir 'VERSION.txt')
        foreach ($document in @('README.md', 'TASK_CHECKLIST.md', 'BUILD_INFO.txt')) {
            $documentSource = Join-Path $docs $document
            if (-not (Test-Path -LiteralPath $documentSource -PathType Leaf)) { throw "发布文档缺少：$documentSource" }
            Copy-Item -LiteralPath $documentSource -Destination (Join-Path $stagingDir $document)
        }
        Write-Output "RESULT=STAGE_READY; staging=$stagingDir"
    }
    'Package' {
        if (-not (Test-Path -LiteralPath $runtimeDir -PathType Container) -or
            -not (Test-Path -LiteralPath $stagedSourceDir -PathType Container)) {
            throw '暂存树不完整，请先执行 Stage。'
        }
        Write-TreeManifest -TreePath $runtimeDir -ManifestPath $runtimeManifest
        Write-TreeManifest -TreePath $stagedSourceDir -ManifestPath $sourceManifest
        Write-Output "RESULT=PACKAGE_READY; runtimeManifest=$runtimeManifest; sourceManifest=$sourceManifest; zipFiles=0"
    }
    'Audit' {
        $generatedArtifacts = Get-ChildItem -LiteralPath $stagedSourceDir -Recurse -File | Where-Object {
            $_.Extension -in @('.exe', '.dll', '.obj', '.pdb', '.ilk', '.lib', '.exp', '.pyc') -or
            $_.Name -in @('CMakeCache.txt', 'build.ninja', '.ninja_deps', '.ninja_log')
        }
        if ($generatedArtifacts.Count -ne 0) {
            throw "源码树含生成或二进制产物：$($generatedArtifacts[0].FullName)"
        }
        if (Test-Path -LiteralPath (Join-Path $runtimeDir 'docs\references')) {
            throw '运行树不应包含 docs/references。'
        }
        $runtime = Get-TreeMap -TreePath $runtimeDir
        $source = Get-TreeMap -TreePath $stagedSourceDir
        if (-not (Test-Path -LiteralPath $runtimeManifest -PathType Leaf) -or
            -not (Test-Path -LiteralPath $sourceManifest -PathType Leaf)) {
            throw '发布清单缺失，请先执行 Package。'
        }
        Test-Manifest -Path $runtimeManifest -Tree $runtime
        Test-Manifest -Path $sourceManifest -Tree $source
        $zipFiles = Get-ChildItem -LiteralPath $stagingDir -Recurse -File -Filter '*.zip'
        if ($zipFiles.Count -ne 0) { throw "新版本目录不得包含 ZIP：$($zipFiles[0].FullName)" }
        $runtimeBytes = ($runtime.Values | Measure-Object -Property Length -Sum).Sum
        $sourceBytes = ($source.Values | Measure-Object -Property Length -Sum).Sum
        Write-Output "RESULT=AUDIT_READY; runtimeFiles=$($runtime.Count); runtimeBytes=$runtimeBytes; sourceFiles=$($source.Count); sourceBytes=$sourceBytes; sourceArtifacts=0; zipFiles=0"
    }
    'Extract' {
        if (Test-Path -LiteralPath $extractedDir) {
            throw "解压目录已存在，拒绝覆盖：$extractedDir"
        }
        Copy-Item -LiteralPath $runtimeDir -Destination $extractedDir -Recurse
        $count = Test-TreesEqual -ExpectedPath $runtimeDir -ActualPath $extractedDir
        Write-Output "RESULT=EXTRACT_READY; files=$count; extracted=$extractedDir"
    }
    'Publish' {
        foreach ($required in @('Compare', 'Source', 'RUNTIME_MANIFEST.txt', 'SOURCE_MANIFEST.txt', 'VERSION.txt', 'README.md', 'TASK_CHECKLIST.md', 'BUILD_INFO.txt')) {
            if (-not (Test-Path -LiteralPath (Join-Path $stagingDir $required))) {
                throw "暂存发布缺少：$required"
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
        $count = Test-TreesEqual -ExpectedPath $stagingDir -ActualPath $formalDir
        foreach ($pair in @(@('Compare', 'RUNTIME_MANIFEST.txt'), @('Source', 'SOURCE_MANIFEST.txt'))) {
            Test-Manifest -Path (Join-Path $formalDir $pair[1]) -Tree (Get-TreeMap -TreePath (Join-Path $formalDir $pair[0]))
        }
        $zipFiles = Get-ChildItem -LiteralPath $formalDir -Recurse -File -Filter '*.zip'
        if ($zipFiles.Count -ne 0) { throw "正式目录不得包含 ZIP：$($zipFiles[0].FullName)" }
        Write-Output "RESULT=FORMAL_AUDIT_READY; files=$count; formal=$formalDir"
    }
}
