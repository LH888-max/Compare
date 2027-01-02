#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Stage', 'Publish', 'FormalAudit')]
    [string]$Phase,
    [string]$ReleaseName,
    [switch]$Compact,
    [switch]$RequireSymbols,
    [switch]$VerifyInstallerE2E
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$versionFile = Join-Path $sourceDir 'VERSION.txt'
$versionText = Get-Content -LiteralPath $versionFile -Raw -Encoding utf8
if ($versionText -notmatch '(?m)^Software-Version: (v(\d+)\.(\d+)\.(\d+))\r?$') { throw 'VERSION.txt 版本号无效（需符合 SemVer 格式，如 v6.0.0）。' }
$versionLabel = $Matches[1]
$label = $versionLabel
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
$installerName = "Compare_${versionLabel}_Setup_x64.exe"
$requiredDocs = @('README.md', 'TASK_CHECKLIST.md', 'BUILD_INFO.txt')
$requiredItems = @('Compare', 'Source', 'LICENSE', $installerName, 'INSTALLER_SHA256.txt', 'RUNTIME_MANIFEST.txt', 'SOURCE_MANIFEST.txt', 'VERSION.txt') + $requiredDocs

$hashThreads = [Math]::Max(4, [Math]::Min(16, [Environment]::ProcessorCount))

function Copy-TreeFast {
    param(
        [Parameter(Mandatory = $true)][string]$SourcePath,
        [Parameter(Mandatory = $true)][string]$DestinationPath
    )
    New-Item -ItemType Directory -Path $DestinationPath -Force | Out-Null
    $robo = Join-Path $env:SystemRoot 'System32\robocopy.exe'
    if (Test-Path -LiteralPath $robo -PathType Leaf) {
        $null = & $robo $SourcePath $DestinationPath /E /MT:$hashThreads /NFL /NDL /NJH /NJS /NP /R:2 /W:1
        if ($LASTEXITCODE -ge 8) {
            throw "robocopy 复制失败（exit=$LASTEXITCODE）：$SourcePath -> $DestinationPath"
        }
        return
    }
    Copy-Item -LiteralPath $SourcePath -Destination $DestinationPath -Recurse -Force
}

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
    if (Test-Path -LiteralPath (Join-Path $ComparePath 'docs\references')) {
        throw '运行树不应包含 docs/references。'
    }
    $forbiddenExts = [System.Collections.Generic.HashSet[string]]::new(
        [string[]]@('.exe', '.dll', '.obj', '.pdb', '.ilk', '.lib', '.exp', '.pyc'),
        [System.StringComparer]::OrdinalIgnoreCase
    )
    $forbiddenNames = [System.Collections.Generic.HashSet[string]]::new(
        [string[]]@('CMakeCache.txt', 'build.ninja', '.ninja_deps', '.ninja_log'),
        [System.StringComparer]::OrdinalIgnoreCase
    )
    $sourceFull = [System.IO.Path]::GetFullPath($SourcePath).TrimEnd('\', '/') + [System.IO.Path]::DirectorySeparatorChar
    foreach ($file in [System.IO.Directory]::EnumerateFiles($RootPath, '*', [System.IO.SearchOption]::AllDirectories)) {
        if ($file.EndsWith('.zip', [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "发布目录不得包含 ZIP：$file"
        }
        if ($file.StartsWith($sourceFull, [System.StringComparison]::OrdinalIgnoreCase)) {
            $ext = [System.IO.Path]::GetExtension($file)
            $name = [System.IO.Path]::GetFileName($file)
            if ($forbiddenExts.Contains($ext) -or $forbiddenNames.Contains($name)) {
                throw "源码树含生成或二进制产物：$file"
            }
        }
    }
}

function Write-TreeManifest {
    param(
        [Parameter(Mandatory = $true)][string]$TreePath,
        [Parameter(Mandatory = $true)][string]$ManifestPath
    )
    $files = @(Get-ChildItem -LiteralPath $TreePath -Recurse -File)
    $entries = @($files | ForEach-Object -Parallel {
        $f = $_
        $rel = [System.IO.Path]::GetRelativePath($using:TreePath, $f.FullName).Replace('\', '/')
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try {
            $fs = [System.IO.File]::OpenRead($f.FullName)
            try {
                $hashBytes = $sha.ComputeHash($fs)
            } finally {
                $fs.Dispose()
            }
            $hash = [System.Convert]::ToHexString($hashBytes)
        } finally {
            $sha.Dispose()
        }
        [pscustomobject]@{ FullName = $f.FullName; Rel = $rel; Length = $f.Length; Line = "$hash  $($f.Length)  $rel" }
    } -ThrottleLimit $hashThreads)
    $sorted = @($entries | Sort-Object -Property FullName)
    $totalBytes = [long]0
    $lines = [System.Collections.Generic.List[string]]::new($sorted.Count)
    foreach ($e in $sorted) {
        $totalBytes += $e.Length
        $lines.Add($e.Line)
    }
    Set-Content -LiteralPath $ManifestPath -Value $lines -Encoding utf8
    return [pscustomobject]@{ Count = $sorted.Count; Bytes = $totalBytes }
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
    $files = @(Get-ChildItem -LiteralPath $TreePath -Recurse -File)
    $seen = 0
    $totalBytes = [long]0
    $toHash = [System.Collections.Generic.List[object]]::new($files.Count)
    foreach ($file in $files) {
        $rel = Get-RelPath -BasePath $TreePath -FullPath $file.FullName
        if (-not $expected.ContainsKey($rel)) {
            throw "目录包含清单外文件：$TreePath / $rel"
        }
        $entry = $expected[$rel]
        if ($file.Length -ne $entry.Length) {
            throw "文件长度与清单不符：$TreePath / $rel"
        }
        $toHash.Add([pscustomobject]@{ FullName = $file.FullName; Rel = $rel; ExpectedHash = $entry.Hash })
        $seen++
        $totalBytes += $file.Length
    }
    if ($seen -ne $expected.Count) {
        throw "目录缺少清单中登记的文件：$TreePath（实际 $seen，清单 $($expected.Count)）"
    }
    $mismatches = @($toHash | ForEach-Object -Parallel {
        $item = $_
        $sha = [System.Security.Cryptography.SHA256]::Create()
        try {
            $fs = [System.IO.File]::OpenRead($item.FullName)
            try {
                $hashBytes = $sha.ComputeHash($fs)
            } finally {
                $fs.Dispose()
            }
            $actualHash = [System.Convert]::ToHexString($hashBytes)
        } finally {
            $sha.Dispose()
        }
        if ($actualHash -cne $item.ExpectedHash) {
            $item.Rel
        }
    } -ThrottleLimit $hashThreads)
    if ($mismatches.Count -gt 0) {
        throw "文件 SHA-256 与清单不符：$TreePath / $($mismatches[0])"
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
        Copy-TreeFast -SourcePath $installDir -DestinationPath $runtimeDir
        Copy-TreeFast -SourcePath $sourceDir -DestinationPath $stagedSourceDir
        $rootLicense = Join-Path $workDir 'LICENSE'
        if (-not (Test-Path -LiteralPath $rootLicense -PathType Leaf)) {
            throw "仓库根目录缺少 GPLv3 LICENSE 文件：$rootLicense"
        }
        Copy-Item -LiteralPath $rootLicense -Destination (Join-Path $stagingDir 'LICENSE')
        if (-not (Test-Path -LiteralPath (Join-Path $runtimeDir 'LICENSE') -PathType Leaf)) {
            Copy-Item -LiteralPath $rootLicense -Destination (Join-Path $runtimeDir 'LICENSE')
        }
        $portableFlagPath = Join-Path $runtimeDir 'portable.flag'
        $portableFlagText = @(
            '# Compare Portable Mode Marker'
            '# Keep this file next to Compare.exe for zero-registry portable mode (Compare.ini + data/).'
            '# Delete this file to store settings in the current user Windows Registry instead.'
        ) -join "`r`n"
        [System.IO.File]::WriteAllText($portableFlagPath, $portableFlagText + "`r`n", [System.Text.UTF8Encoding]::new($false))
        Copy-Item -LiteralPath $versionFile -Destination (Join-Path $stagingDir 'VERSION.txt')
        foreach ($doc in $requiredDocs) {
            $docPath = Join-Path $docsDir $doc
            if (-not (Test-Path -LiteralPath $docPath -PathType Leaf)) {
                throw "发布文档缺少：$docPath"
            }
            Copy-Item -LiteralPath $docPath -Destination (Join-Path $stagingDir $doc)
        }
        Assert-CleanTrees -ComparePath $runtimeDir -SourcePath $stagedSourceDir -RootPath $stagingDir
        if ($Compact) {
            $pkgLogDir = Join-Path $workDir '_build\logs'
            New-Item -ItemType Directory -Path $pkgLogDir -Force | Out-Null
            $instLog = Join-Path $pkgLogDir 'package_release_installer.log'
            $instLines = @(& (Join-Path $PSScriptRoot 'build_installer.ps1') -RuntimeDir $runtimeDir -OutputDir $stagingDir 2>&1 | ForEach-Object { $_.ToString() })
            $instCode = $LASTEXITCODE
            Set-Content -LiteralPath $instLog -Value $instLines -Encoding utf8
            if ($instCode -ne 0) {
                foreach ($l in ($instLines | Select-Object -Last 30)) { Write-Output $l }
                throw "生成单文件安装包失败，退出码 $instCode（详见 $instLog）"
            }
        } else {
            & (Join-Path $PSScriptRoot 'build_installer.ps1') -RuntimeDir $runtimeDir -OutputDir $stagingDir
            if ($LASTEXITCODE -ne 0) {
                throw "生成单文件安装包失败，退出码 $LASTEXITCODE"
            }
        }
        $manifestSyncScript = Join-Path $PSScriptRoot 'sync_package_manifests.ps1'
        if (Test-Path -LiteralPath $manifestSyncScript -PathType Leaf) {
            if ($Compact) {
                $syncLines = @(& $manifestSyncScript -ReleaseDir $stagingDir 2>&1 | ForEach-Object { $_.ToString() })
                $syncCode = $LASTEXITCODE
                if ($syncCode -ne 0) {
                    foreach ($l in ($syncLines | Select-Object -Last 20)) { Write-Output $l }
                    throw "同步 Winget/Scoop 清单 SHA-256 失败，退出码 $syncCode"
                }
                $syncResult = @($syncLines | Where-Object { $_ -match '^RESULT=' } | Select-Object -Last 1)
                if ($syncResult) { Write-Output $syncResult[0] }
            } else {
                & $manifestSyncScript -ReleaseDir $stagingDir
                if ($LASTEXITCODE -ne 0) {
                    throw "同步 Winget/Scoop 清单 SHA-256 失败，退出码 $LASTEXITCODE"
                }
            }
        }
        $installerItem = Get-Item -LiteralPath (Join-Path $stagingDir $installerName)
        $symbolScript = Join-Path $PSScriptRoot 'archive_symbols.ps1'
        if (Test-Path -LiteralPath $symbolScript -PathType Leaf) {
            $symbolOut = Join-Path $workDir (Join-Path 'Final_Releases\_symbols' $ReleaseName)
            $symArgs = @{ OutputDir = $symbolOut }
            if ($RequireSymbols) { $symArgs['RequireSymbols'] = $true }
            & $symbolScript @symArgs
            if ($LASTEXITCODE -ne 0) {
                throw "归档版本 PDB 符号失败，退出码 $LASTEXITCODE"
            }
        }
        if ($VerifyInstallerE2E) {
            $e2eScript = Join-Path $PSScriptRoot 'test_installer_e2e.ps1'
            if (Test-Path -LiteralPath $e2eScript -PathType Leaf) {
                & $e2eScript -RuntimeDir $runtimeDir
                if ($LASTEXITCODE -ne 0) {
                    throw "Inno Setup 静默安装/升级/卸载 E2E 校验失败，退出码 $LASTEXITCODE"
                }
            }
        }
        $runtimeStats = Write-TreeManifest -TreePath $runtimeDir -ManifestPath $runtimeManifest
        $sourceStats = Write-TreeManifest -TreePath $stagedSourceDir -ManifestPath $sourceManifest
        Write-Output "RESULT=STAGE_READY; staging=$stagingDir; installer=$($installerItem.Name); installerBytes=$($installerItem.Length); runtimeFiles=$($runtimeStats.Count); runtimeBytes=$($runtimeStats.Bytes); sourceFiles=$($sourceStats.Count); sourceBytes=$($sourceStats.Bytes); zipFiles=0"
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
        Copy-TreeFast -SourcePath $stagingDir -DestinationPath $formalDir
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
        $formalInstaller = Join-Path $formalDir $installerName
        $formalInstallerHashFile = Join-Path $formalDir 'INSTALLER_SHA256.txt'
        Assert-CleanTrees -ComparePath $formalCompare -SourcePath $formalSource -RootPath $formalDir
        $hashLine = (Get-Content -LiteralPath $formalInstallerHashFile -Raw -Encoding utf8).Trim()
        if ($hashLine -cnotmatch '^([A-F0-9]{64})  (\d+)  (.+)$') {
            throw "安装包校验文件格式无效：$formalInstallerHashFile"
        }
        $installerFile = Get-Item -LiteralPath $formalInstaller
        if ($Matches[3] -cne $installerName -or [long]$Matches[2] -ne $installerFile.Length) {
            throw "安装包名称或长度与校验文件不符：$formalInstaller"
        }
        $actualInstallerHash = (Get-FileHash -LiteralPath $formalInstaller -Algorithm SHA256).Hash
        if ($actualInstallerHash -cne $Matches[1]) {
            throw "安装包 SHA-256 与校验文件不符：$formalInstaller"
        }
        if (-not (Test-Path -LiteralPath (Join-Path $formalCompare 'LICENSE') -PathType Leaf)) {
            throw "运行树缺少 GPLv3 LICENSE 文件：$formalCompare"
        }
        $runtimeStats = Test-TreeManifest -TreePath $formalCompare -ManifestPath (Join-Path $formalDir 'RUNTIME_MANIFEST.txt')
        $sourceStats = Test-TreeManifest -TreePath $formalSource -ManifestPath (Join-Path $formalDir 'SOURCE_MANIFEST.txt')
        $topLevelFiles = @($requiredItems | Where-Object { $_ -notin @('Compare', 'Source') }).Count
        $totalFiles = $runtimeStats.Count + $sourceStats.Count + $topLevelFiles
        Write-Output "RESULT=FORMAL_AUDIT_READY; installer=$installerName; installerBytes=$($installerFile.Length); installerSha256=$actualInstallerHash; runtimeFiles=$($runtimeStats.Count); runtimeBytes=$($runtimeStats.Bytes); sourceFiles=$($sourceStats.Count); sourceBytes=$($sourceStats.Bytes); totalFiles=$totalFiles; zipFiles=0; formal=$formalDir"
    }
}
