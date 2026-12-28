#Requires -Version 7.0
<#
.SYNOPSIS
    High-throughput stress & fuzz corpus runner for Compare (100+ GB scale):
    - Auto-discovers dirty/, clean_pairs/, merge_triples/, extreme_large/
    - Size-bucketed execution: 14-worker persistent --cli-batch-stdin pool (with periodic worker recycle & crash/timeout isolation) for <64 MiB + bounded low-concurrency PeakWS-monitored processes for >=64 MiB / extreme_large
    - Streaming JSONL logs, checkpoint -Resume, -RetryFailed, -Category filtering, -Asan mode, and -InitOnly scaffolding
.EXAMPLE
    pwsh -NoProfile -File Source/tools/run_corpus_stress.ps1 -DryRun
    pwsh -NoProfile -File Source/tools/run_corpus_stress.ps1
    pwsh -NoProfile -File Source/tools/run_corpus_stress.ps1 -Category dirty/archive,clean_pairs/table
    pwsh -NoProfile -File Source/tools/run_corpus_stress.ps1 -Resume <runDir>
    pwsh -NoProfile -File Source/tools/run_corpus_stress.ps1 -RetryFailed <runDir>
    pwsh -NoProfile -File Source/tools/run_corpus_stress.ps1 -CorpusRoot <dir> -InitOnly
#>
[CmdletBinding()]
param(
    [string]$CorpusRoot = '',
    [string]$CompareExe = '',
    [string[]]$Category = @(),
    [string]$Resume = '',
    [string]$RetryFailed = '',
    [string]$LogDir = '',
    [int]$Workers = 0,
    [int]$LargeWorkers = 1,
    [int]$LargeThresholdMiB = 64,
    [int]$RecycleEvery = 600,
    [int]$SmallTimeoutMs = 30000,
    [int]$LargeTimeoutSec = 600,
    [int]$MaxPeakWsMiB = 512,
    [int]$MaxCases = 0,
    [switch]$Asan,
    [switch]$CleanPath,
    [switch]$SingleProcess,
    [switch]$IncludeCrossPairs,
    [switch]$VerifyIdentical,
    [switch]$InitOnly,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$localCfgPath = Join-Path $PSScriptRoot '.toolchain.local.json'

function Resolve-CorpusRootPath {
    param([string]$Explicit)
    if (-not [string]::IsNullOrWhiteSpace($Explicit)) { return $Explicit }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_CORPUS_ROOT)) { return $env:BFC_CORPUS_ROOT }
    if (Test-Path -LiteralPath $localCfgPath -PathType Leaf) {
        try {
            $cfg = Get-Content -LiteralPath $localCfgPath -Raw | ConvertFrom-Json
            if ($cfg.corpusRoot -and -not [string]::IsNullOrWhiteSpace([string]$cfg.corpusRoot)) {
                return [string]$cfg.corpusRoot
            }
        } catch { }
    }
    return (Join-Path $repoRoot '_real_samples\13_stress_corpus')
}

function Initialize-CorpusScaffold {
    param([string]$Root)
    $subDirs = @(
        'dirty\text', 'dirty\table', 'dirty\image', 'dirty\archive', 'dirty\binary_pe', 'dirty\media', 'dirty\registry',
        'clean_pairs\text', 'clean_pairs\table', 'clean_pairs\binary', 'clean_pairs\image', 'clean_pairs\archive',
        'clean_pairs\folder', 'clean_pairs\pe', 'clean_pairs\media', 'clean_pairs\registry',
        'merge_triples\text', 'merge_triples\folder',
        'extreme_large\binary', 'extreme_large\archive', 'extreme_large\text', 'extreme_large\table',
        'extreme_large\image', 'extreme_large\folder', 'extreme_large\pe', 'extreme_large\media', 'extreme_large\registry',
        '_runs'
    )
    $created = 0
    foreach ($d in $subDirs) {
        $p = Join-Path $Root $d
        if (-not (Test-Path -LiteralPath $p -PathType Container)) {
            New-Item -ItemType Directory -Path $p -Force | Out-Null
            $created++
        }
    }
    return $created
}

$CorpusRoot = Resolve-CorpusRootPath -Explicit $CorpusRoot
if ($InitOnly) {
    $created = Initialize-CorpusScaffold -Root $CorpusRoot
    Write-Output ("RESULT=CORPUS_INIT_OK; root={0}; createdDirs={1}" -f $CorpusRoot, $created)
    exit 0
}

if (-not (Test-Path -LiteralPath $CorpusRoot -PathType Container)) {
    throw "未找到语料库目录：$CorpusRoot（可先加 -InitOnly 初始化目录骨架）"
}
$CorpusRoot = (Resolve-Path -LiteralPath $CorpusRoot).Path
[void](Initialize-CorpusScaffold -Root $CorpusRoot)

if ($Resume -and $RetryFailed) {
    throw '-Resume 与 -RetryFailed 不能同时指定。'
}

if ($Workers -le 0) {
    $Workers = if ($SingleProcess) {
        1
    } else {
        [Math]::Max(4, [Math]::Min(14, [Environment]::ProcessorCount - 2))
    }
}
$LargeWorkers = [Math]::Max(1, [Math]::Min(4, $LargeWorkers))
$RecycleEvery = [Math]::Max(50, $RecycleEvery)

# Resolve Compare.exe
if ([string]::IsNullOrWhiteSpace($CompareExe)) {
    $candidates = [System.Collections.Generic.List[string]]::new()
    if ($Asan) {
        $candidates.Add((Join-Path $repoRoot '_build\asan\bin\Compare.exe'))
    }
    $candidates.Add((Join-Path $repoRoot '_build\gate-check\bin\Compare.exe'))
    $candidates.Add((Join-Path $repoRoot '_build\v3-msvc2022-release\bin\Compare.exe'))
    $latestFile = Join-Path $repoRoot 'Final_Releases\LATEST.txt'
    if (Test-Path -LiteralPath $latestFile -PathType Leaf) {
        $latestName = (Get-Content -LiteralPath $latestFile -Raw).Trim()
        if ($latestName) {
            $candidates.Add((Join-Path $repoRoot "Final_Releases\$latestName\Compare\Compare.exe"))
        }
    }
    $CompareExe = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
}
if (-not $CompareExe -or -not (Test-Path -LiteralPath $CompareExe -PathType Leaf)) {
    throw "未找到 Compare.exe（Asan=$Asan），请先构建 Compare 目标或通过 -CompareExe 指定。"
}
$CompareExe = (Resolve-Path -LiteralPath $CompareExe).Path
$exeDir = Split-Path $CompareExe -Parent

$tc = Get-BfcToolchainEnv
$qtBin = $tc.QtBinDir
$extraBins = [System.Collections.Generic.List[string]]::new()
if ($Asan -and $tc.MsvcBinDir -and (Test-Path -LiteralPath (Join-Path $tc.MsvcBinDir 'clang_rt.asan_dynamic-x86_64.dll') -PathType Leaf)) {
    $extraBins.Add($tc.MsvcBinDir)
}
if (-not $CleanPath -and $qtBin) {
    $extraBins.Add($qtBin)
}
$runPath = if ($CleanPath) {
    $baseClean = "$($env:SystemRoot)\System32;$($env:SystemRoot);$($env:SystemRoot)\System32\Wbem"
    if ($extraBins.Count -gt 0) { ($extraBins -join ';') + ';' + $baseClean } else { $baseClean }
} else {
    if ($extraBins.Count -gt 0) { ($extraBins -join ';') + ';' + $env:PATH } else { $env:PATH }
}

$ignoredMetaNames = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($m in @('README.md', 'MANIFEST.md', 'MANIFEST.json', '.gitkeep', 'desktop.ini', 'thumbs.db')) {
    [void]$ignoredMetaNames.Add($m)
}

function Test-IsSampleFile {
    param([System.IO.FileInfo]$File)
    if ($ignoredMetaNames.Contains($File.Name)) { return $false }
    if ($File.Extension.Equals('.sha256', [System.StringComparison]::OrdinalIgnoreCase)) { return $false }
    return $true
}

function Resolve-CliSpecForFile {
    param(
        [System.IO.FileInfo]$File,
        [string]$SubCategory
    )
    $name = $File.Name.ToLowerInvariant()
    $ext = $File.Extension.ToLowerInvariant()
    $cat = $SubCategory.ToLowerInvariant()

    if ($cat -eq 'binary') {
        return [pscustomobject]@{ Mode = 'binary-compare'; BaseArgs = @('--binary-compare'); MemMultiplier = 1 }
    }
    if ($cat -eq 'pe' -or $cat -eq 'binary_pe') {
        if ($ext -in @('.exe', '.dll', '.sys', '.ocx', '.cpl', '.scr', '.efi', '.o', '.obj', '.lib')) {
            return [pscustomobject]@{ Mode = 'executable-compare'; BaseArgs = @('--executable-compare'); MemMultiplier = 1 }
        }
        return [pscustomobject]@{ Mode = 'binary-compare'; BaseArgs = @('--binary-compare'); MemMultiplier = 1 }
    }
    if ($cat -eq 'archive' -or $name.EndsWith('.tar.gz') -or $name.EndsWith('.tar.bz2') -or $name.EndsWith('.tar.xz') -or $name.EndsWith('.tar.zst') -or $ext -in @('.zip', '.tar', '.tgz', '.gz', '.bz2', '.xz', '.7z', '.rar', '.jar', '.war', '.zst')) {
        return [pscustomobject]@{ Mode = 'archive-compare'; BaseArgs = @('--archive-compare'); MemMultiplier = 1 }
    }
    if ($cat -eq 'image' -or $ext -in @('.png', '.jpg', '.jpeg', '.webp', '.tif', '.tiff', '.gif', '.bmp', '.ico', '.svg', '.avif', '.heic', '.heif', '.ppm', '.pgm', '.pbm')) {
        return [pscustomobject]@{ Mode = 'image-compare'; BaseArgs = @('--image-compare'); MemMultiplier = 3 }
    }
    if ($cat -eq 'table' -or $ext -in @('.csv', '.tsv', '.xls', '.xlsx', '.xlsm', '.xlsb', '.ods', '.sqlite', '.sqlite3', '.db', '.jsonl', '.ndjson', '.html', '.htm')) {
        return [pscustomobject]@{ Mode = 'table-compare'; BaseArgs = @('--table-compare'); MemMultiplier = 2 }
    }
    if ($cat -eq 'media' -or $ext -in @('.mp3', '.mp4', '.m4a', '.flac', '.ogg', '.wav', '.aiff', '.opus', '.mkv', '.mov', '.avi', '.webm', '.wma', '.aac')) {
        return [pscustomobject]@{ Mode = 'media-compare'; BaseArgs = @('--media-compare'); MemMultiplier = 1 }
    }
    if ($cat -eq 'registry' -or $ext -eq '.reg') {
        return [pscustomobject]@{ Mode = 'registry-compare'; BaseArgs = @('--registry-compare'); MemMultiplier = 1 }
    }
    if ($ext -in @('.json', '.toml', '.yaml', '.yml', '.xml')) {
        $fmt = switch ($ext) {
            '.json' { 'json' }
            '.toml' { 'toml' }
            '.yaml' { 'yaml' }
            '.yml'  { 'yaml' }
            '.xml'  { 'xml' }
        }
        return [pscustomobject]@{ Mode = "text-structured:$fmt"; BaseArgs = @('--text-compare', '--structured', $fmt); MemMultiplier = 1 }
    }
    if ($cat -eq 'text') {
        return [pscustomobject]@{ Mode = 'text-compare'; BaseArgs = @('--text-compare'); MemMultiplier = 1 }
    }
    return [pscustomobject]@{ Mode = 'auto-compare'; BaseArgs = @('--auto-compare'); MemMultiplier = 1 }
}

function Format-ReproCmd {
    param([string]$Exe, [string[]]$CliArgs)
    $quoted = @($CliArgs | ForEach-Object {
        if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ }
    })
    return "`"$Exe`" " + ($quoted -join ' ')
}

function Get-DynamicTimeoutMs {
    param([int64]$Bytes, [bool]$IsLargeBucket, [int]$SmallMs, [int]$LargeBaseSec)
    if (-not $IsLargeBucket) {
        if ($Bytes -ge 25MB) { return [Math]::Max($SmallMs, 120000) }
        return $SmallMs
    }
    $gib = [Math]::Ceiling($Bytes / 1GB)
    $sec = [Math]::Min(3600, [Math]::Max($LargeBaseSec, $LargeBaseSec + ($gib * 45)))
    return [int]($sec * 1000)
}

function Test-CategoryMatch {
    param([string]$GroupName, [string[]]$Filters)
    if (-not $Filters -or $Filters.Count -eq 0) { return $true }
    foreach ($raw in $Filters) {
        foreach ($tok in ($raw -split ',')) {
            $t = $tok.Trim().Replace('\', '/')
            if ([string]::IsNullOrWhiteSpace($t)) { continue }
            if ($GroupName.Equals($t, [System.StringComparison]::OrdinalIgnoreCase) -or
                $GroupName.StartsWith("$t/", [System.StringComparison]::OrdinalIgnoreCase) -or
                $GroupName.IndexOf($t, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) {
                return $true
            }
        }
    }
    return $false
}

# Normalize category filters
$catFilters = @($Category | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
$largeThresholdBytes = [int64]$LargeThresholdMiB * 1MB

# Discover all stress tasks
$allTasks = [System.Collections.Generic.List[object]]::new()
$skippedUnpaired = 0
$orderCounter = 0

# 1. dirty/** (root files + <subcat>/**)
$dirtyRoot = Join-Path $CorpusRoot 'dirty'
if (Test-Path -LiteralPath $dirtyRoot -PathType Container) {
    if (Test-CategoryMatch -GroupName 'dirty/root' -Filters $catFilters) {
        foreach ($f in @(Get-ChildItem -LiteralPath $dirtyRoot -File -ErrorAction SilentlyContinue | Where-Object { Test-IsSampleFile $_ } | Sort-Object Name)) {
            $spec = Resolve-CliSpecForFile -File $f -SubCategory ''
            $isLarge = ($f.Length -ge $largeThresholdBytes)
            $allTasks.Add([pscustomobject]@{
                Order         = $orderCounter++
                Key           = "dirty/$($f.Name)"
                Domain        = 'dirty'
                Group         = 'dirty/root'
                Case          = $f.Name
                Mode          = $spec.Mode
                CliArgs       = (@($spec.BaseArgs) + @($f.FullName, $f.FullName))
                ExpectCodes   = @(0, 1, 2)
                Bytes         = $f.Length
                IsLarge       = $isLarge
                TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $f.Length -IsLargeBucket $isLarge -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                MergeInputs   = @()
                MergeOut      = ''
                CheckFolderJson = $false
            })
        }
    }
    foreach ($subDir in @(Get-ChildItem -LiteralPath $dirtyRoot -Directory | Sort-Object Name)) {
        $group = "dirty/$($subDir.Name)"
        if (-not (Test-CategoryMatch -GroupName $group -Filters $catFilters)) { continue }
        foreach ($f in @(Get-ChildItem -LiteralPath $subDir.FullName -Recurse -File -ErrorAction SilentlyContinue | Where-Object { Test-IsSampleFile $_ } | Sort-Object FullName)) {
            $rel = [System.IO.Path]::GetRelativePath($subDir.FullName, $f.FullName).Replace('\', '/')
            $spec = Resolve-CliSpecForFile -File $f -SubCategory $subDir.Name
            $isLarge = ($f.Length -ge $largeThresholdBytes)
            $argsList = @($spec.BaseArgs) + @($f.FullName, $f.FullName)
            $allTasks.Add([pscustomobject]@{
                Order         = $orderCounter++
                Key           = "$group/$rel"
                Domain        = 'dirty'
                Group         = $group
                Case          = $rel
                Mode          = $spec.Mode
                CliArgs       = $argsList
                ExpectCodes   = @(0, 1, 2)
                Bytes         = $f.Length
                IsLarge       = $isLarge
                TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $f.Length -IsLargeBucket $isLarge -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                MergeInputs   = @()
                MergeOut      = ''
                CheckFolderJson = $false
            })
        }
    }
}

# 2. clean_pairs/<subcat>/**
$cleanRoot = Join-Path $CorpusRoot 'clean_pairs'
if (Test-Path -LiteralPath $cleanRoot -PathType Container) {
    foreach ($subDir in @(Get-ChildItem -LiteralPath $cleanRoot -Directory | Sort-Object Name)) {
        $subName = $subDir.Name
        $group = "clean_pairs/$subName"
        if (-not (Test-CategoryMatch -GroupName $group -Filters $catFilters)) { continue }

        if ($subName.Equals('folder', [System.StringComparison]::OrdinalIgnoreCase)) {
            $childDirs = @(Get-ChildItem -LiteralPath $subDir.FullName -Directory | Sort-Object Name)
            $unpairedDirs = [System.Collections.Generic.List[System.IO.DirectoryInfo]]::new()
            foreach ($cd in $childDirs) {
                $ld = Get-ChildItem -LiteralPath $cd.FullName -Directory | Where-Object { $_.Name -like 'left*' } | Select-Object -First 1
                $rd = Get-ChildItem -LiteralPath $cd.FullName -Directory | Where-Object { $_.Name -like 'right*' } | Select-Object -First 1
                if ($ld -and $rd) {
                    $allTasks.Add([pscustomobject]@{
                        Order         = $orderCounter++
                        Key           = "$group/$($cd.Name)"
                        Domain        = 'clean_pairs'
                        Group         = $group
                        Case          = "$($cd.Name) ($($ld.Name) vs $($rd.Name))"
                        Mode          = 'folder-compare'
                        CliArgs       = @('--folder-compare', $ld.FullName, $rd.FullName)
                        ExpectCodes   = @(0, 1)
                        Bytes         = 0
                        IsLarge       = $true
                        TimeoutMs     = ($LargeTimeoutSec * 1000)
                        MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * 2 } else { 0 }
                        MergeInputs   = @()
                        MergeOut      = ''
                        CheckFolderJson = $false
                    })
                } else {
                    $unpairedDirs.Add($cd)
                }
            }
            for ($i = 0; $i + 1 -lt $unpairedDirs.Count; $i += 2) {
                $a = $unpairedDirs[$i]
                $b = $unpairedDirs[$i + 1]
                $allTasks.Add([pscustomobject]@{
                    Order         = $orderCounter++
                    Key           = "$group/$($a.Name)__vs__$($b.Name)"
                    Domain        = 'clean_pairs'
                    Group         = $group
                    Case          = "$($a.Name) vs $($b.Name)"
                    Mode          = 'folder-compare'
                    CliArgs       = @('--folder-compare', $a.FullName, $b.FullName)
                    ExpectCodes   = @(0, 1)
                    Bytes         = 0
                    IsLarge       = $true
                    TimeoutMs     = ($LargeTimeoutSec * 1000)
                    MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * 2 } else { 0 }
                    MergeInputs   = @()
                    MergeOut      = ''
                    CheckFolderJson = $false
                })
            }
            if (($unpairedDirs.Count % 2) -eq 1) { $skippedUnpaired++ }
            continue
        }

        # Pair subdirs (left* + right* or exactly 2 files)
        foreach ($pairDir in @(Get-ChildItem -LiteralPath $subDir.FullName -Directory | Sort-Object Name)) {
            $pFiles = @(Get-ChildItem -LiteralPath $pairDir.FullName -File | Where-Object { Test-IsSampleFile $_ } | Sort-Object Name)
            if ($pFiles.Count -lt 2) {
                if ($pFiles.Count -eq 1) { $skippedUnpaired++ }
                continue
            }
            $lf = $pFiles | Where-Object { $_.Name -match '^left(\.|_|$)' } | Select-Object -First 1
            $rf = $pFiles | Where-Object { $_.Name -match '^right(\.|_|$)' } | Select-Object -First 1
            if (-not $lf -or -not $rf) {
                $lf = $pFiles[0]
                $rf = $pFiles[1]
            }
            $spec = Resolve-CliSpecForFile -File $lf -SubCategory $subName
            $totalBytes = $lf.Length + $rf.Length
            $maxSide = [Math]::Max($lf.Length, $rf.Length)
            $isLarge = ($maxSide -ge $largeThresholdBytes)
            $allTasks.Add([pscustomobject]@{
                Order         = $orderCounter++
                Key           = "$group/$($pairDir.Name)"
                Domain        = 'clean_pairs'
                Group         = $group
                Case          = "$($pairDir.Name): $($lf.Name) vs $($rf.Name)"
                Mode          = $spec.Mode
                CliArgs       = (@($spec.BaseArgs) + @($lf.FullName, $rf.FullName))
                ExpectCodes   = @(0, 1)
                Bytes         = $totalBytes
                IsLarge       = $isLarge
                TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $totalBytes -IsLargeBucket $isLarge -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                MergeInputs   = @()
                MergeOut      = ''
                CheckFolderJson = $false
            })
            if ($VerifyIdentical) {
                $allTasks.Add([pscustomobject]@{
                    Order         = $orderCounter++
                    Key           = "$group/$($pairDir.Name)__self"
                    Domain        = 'clean_pairs'
                    Group         = $group
                    Case          = "$($pairDir.Name): $($lf.Name) self-identical"
                    Mode          = $spec.Mode
                    CliArgs       = (@($spec.BaseArgs) + @($lf.FullName, $lf.FullName))
                    ExpectCodes   = @(0)
                    Bytes         = $lf.Length
                    IsLarge       = ($lf.Length -ge $largeThresholdBytes)
                    TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $lf.Length -IsLargeBucket ($lf.Length -ge $largeThresholdBytes) -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                    MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                    MergeInputs   = @()
                    MergeOut      = ''
                    CheckFolderJson = $false
                })
            }
        }

        # Direct files in clean_pairs/<subcat>: pair adjacent files sharing the same extension
        $directFiles = @(Get-ChildItem -LiteralPath $subDir.FullName -File | Where-Object { Test-IsSampleFile $_ } | Sort-Object Name)
        foreach ($extGrp in @($directFiles | Group-Object { $_.Extension.ToLowerInvariant() } | Sort-Object Name)) {
            $gFiles = @($extGrp.Group | Sort-Object Name)
            for ($i = 0; $i + 1 -lt $gFiles.Count; $i += 2) {
                $a = $gFiles[$i]
                $b = $gFiles[$i + 1]
                $spec = Resolve-CliSpecForFile -File $a -SubCategory $subName
                $totalBytes = $a.Length + $b.Length
                $isLarge = ([Math]::Max($a.Length, $b.Length) -ge $largeThresholdBytes)
                $allTasks.Add([pscustomobject]@{
                    Order         = $orderCounter++
                    Key           = "$group/$($a.Name)__vs__$($b.Name)"
                    Domain        = 'clean_pairs'
                    Group         = $group
                    Case          = "$($a.Name) vs $($b.Name)"
                    Mode          = $spec.Mode
                    CliArgs       = (@($spec.BaseArgs) + @($a.FullName, $b.FullName))
                    ExpectCodes   = @(0, 1)
                    Bytes         = $totalBytes
                    IsLarge       = $isLarge
                    TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $totalBytes -IsLargeBucket $isLarge -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                    MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                    MergeInputs   = @()
                    MergeOut      = ''
                    CheckFolderJson = $false
                })
            }
            if (($gFiles.Count % 2) -eq 1) { $skippedUnpaired++ }
        }
    }
}

# 3. merge_triples/text & merge_triples/folder
$mergeRoot = Join-Path $CorpusRoot 'merge_triples'
$mergeTempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_corpus_merge_{0}_{1}" -f $PID, [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds())
$mergeIdx = 0
if (Test-Path -LiteralPath $mergeRoot -PathType Container) {
    $mtTextDir = Join-Path $mergeRoot 'text'
    if ((Test-Path -LiteralPath $mtTextDir -PathType Container) -and (Test-CategoryMatch -GroupName 'merge_triples/text' -Filters $catFilters)) {
        # Subdirectory style: base*, left*, right*
        foreach ($sub in @(Get-ChildItem -LiteralPath $mtTextDir -Directory | Sort-Object Name)) {
            $fs = @(Get-ChildItem -LiteralPath $sub.FullName -File | Where-Object { Test-IsSampleFile $_ } | Sort-Object Name)
            $bf = $fs | Where-Object { $_.Name -match '^base(\.|_|$)' } | Select-Object -First 1
            $lf = $fs | Where-Object { $_.Name -match '^left(\.|_|$)' } | Select-Object -First 1
            $rf = $fs | Where-Object { $_.Name -match '^right(\.|_|$)' } | Select-Object -First 1
            if ($bf -and $lf -and $rf) {
                $totalBytes = $bf.Length + $lf.Length + $rf.Length
                $isLarge = ([Math]::Max($bf.Length, [Math]::Max($lf.Length, $rf.Length)) -ge $largeThresholdBytes)
                $outPath = Join-Path $mergeTempRoot ("tm_{0}.out" -f ($mergeIdx++))
                $allTasks.Add([pscustomobject]@{
                    Order         = $orderCounter++
                    Key           = "merge_triples/text/$($sub.Name)"
                    Domain        = 'merge_triples'
                    Group         = 'merge_triples/text'
                    Case          = $sub.Name
                    Mode          = 'text-merge'
                    CliArgs       = @('--text-merge', $bf.FullName, $lf.FullName, $rf.FullName, '--merge-output', $outPath)
                    ExpectCodes   = @(0, 1)
                    Bytes         = $totalBytes
                    IsLarge       = $isLarge
                    TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $totalBytes -IsLargeBucket $isLarge -SmallMs ([Math]::Max($SmallTimeoutMs, 60000)) -LargeBaseSec $LargeTimeoutSec)
                    MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB } else { 0 }
                    MergeInputs   = @($bf.FullName, $lf.FullName, $rf.FullName)
                    MergeOut      = $outPath
                    CheckFolderJson = $false
                })
            }
        }
        # Flat naming style: <prefix>_base*, <prefix>_left*, <prefix>_right*
        $flatFiles = @(Get-ChildItem -LiteralPath $mtTextDir -File | Where-Object { Test-IsSampleFile $_ } | Sort-Object Name)
        foreach ($bf in @($flatFiles | Where-Object { $_.Name -match '^(.+?)_base' })) {
            if ($bf.Name -notmatch '^(.+?)_base') { continue }
            $prefix = $Matches[1]
            $lf = $flatFiles | Where-Object { $_.Name -like "${prefix}_left*" } | Select-Object -First 1
            $rf = $flatFiles | Where-Object { $_.Name -like "${prefix}_right*" } | Select-Object -First 1
            if (-not $lf -or -not $rf) { continue }
            $totalBytes = $bf.Length + $lf.Length + $rf.Length
            $isLarge = ([Math]::Max($bf.Length, [Math]::Max($lf.Length, $rf.Length)) -ge $largeThresholdBytes)
            $outPath = Join-Path $mergeTempRoot ("tm_{0}.out" -f ($mergeIdx++))
            $allTasks.Add([pscustomobject]@{
                Order         = $orderCounter++
                Key           = "merge_triples/text/$prefix"
                Domain        = 'merge_triples'
                Group         = 'merge_triples/text'
                Case          = $prefix
                Mode          = 'text-merge'
                CliArgs       = @('--text-merge', $bf.FullName, $lf.FullName, $rf.FullName, '--merge-output', $outPath)
                ExpectCodes   = @(0, 1)
                Bytes         = $totalBytes
                IsLarge       = $isLarge
                TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $totalBytes -IsLargeBucket $isLarge -SmallMs ([Math]::Max($SmallTimeoutMs, 60000)) -LargeBaseSec $LargeTimeoutSec)
                MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB } else { 0 }
                MergeInputs   = @($bf.FullName, $lf.FullName, $rf.FullName)
                MergeOut      = $outPath
                CheckFolderJson = $false
            })
        }
    }

    $mtFolderDir = Join-Path $mergeRoot 'folder'
    if ((Test-Path -LiteralPath $mtFolderDir -PathType Container) -and (Test-CategoryMatch -GroupName 'merge_triples/folder' -Filters $catFilters)) {
        foreach ($sub in @(Get-ChildItem -LiteralPath $mtFolderDir -Directory | Sort-Object Name)) {
            $ds = @(Get-ChildItem -LiteralPath $sub.FullName -Directory | Sort-Object Name)
            $bd = $ds | Where-Object { $_.Name -like 'base*' } | Select-Object -First 1
            $ld = $ds | Where-Object { $_.Name -like 'left*' } | Select-Object -First 1
            $rd = $ds | Where-Object { $_.Name -like 'right*' } | Select-Object -First 1
            if ($bd -and $ld -and $rd) {
                $allTasks.Add([pscustomobject]@{
                    Order         = $orderCounter++
                    Key           = "merge_triples/folder/$($sub.Name)"
                    Domain        = 'merge_triples'
                    Group         = 'merge_triples/folder'
                    Case          = $sub.Name
                    Mode          = 'folder-merge'
                    CliArgs       = @('--folder-merge', $ld.FullName, $rd.FullName, $bd.FullName, '--dry-run', '--conflict-policy', 'fail')
                    ExpectCodes   = @(0, 4)
                    Bytes         = 0
                    IsLarge       = $true
                    TimeoutMs     = ($LargeTimeoutSec * 1000)
                    MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * 2 } else { 0 }
                    MergeInputs   = @()
                    MergeOut      = ''
                    CheckFolderJson = $true
                })
            }
        }
    }
}

# 4. extreme_large/** (root files + <subcat>/**)
$extremeRoot = Join-Path $CorpusRoot 'extreme_large'
if (Test-Path -LiteralPath $extremeRoot -PathType Container) {
    if (Test-CategoryMatch -GroupName 'extreme_large/root' -Filters $catFilters) {
        foreach ($ef in @(Get-ChildItem -LiteralPath $extremeRoot -File -ErrorAction SilentlyContinue | Where-Object { Test-IsSampleFile $_ } | Sort-Object Length -Descending)) {
            $spec = Resolve-CliSpecForFile -File $ef -SubCategory ''
            $allTasks.Add([pscustomobject]@{
                Order         = $orderCounter++
                Key           = "extreme_large/$($ef.Name)"
                Domain        = 'extreme_large'
                Group         = 'extreme_large/root'
                Case          = $ef.Name
                Mode          = $spec.Mode
                CliArgs       = (@($spec.BaseArgs) + @($ef.FullName, $ef.FullName))
                ExpectCodes   = @(0)
                Bytes         = $ef.Length
                IsLarge       = $true
                TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $ef.Length -IsLargeBucket $true -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                MergeInputs   = @()
                MergeOut      = ''
                CheckFolderJson = $false
            })
        }
    }
    foreach ($subDir in @(Get-ChildItem -LiteralPath $extremeRoot -Directory | Sort-Object Name)) {
        $subName = $subDir.Name
        $group = "extreme_large/$subName"
        if (-not (Test-CategoryMatch -GroupName $group -Filters $catFilters)) { continue }

        if ($subName.Equals('folder', [System.StringComparison]::OrdinalIgnoreCase)) {
            foreach ($cd in @(Get-ChildItem -LiteralPath $subDir.FullName -Directory | Sort-Object Name)) {
                $ld = Get-ChildItem -LiteralPath $cd.FullName -Directory | Where-Object { $_.Name -like 'left*' } | Select-Object -First 1
                $rd = Get-ChildItem -LiteralPath $cd.FullName -Directory | Where-Object { $_.Name -like 'right*' } | Select-Object -First 1
                if ($ld -and $rd) {
                    $allTasks.Add([pscustomobject]@{
                        Order         = $orderCounter++
                        Key           = "$group/$($cd.Name)"
                        Domain        = 'extreme_large'
                        Group         = $group
                        Case          = $cd.Name
                        Mode          = 'folder-compare'
                        CliArgs       = @('--folder-compare', $ld.FullName, $rd.FullName)
                        ExpectCodes   = @(0, 1)
                        Bytes         = 0
                        IsLarge       = $true
                        TimeoutMs     = ($LargeTimeoutSec * 1000)
                        MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * 2 } else { 0 }
                        MergeInputs   = @()
                        MergeOut      = ''
                        CheckFolderJson = $false
                    })
                }
            }
            continue
        }

        $exFiles = @(Get-ChildItem -LiteralPath $subDir.FullName -Recurse -File -ErrorAction SilentlyContinue | Where-Object { Test-IsSampleFile $_ } | Sort-Object Length -Descending)
        foreach ($ef in $exFiles) {
            $rel = [System.IO.Path]::GetRelativePath($subDir.FullName, $ef.FullName).Replace('\', '/')
            $spec = Resolve-CliSpecForFile -File $ef -SubCategory $subName
            $allTasks.Add([pscustomobject]@{
                Order         = $orderCounter++
                Key           = "$group/$rel"
                Domain        = 'extreme_large'
                Group         = $group
                Case          = $rel
                Mode          = $spec.Mode
                CliArgs       = (@($spec.BaseArgs) + @($ef.FullName, $ef.FullName))
                ExpectCodes   = @(0)
                Bytes         = $ef.Length
                IsLarge       = $true
                TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $ef.Length -IsLargeBucket $true -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                MergeInputs   = @()
                MergeOut      = ''
                CheckFolderJson = $false
            })
        }
        if ($IncludeCrossPairs -and $exFiles.Count -ge 2) {
            for ($i = 0; $i + 1 -lt $exFiles.Count; $i += 2) {
                $a = $exFiles[$i]
                $b = $exFiles[$i + 1]
                $spec = Resolve-CliSpecForFile -File $a -SubCategory $subName
                $totalBytes = $a.Length + $b.Length
                $allTasks.Add([pscustomobject]@{
                    Order         = $orderCounter++
                    Key           = "$group/cross__$($a.Name)__vs__$($b.Name)"
                    Domain        = 'extreme_large'
                    Group         = $group
                    Case          = "$($a.Name) vs $($b.Name)"
                    Mode          = $spec.Mode
                    CliArgs       = (@($spec.BaseArgs) + @($a.FullName, $b.FullName))
                    ExpectCodes   = @(0, 1)
                    Bytes         = $totalBytes
                    IsLarge       = $true
                    TimeoutMs     = (Get-DynamicTimeoutMs -Bytes $totalBytes -IsLargeBucket $true -SmallMs $SmallTimeoutMs -LargeBaseSec $LargeTimeoutSec)
                    MaxWsMiB      = if ($MaxPeakWsMiB -gt 0) { $MaxPeakWsMiB * $spec.MemMultiplier } else { 0 }
                    MergeInputs   = @()
                    MergeOut      = ''
                    CheckFolderJson = $false
                })
            }
        }
    }
}

# Handle -Resume / -RetryFailed
$runDir = ''
$skipPassedKeys = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
$retryOnlyKeys = $null

if ($Resume) {
    if (-not (Test-Path -LiteralPath $Resume -PathType Container)) { throw "未找到 Resume 目录：$Resume" }
    $runDir = (Resolve-Path -LiteralPath $Resume).Path
    $resFile = Join-Path $runDir 'results.jsonl'
    if (Test-Path -LiteralPath $resFile -PathType Leaf) {
        foreach ($line in [System.IO.File]::ReadLines($resFile)) {
            if ([string]::IsNullOrWhiteSpace($line)) { continue }
            try {
                $obj = $line | ConvertFrom-Json -Depth 6
                if ($obj.ok -eq $true -and $obj.key) { [void]$skipPassedKeys.Add([string]$obj.key) }
            } catch { }
        }
    }
} elseif ($RetryFailed) {
    if (-not (Test-Path -LiteralPath $RetryFailed -PathType Container)) { throw "未找到 RetryFailed 目录：$RetryFailed" }
    $srcRunDir = (Resolve-Path -LiteralPath $RetryFailed).Path
    $latestByKey = @{}
    $resFile = Join-Path $srcRunDir 'results.jsonl'
    if (Test-Path -LiteralPath $resFile -PathType Leaf) {
        foreach ($line in [System.IO.File]::ReadLines($resFile)) {
            if ([string]::IsNullOrWhiteSpace($line)) { continue }
            try {
                $obj = $line | ConvertFrom-Json -Depth 6
                if ($obj.key) { $latestByKey[[string]$obj.key] = ($obj.ok -eq $true) }
            } catch { }
        }
    }
    $retryOnlyKeys = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($kv in $latestByKey.GetEnumerator()) {
        if (-not $kv.Value) { [void]$retryOnlyKeys.Add($kv.Key) }
    }
}

$selectedTasks = [System.Collections.Generic.List[object]]::new()
foreach ($t in $allTasks) {
    if ($skipPassedKeys.Contains($t.Key)) { continue }
    if ($null -ne $retryOnlyKeys -and -not $retryOnlyKeys.Contains($t.Key)) { continue }
    $selectedTasks.Add($t)
    if ($MaxCases -gt 0 -and $selectedTasks.Count -ge $MaxCases) { break }
}

$fastTasks = @($selectedTasks | Where-Object { -not $_.IsLarge })
$largeTasks = @($selectedTasks | Where-Object { $_.IsLarge })
$totalBytesAll = ($selectedTasks | Measure-Object -Property Bytes -Sum).Sum
if ($null -eq $totalBytesAll) { $totalBytesAll = 0 }
$totalGiB = [Math]::Round($totalBytesAll / 1GB, 3)

Write-Output ("=== Compare Corpus Stress Plan ===")
Write-Output ("CORPUS_ROOT={0}" -f $CorpusRoot)
Write-Output ("COMPARE_EXE={0} (Asan={1})" -f $CompareExe, $Asan.IsPresent)
Write-Output ("DISCOVERED={0}; SELECTED={1} (fast={2}, large={3}); SKIPPED_PASSED={4}; UNPAIRED={5}; DATA_GIB={6}" -f
    $allTasks.Count, $selectedTasks.Count, $fastTasks.Count, $largeTasks.Count, $skipPassedKeys.Count, $skippedUnpaired, $totalGiB)
Write-Output ("CONCURRENCY: fastWorkers={0} (recycleEvery={1}), largeWorkers={2}, largeThresholdMiB={3}, maxPeakWsMiB={4}" -f
    $Workers, $RecycleEvery, $LargeWorkers, $LargeThresholdMiB, $MaxPeakWsMiB)

if ($DryRun) {
    $byGrp = @($selectedTasks | Group-Object Group | Sort-Object Name)
    foreach ($g in $byGrp) {
        $gBytes = ($g.Group | Measure-Object -Property Bytes -Sum).Sum
        Write-Output ("  [DryRun] {0}: cases={1}, sizeMiB={2}" -f $g.Name, $g.Count, [Math]::Round(($gBytes ?? 0) / 1MB, 2))
    }
    Write-Output ("RESULT=CORPUS_STRESS_DRYRUN; selected={0}; dataGiB={1}" -f $selectedTasks.Count, $totalGiB)
    exit 0
}

if ($selectedTasks.Count -eq 0) {
    Write-Output ("RESULT=CORPUS_STRESS_EMPTY; discovered={0}; skippedPassed={1}; hint=往 {2} 对应子目录放入真实样本后再运行" -f
        $allTasks.Count, $skipPassedKeys.Count, $CorpusRoot)
    exit 0
}

if ([string]::IsNullOrWhiteSpace($runDir)) {
    $runId = (Get-Date).ToString('yyyyMMdd_HHmmss') + "_" + $PID
    $runDir = if (-not [string]::IsNullOrWhiteSpace($LogDir)) { $LogDir } else { Join-Path (Join-Path $CorpusRoot '_runs') $runId }
}
New-Item -ItemType Directory -Path $runDir -Force | Out-Null
New-Item -ItemType Directory -Path $mergeTempRoot -Force | Out-Null

$resultsJsonlPath = Join-Path $runDir 'results.jsonl'
$failuresJsonlPath = Join-Path $runDir 'failures.jsonl'
$summaryJsonPath = Join-Path $runDir 'summary.json'
Write-Output ("RUN_DIR={0}" -f $runDir)

$utf8NoBom = [System.Text.UTF8Encoding]::new($false)
$logSync = [object]::new()
$state = [hashtable]::Synchronized(@{
    Done      = 0
    Passed    = 0
    Failed    = 0
    Fallbacks = 0
    Total     = $selectedTasks.Count
    LastPrint = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
})
$totalSw = [System.Diagnostics.Stopwatch]::StartNew()

$resWriter = [System.IO.StreamWriter]::new($resultsJsonlPath, $true, $utf8NoBom)
$failWriter = [System.IO.StreamWriter]::new($failuresJsonlPath, $true, $utf8NoBom)

try {
    # Phase A: Fast Bucket (< LargeThresholdMiB) via persistent --cli-batch-stdin multi-worker pool with worker recycle
    if ($fastTasks.Count -gt 0) {
        $effectiveWorkers = [Math]::Min($Workers, $fastTasks.Count)
        if ($SingleProcess) { $effectiveWorkers = 1 }
        $buckets = [System.Collections.Generic.List[object]]::new()
        for ($w = 0; $w -lt $effectiveWorkers; $w++) {
            $buckets.Add([pscustomobject]@{ Id = $w; Items = [System.Collections.Generic.List[object]]::new() })
        }
        for ($i = 0; $i -lt $fastTasks.Count; $i++) {
            $buckets[$i % $effectiveWorkers].Items.Add($fastTasks[$i])
        }

        $buckets | ForEach-Object -Parallel {
            $bucket = $_.Items
            $exe = $using:CompareExe
            $dir = $using:exeDir
            $pathEnv = $using:runPath
            $recycleLimit = $using:RecycleEvery
            $sync = $using:logSync
            $rw = $using:resWriter
            $fw = $using:failWriter
            $st = $using:state
            $swTotal = $using:totalSw
            $singleMode = $using:SingleProcess.IsPresent
            $utf8 = [System.Text.UTF8Encoding]::new($false)

            function Get-FileSha256Hex([string]$FilePath) {
                $sha = [System.Security.Cryptography.SHA256]::Create()
                $fs = [System.IO.File]::OpenRead($FilePath)
                try {
                    return [Convert]::ToHexString($sha.ComputeHash($fs))
                } finally {
                    $fs.Dispose()
                    $sha.Dispose()
                }
            }

            function Start-BatchWorker {
                $psi = [System.Diagnostics.ProcessStartInfo]::new()
                $psi.FileName = $exe
                $psi.WorkingDirectory = $dir
                $psi.UseShellExecute = $false
                $psi.CreateNoWindow = $true
                $psi.RedirectStandardInput = $true
                $psi.RedirectStandardOutput = $true
                $psi.RedirectStandardError = $true
                $psi.StandardInputEncoding = $utf8
                $psi.StandardOutputEncoding = $utf8
                $psi.StandardErrorEncoding = $utf8
                [void]$psi.ArgumentList.Add('--cli-batch-stdin')
                $psi.Environment['PATH'] = $pathEnv
                $psi.Environment['QT_QPA_PLATFORM'] = 'offscreen'
                $p = [System.Diagnostics.Process]::new()
                $p.StartInfo = $psi
                [void]$p.Start()
                return $p
            }

            function Stop-BatchWorker($p) {
                if ($null -eq $p) { return }
                try {
                    if (-not $p.HasExited) {
                        try { $p.StandardInput.Close() } catch { }
                        if (-not $p.WaitForExit(1500)) { $p.Kill($true) }
                    }
                } catch { }
                try { $p.Dispose() } catch { }
            }

            $worker = $null
            $usedInWorker = 0
            try {
                foreach ($task in $bucket) {
                    $preHashes = @{}
                    if ($task.MergeInputs -and $task.MergeInputs.Count -gt 0) {
                        foreach ($mi in $task.MergeInputs) {
                            $preHashes[$mi] = Get-FileSha256Hex $mi
                        }
                    }

                    $sw = [System.Diagnostics.Stopwatch]::StartNew()
                    $exitCode = -1
                    $outText = ''
                    $errText = ''

                    if ($singleMode) {
                        $psi = [System.Diagnostics.ProcessStartInfo]::new()
                        $psi.FileName = $exe
                        $psi.WorkingDirectory = $dir
                        $psi.UseShellExecute = $false
                        $psi.CreateNoWindow = $true
                        $psi.RedirectStandardOutput = $true
                        $psi.RedirectStandardError = $true
                        $psi.StandardOutputEncoding = $utf8
                        $psi.StandardErrorEncoding = $utf8
                        foreach ($a in $task.CliArgs) { [void]$psi.ArgumentList.Add($a) }
                        $psi.Environment['PATH'] = $pathEnv
                        $psi.Environment['QT_QPA_PLATFORM'] = 'offscreen'
                        $proc = [System.Diagnostics.Process]::new()
                        $proc.StartInfo = $psi
                        [void]$proc.Start()
                        $ot = $proc.StandardOutput.ReadToEndAsync()
                        $et = $proc.StandardError.ReadToEndAsync()
                        if (-not $proc.WaitForExit($task.TimeoutMs)) {
                            try { $proc.Kill($true) } catch { }
                            $exitCode = -999
                            $errText = "TIMEOUT after $($task.TimeoutMs)ms"
                        } else {
                            $exitCode = $proc.ExitCode
                            $outText = $ot.GetAwaiter().GetResult()
                            $errText = $et.GetAwaiter().GetResult()
                        }
                        $proc.Dispose()
                    } else {
                        if ($null -eq $worker -or $worker.HasExited -or $usedInWorker -ge $recycleLimit) {
                            Stop-BatchWorker $worker
                            $worker = Start-BatchWorker
                            $usedInWorker = 0
                        }
                        try {
                            $reqJson = ConvertTo-Json -InputObject @($task.CliArgs) -Compress
                            $worker.StandardInput.WriteLine($reqJson)
                            $worker.StandardInput.Flush()
                            $readTask = $worker.StandardOutput.ReadLineAsync()
                            if ($readTask.Wait($task.TimeoutMs)) {
                                $respLine = $readTask.Result
                                if ($null -eq $respLine) {
                                    $worker.WaitForExit(1000) | Out-Null
                                    $exitCode = if ($worker.HasExited) { $worker.ExitCode } else { -998 }
                                    $errText = "WORKER_EOF_CRASH exit=$exitCode"
                                    Stop-BatchWorker $worker
                                    $worker = $null
                                } else {
                                    $resp = $respLine | ConvertFrom-Json -Depth 8
                                    $exitCode = [int]$resp.exitCode
                                    $outText = [string]$resp.stdout
                                    $errText = [string]$resp.stderr
                                    $usedInWorker++
                                }
                            } else {
                                $exitCode = -999
                                $errText = "TIMEOUT after $($task.TimeoutMs)ms"
                                Stop-BatchWorker $worker
                                $worker = $null
                            }
                        } catch {
                            $exitCode = -997
                            $errText = $_.Exception.Message
                            Stop-BatchWorker $worker
                            $worker = $null
                        }
                    }
                    $sw.Stop()

                    # Evaluate assertions & invariants
                    $ok = ($exitCode -in $task.ExpectCodes)
                    $detail = ''
                    $hasNotice = $false
                    if ($task.Mode.StartsWith('text-structured:') -and -not [string]::IsNullOrWhiteSpace($outText)) {
                        try {
                            $pOut = $outText | ConvertFrom-Json -Depth 6
                            if (-not [string]::IsNullOrWhiteSpace($pOut.notice)) { $hasNotice = $true }
                        } catch { }
                    }
                    if (-not $ok) {
                        $detail = "unexpected exit=$exitCode (expect=$($task.ExpectCodes -join ',')); $($errText.Trim())"
                    }
                    if ($ok -and $task.MergeOut) {
                        $outExists = (Test-Path -LiteralPath $task.MergeOut -PathType Leaf) -and ((Get-Item -LiteralPath $task.MergeOut).Length -gt 0)
                        if (-not $outExists) {
                            $ok = $false
                            $detail = 'merge output missing or empty'
                        } else {
                            foreach ($kv in $preHashes.GetEnumerator()) {
                                $postHash = Get-FileSha256Hex $kv.Key
                                if ($postHash -ne $kv.Value) {
                                    $ok = $false
                                    $detail = "INPUT_TAMPERED: $($kv.Key)"
                                    break
                                }
                            }
                        }
                        if (Test-Path -LiteralPath $task.MergeOut) {
                            Remove-Item -LiteralPath $task.MergeOut -Force -ErrorAction SilentlyContinue
                        }
                    } elseif ($task.MergeOut -and (Test-Path -LiteralPath $task.MergeOut)) {
                        Remove-Item -LiteralPath $task.MergeOut -Force -ErrorAction SilentlyContinue
                    }

                    $quotedArgs = @($task.CliArgs | ForEach-Object { if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } })
                    $repro = "`"$exe`" " + ($quotedArgs -join ' ')
                    $rec = [ordered]@{
                        key        = $task.Key
                        group      = $task.Group
                        mode       = $task.Mode
                        ok         = $ok
                        exitCode   = $exitCode
                        elapsedMs  = $sw.ElapsedMilliseconds
                        bytes      = $task.Bytes
                        peakWsMiB  = 0
                        notice     = $hasNotice
                        detail     = if ($detail.Length -gt 400) { $detail.Substring(0, 400) } else { $detail }
                        reproCmd   = if (-not $ok) { $repro } else { '' }
                    }
                    $jsonLine = $rec | ConvertTo-Json -Compress -Depth 5

                    [System.Threading.Monitor]::Enter($sync)
                    try {
                        $rw.WriteLine($jsonLine)
                        $rw.Flush()
                        if (-not $ok) {
                            $fw.WriteLine($jsonLine)
                            $fw.Flush()
                            $st.Failed = [int]$st.Failed + 1
                        } else {
                            $st.Passed = [int]$st.Passed + 1
                        }
                        if ($hasNotice) { $st.Fallbacks = [int]$st.Fallbacks + 1 }
                        $st.Done = [int]$st.Done + 1
                        $nowMs = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
                        if (($st.Done % 100 -eq 0) -or (($nowMs - [long]$st.LastPrint) -ge 5000) -or ($st.Done -eq $st.Total)) {
                            $st.LastPrint = $nowMs
                            $sec = [Math]::Max(0.1, $swTotal.Elapsed.TotalSeconds)
                            Write-Output ("[PROGRESS] {0}/{1} passed={2} failed={3} rate={4:F1}/s elapsed={5:F1}s" -f
                                $st.Done, $st.Total, $st.Passed, $st.Failed, ($st.Done / $sec), $sec)
                        }
                    } finally {
                        [System.Threading.Monitor]::Exit($sync)
                    }
                }
            } finally {
                Stop-BatchWorker $worker
            }
        } -ThrottleLimit $effectiveWorkers
    }

    # Phase B: Large Bucket (>= LargeThresholdMiB / extreme_large / folder comparisons) with PeakWorkingSet64 tracking
    if ($largeTasks.Count -gt 0) {
        $largeTasks | ForEach-Object -Parallel {
            $task = $_
            $exe = $using:CompareExe
            $dir = $using:exeDir
            $pathEnv = $using:runPath
            $sync = $using:logSync
            $rw = $using:resWriter
            $fw = $using:failWriter
            $st = $using:state
            $swTotal = $using:totalSw
            $utf8 = [System.Text.UTF8Encoding]::new($false)

            $sw = [System.Diagnostics.Stopwatch]::StartNew()
            $psi = [System.Diagnostics.ProcessStartInfo]::new()
            $psi.FileName = $exe
            $psi.WorkingDirectory = $dir
            $psi.UseShellExecute = $false
            $psi.CreateNoWindow = $true
            $psi.RedirectStandardOutput = $true
            $psi.RedirectStandardError = $true
            $psi.StandardOutputEncoding = $utf8
            $psi.StandardErrorEncoding = $utf8
            foreach ($a in $task.CliArgs) { [void]$psi.ArgumentList.Add($a) }
            $psi.Environment['PATH'] = $pathEnv
            $psi.Environment['QT_QPA_PLATFORM'] = 'offscreen'

            $proc = [System.Diagnostics.Process]::new()
            $proc.StartInfo = $psi
            [void]$proc.Start()
            $outTask = $proc.StandardOutput.ReadToEndAsync()
            $errTask = $proc.StandardError.ReadToEndAsync()

            $peakWsBytes = [int64]0
            $peakPrivBytes = [int64]0
            $timedOut = $false
            try {
                while (-not $proc.WaitForExit(100)) {
                    try {
                        $proc.Refresh()
                        if ($proc.PeakWorkingSet64 -gt $peakWsBytes) { $peakWsBytes = $proc.PeakWorkingSet64 }
                        if ($proc.PrivateMemorySize64 -gt $peakPrivBytes) { $peakPrivBytes = $proc.PrivateMemorySize64 }
                    } catch { }
                    if ($sw.ElapsedMilliseconds -ge $task.TimeoutMs) {
                        $timedOut = $true
                        try { $proc.Kill($true) } catch { }
                        break
                    }
                }
                if (-not $timedOut) {
                    try { $proc.Refresh() } catch { }
                    try { if ($proc.PeakWorkingSet64 -gt $peakWsBytes) { $peakWsBytes = $proc.PeakWorkingSet64 } } catch { }
                    try { if ($proc.PrivateMemorySize64 -gt $peakPrivBytes) { $peakPrivBytes = $proc.PrivateMemorySize64 } } catch { }
                }
                $exitCode = if ($timedOut) { -999 } else { $proc.ExitCode }
                $outText = if ($timedOut) { '' } else { $outTask.GetAwaiter().GetResult() }
                $errText = if ($timedOut) { "TIMEOUT after $($task.TimeoutMs)ms" } else { $errTask.GetAwaiter().GetResult() }
            } finally {
                $proc.Dispose()
            }
            $sw.Stop()

            $peakWsMiB = [Math]::Round($peakWsBytes / 1MB, 2)
            $peakPrivMiB = [Math]::Round($peakPrivBytes / 1MB, 2)
            $codeOk = ($exitCode -in $task.ExpectCodes)
            $memOk = ($task.MaxWsMiB -le 0) -or ($peakWsMiB -le [double]$task.MaxWsMiB)
            $ok = $codeOk -and $memOk
            $detail = ''

            if (-not $codeOk) {
                $detail = "unexpected exit=$exitCode (expect=$($task.ExpectCodes -join ',')); $($errText.Trim())"
            } elseif (-not $memOk) {
                $detail = "PeakWsMiB=$peakWsMiB exceeded ceiling $($task.MaxWsMiB) MiB"
            }
            if ($ok -and $task.CheckFolderJson) {
                $fmOk = $false
                try {
                    $fm = $outText | ConvertFrom-Json -Depth 8
                    $fmOk = ($fm.mode -eq 'folder-merge') -and ([int]$fm.totalCount -gt 0)
                } catch { }
                if (-not $fmOk) {
                    $ok = $false
                    $detail = 'invalid folder-merge JSON output'
                }
            }
            if ($task.MergeOut) {
                if ($ok) {
                    $outValid = (Test-Path -LiteralPath $task.MergeOut -PathType Leaf) -and ((Get-Item -LiteralPath $task.MergeOut).Length -gt 0)
                    if (-not $outValid) {
                        $ok = $false
                        $detail = 'large merge output missing or empty'
                    }
                }
                if (Test-Path -LiteralPath $task.MergeOut) {
                    Remove-Item -LiteralPath $task.MergeOut -Force -ErrorAction SilentlyContinue
                }
            }

            $quotedArgs = @($task.CliArgs | ForEach-Object { if ($_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } })
            $repro = "`"$exe`" " + ($quotedArgs -join ' ')
            $rec = [ordered]@{
                key         = $task.Key
                group       = $task.Group
                mode        = $task.Mode
                ok          = $ok
                exitCode    = $exitCode
                elapsedMs   = $sw.ElapsedMilliseconds
                bytes       = $task.Bytes
                peakWsMiB   = $peakWsMiB
                peakPrivMiB = $peakPrivMiB
                detail      = if ($detail.Length -gt 400) { $detail.Substring(0, 400) } else { $detail }
                reproCmd    = if (-not $ok) { $repro } else { '' }
            }
            $jsonLine = $rec | ConvertTo-Json -Compress -Depth 5

            [System.Threading.Monitor]::Enter($sync)
            try {
                $rw.WriteLine($jsonLine)
                $rw.Flush()
                if (-not $ok) {
                    $fw.WriteLine($jsonLine)
                    $fw.Flush()
                    $st.Failed = [int]$st.Failed + 1
                } else {
                    $st.Passed = [int]$st.Passed + 1
                }
                $st.Done = [int]$st.Done + 1
                $sec = [Math]::Max(0.1, $swTotal.Elapsed.TotalSeconds)
                Write-Output ("[LARGE] {0}/{1} {2} ok={3} exit={4} ms={5} peakWs={6}MiB" -f
                    $st.Done, $st.Total, $task.Key, $ok, $exitCode, $sw.ElapsedMilliseconds, $peakWsMiB)
            } finally {
                [System.Threading.Monitor]::Exit($sync)
            }
        } -ThrottleLimit $LargeWorkers
    }
} finally {
    $resWriter.Dispose()
    $failWriter.Dispose()
    if (Test-Path -LiteralPath $mergeTempRoot) {
        Remove-Item -LiteralPath $mergeTempRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}

$totalSw.Stop()

# Aggregate summary directly from streaming results.jsonl (bounded top-N memory)
$slowest = [System.Collections.Generic.List[object]]::new()
$heaviestMem = [System.Collections.Generic.List[object]]::new()
$failByGroup = @{}
$aggTotal = 0
$aggPassed = 0
$aggFailed = 0
$aggBytes = [int64]0

if (Test-Path -LiteralPath $resultsJsonlPath -PathType Leaf) {
    foreach ($line in [System.IO.File]::ReadLines($resultsJsonlPath)) {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        try {
            $r = $line | ConvertFrom-Json -Depth 6
        } catch { continue }
        $aggTotal++
        if ($r.ok -eq $true) { $aggPassed++ } else {
            $aggFailed++
            $g = [string]$r.group
            $failByGroup[$g] = ([int]($failByGroup[$g] ?? 0)) + 1
        }
        $aggBytes += [int64]($r.bytes ?? 0)
        $slowest.Add([pscustomobject]@{ key = $r.key; mode = $r.mode; elapsedMs = [int64]$r.elapsedMs; sizeMiB = [Math]::Round(([int64]($r.bytes ?? 0)) / 1MB, 2) })
        if ($slowest.Count -ge 200) {
            $trimmedSlow = @($slowest | Sort-Object elapsedMs -Descending | Select-Object -First 10)
            $slowest.Clear()
            foreach ($x in $trimmedSlow) { $slowest.Add($x) }
        }
        if ([double]($r.peakWsMiB ?? 0) -gt 0) {
            $heaviestMem.Add([pscustomobject]@{ key = $r.key; mode = $r.mode; peakWsMiB = [double]$r.peakWsMiB; sizeMiB = [Math]::Round(([int64]($r.bytes ?? 0)) / 1MB, 2) })
            if ($heaviestMem.Count -ge 200) {
                $trimmedMem = @($heaviestMem | Sort-Object peakWsMiB -Descending | Select-Object -First 10)
                $heaviestMem.Clear()
                foreach ($x in $trimmedMem) { $heaviestMem.Add($x) }
            }
        }
    }
}

$topSlow = @($slowest | Sort-Object elapsedMs -Descending | Select-Object -First 10)
$topMem = @($heaviestMem | Sort-Object peakWsMiB -Descending | Select-Object -First 10)
$elapsedSec = [Math]::Max(0.001, $totalSw.Elapsed.TotalSeconds)
$throughputMiBs = [Math]::Round(($aggBytes / 1MB) / $elapsedSec, 2)

$summary = [ordered]@{
    corpusRoot       = $CorpusRoot
    compareExe       = $CompareExe
    asan             = $Asan.IsPresent
    runDir           = $runDir
    thisRunSelected  = $selectedTasks.Count
    thisRunPassed    = $state.Passed
    thisRunFailed    = $state.Failed
    cumulativeTotal  = $aggTotal
    cumulativePassed = $aggPassed
    cumulativeFailed = $aggFailed
    skippedUnpaired  = $skippedUnpaired
    fallbacks        = $state.Fallbacks
    dataGiB          = [Math]::Round($aggBytes / 1GB, 3)
    elapsedMs        = $totalSw.ElapsedMilliseconds
    throughputMiBs   = $throughputMiBs
    failuresByGroup  = $failByGroup
    topSlowest       = $topSlow
    topPeakMemory    = $topMem
}
$summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $summaryJsonPath -Encoding utf8

$statusTag = if ($state.Failed -eq 0) { 'PASS' } else { 'FAIL' }
Write-Output ("RESULT=CORPUS_STRESS_{0}; passed={1}/{2}; failed={3}; dataGiB={4}; throughput={5}MiB/s; elapsedMs={6}; runDir={7}" -f
    $statusTag, $state.Passed, $selectedTasks.Count, $state.Failed, [Math]::Round($aggBytes / 1GB, 3), $throughputMiBs, $totalSw.ElapsedMilliseconds, $runDir)

if ($state.Failed -gt 0) {
    Write-Output ("FAILED_LOG={0} (使用 -RetryFailed `"{1}`" 一键仅重跑失败用例)" -f $failuresJsonlPath, $runDir)
    exit 1
}
exit 0
