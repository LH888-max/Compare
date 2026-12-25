#Requires -Version 7.0
<#
.SYNOPSIS
    Fetch real public datasets and official malformed test suites into _real_samples/ (zero synthetic data).
.DESCRIPTION
    Downloads official conformance/malformed suites (JSONTestSuite, toml-test, yaml-test-suite, html5lib-tests)
    into _real_samples/00_malformed_edge/official_suites/ and optional real large public archives/datasets
    (target ~20-30 GB when -Profile Large or -Profile All is used) into _real_samples/12_large_stress/.
.EXAMPLE
    pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile Malformed
    pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile All -DryRun
    pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile Large -MaxLargeGB 25
#>
[CmdletBinding()]
param(
    [ValidateSet('Malformed', 'Large', 'All')]
    [string]$Profile = 'Malformed',
    [double]$MaxLargeGB = 25.0,
    [switch]$DryRun,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$samplesRoot = Join-Path $repoRoot '_real_samples'
$officialDir = Join-Path $samplesRoot '00_malformed_edge\official_suites'
$largeDir = Join-Path $samplesRoot '12_large_stress'

$malformedSuites = @(
    [ordered]@{
        name        = 'json_test_suite'
        url         = 'https://github.com/nst/JSONTestSuite/archive/refs/heads/master.zip'
        subPath     = 'test_parsing'
        extensions  = @('.json')
        description = 'Official nst/JSONTestSuite (~318 valid/invalid/indeterminate JSON edge cases)'
    },
    [ordered]@{
        name        = 'toml_test'
        url         = 'https://github.com/toml-lang/toml-test/archive/refs/heads/main.zip'
        subPath     = 'tests'
        extensions  = @('.toml')
        description = 'Official toml-lang/toml-test (~600+ valid/invalid TOML conformance cases)'
    },
    [ordered]@{
        name        = 'yaml_test_suite'
        url         = 'https://github.com/yaml/yaml-test-suite/archive/refs/heads/main.zip'
        subPath     = 'src'
        extensions  = @('.yaml')
        description = 'Official yaml/yaml-test-suite (~400+ YAML edge/malformed cases)'
    },
    [ordered]@{
        name        = 'html5lib_tests'
        url         = 'https://github.com/html5lib/html5lib-tests/archive/refs/heads/master.zip'
        subPath     = ''
        extensions  = @('.dat', '.test', '.html')
        description = 'Official html5lib-tests malformed HTML tree-construction & tokenizer cases'
    }
)

# Public authoritative real-world large artifacts (~20-30 GB total when full set is fetched)
$largeArtifacts = @(
    [ordered]@{
        name       = 'sqlite-amalgamation-3490100.zip'
        url        = 'https://www.sqlite.org/2025/sqlite-amalgamation-3490100.zip'
        approxMB   = 3
        category   = 'archive_source'
    },
    [ordered]@{
        name       = 'linux-6.12.6.tar.xz'
        url        = 'https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.12.6.tar.xz'
        approxMB   = 145
        category   = 'large_tar_xz'
    },
    [ordered]@{
        name       = 'llvm-project-19.1.7.src.tar.xz'
        url        = 'https://github.com/llvm/llvm-project/releases/download/llvmorg-19.1.7/llvm-project-19.1.7.src.tar.xz'
        approxMB   = 140
        category   = 'large_tar_xz'
    },
    [ordered]@{
        name       = 'ubuntu-24.04.2-desktop-amd64.iso'
        url        = 'https://releases.ubuntu.com/24.04.2/ubuntu-24.04.2-desktop-amd64.iso'
        approxMB   = 6000
        category   = 'multi_gb_binary_iso'
    },
    [ordered]@{
        name       = 'debian-12.9.0-amd64-DVD-1.iso'
        url        = 'https://cdimage.debian.org/cdimage/archive/12.9.0/amd64/iso-dvd/debian-12.9.0-amd64-DVD-1.iso'
        approxMB   = 3800
        category   = 'multi_gb_binary_iso'
    },
    [ordered]@{
        name       = 'enwiki-latest-pages-articles-multistream1.xml-p1p41242.bz2'
        url        = 'https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-pages-articles-multistream1.xml-p1p41242.bz2'
        approxMB   = 270
        category   = 'large_xml_bz2'
    },
    [ordered]@{
        name       = 'enwiki-latest-abstract.xml.gz'
        url        = 'https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-abstract.xml.gz'
        approxMB   = 850
        category   = 'large_xml_gz'
    }
)

function Invoke-DownloadFile {
    param(
        [Parameter(Mandatory = $true)][string]$Url,
        [Parameter(Mandatory = $true)][string]$Destination
    )
    $parent = Split-Path $Destination -Parent
    if ($parent) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
    $curl = Get-Command 'curl.exe' -ErrorAction SilentlyContinue
    if ($curl) {
        & $curl.Source -fL --retry 3 --retry-delay 2 --connect-timeout 20 -C - -o $Destination $Url
        if ($LASTEXITCODE -ne 0) {
            throw "curl.exe 下载失败（exit=$LASTEXITCODE）：$Url"
        }
        return
    }
    Invoke-WebRequest -Uri $Url -OutFile $Destination -UseBasicParsing -TimeoutSec 300
}

if ($DryRun) {
    Write-Output "=== DRY RUN: fetch_real_samples.ps1 (Profile=$Profile, MaxLargeGB=$MaxLargeGB) ==="
    if ($Profile -in @('Malformed', 'All')) {
        Write-Output "[Malformed Official Suites -> $officialDir]"
        foreach ($s in $malformedSuites) {
            Write-Output ("  - {0,-18} : {1} ({2})" -f $s.name, $s.description, $s.url)
        }
    }
    if ($Profile -in @('Large', 'All')) {
        Write-Output "[Large Public Samples -> $largeDir]"
        foreach ($a in $largeArtifacts) {
            Write-Output ("  - {0,-58} ~{1,5} MB [{2}]" -f $a.name, $a.approxMB, $a.category)
        }
    }
    Write-Output "RESULT=FETCH_DRY_RUN_OK"
    exit 0
}

$fetchedSuites = [System.Collections.Generic.List[object]]::new()
if ($Profile -in @('Malformed', 'All')) {
    New-Item -ItemType Directory -Path $officialDir -Force | Out-Null
    $tmpRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_fetch_" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
    New-Item -ItemType Directory -Path $tmpRoot -Force | Out-Null
    try {
        foreach ($suite in $malformedSuites) {
            $destSuiteDir = Join-Path $officialDir $suite.name
            $existingCount = if (Test-Path -LiteralPath $destSuiteDir -PathType Container) {
                @(Get-ChildItem -LiteralPath $destSuiteDir -Recurse -File -ErrorAction SilentlyContinue).Count
            } else { 0 }

            if (-not $Force -and $existingCount -gt 0) {
                Write-Output "[SKIP] $($suite.name): already present ($existingCount files)"
                $fetchedSuites.Add([ordered]@{ name = $suite.name; url = $suite.url; files = $existingCount; status = 'cached' })
                continue
            }

            Write-Output "[FETCH] $($suite.name) <- $($suite.url)"
            $zipPath = Join-Path $tmpRoot "$($suite.name).zip"
            $extractDir = Join-Path $tmpRoot "extract_$($suite.name)"
            Invoke-DownloadFile -Url $suite.url -Destination $zipPath
            Expand-Archive -LiteralPath $zipPath -DestinationPath $extractDir -Force

            if (Test-Path -LiteralPath $destSuiteDir) {
                Remove-Item -LiteralPath $destSuiteDir -Recurse -Force
            }
            New-Item -ItemType Directory -Path $destSuiteDir -Force | Out-Null

            $rootFolder = Get-ChildItem -LiteralPath $extractDir -Directory | Select-Object -First 1
            $scanBase = if ($rootFolder -and $suite.subPath) {
                Join-Path $rootFolder.FullName $suite.subPath
            } elseif ($rootFolder) {
                $rootFolder.FullName
            } else {
                $extractDir
            }

            $copied = 0
            if (Test-Path -LiteralPath $scanBase -PathType Container) {
                $srcFiles = @(Get-ChildItem -LiteralPath $scanBase -Recurse -File |
                    Where-Object { $_.Extension.ToLowerInvariant() -in $suite.extensions })
                foreach ($sf in $srcFiles) {
                    $rel = [System.IO.Path]::GetRelativePath($scanBase, $sf.FullName)
                    $outPath = Join-Path $destSuiteDir $rel
                    $outParent = Split-Path $outPath -Parent
                    if ($outParent) { New-Item -ItemType Directory -Path $outParent -Force | Out-Null }
                    Copy-Item -LiteralPath $sf.FullName -Destination $outPath -Force
                    $copied++
                }
            }
            Write-Output "[OK] $($suite.name): extracted $copied files"
            $fetchedSuites.Add([ordered]@{ name = $suite.name; url = $suite.url; files = $copied; status = 'downloaded' })
        }
    } finally {
        if (Test-Path -LiteralPath $tmpRoot) {
            Remove-Item -LiteralPath $tmpRoot -Recurse -Force -ErrorAction SilentlyContinue
        }
    }

    $manifest = [ordered]@{
        updatedAt = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ssK')
        suites    = $fetchedSuites
    }
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $officialDir 'MANIFEST.json') -Encoding utf8
}

$fetchedLarge = [System.Collections.Generic.List[object]]::new()
if ($Profile -in @('Large', 'All')) {
    New-Item -ItemType Directory -Path $largeDir -Force | Out-Null
    $budgetBytes = [int64]($MaxLargeGB * 1GB)
    $usedBytes = [int64]0
    foreach ($art in $largeArtifacts) {
        $destFile = Join-Path $largeDir $art.name
        if (-not $Force -and (Test-Path -LiteralPath $destFile -PathType Leaf)) {
            $sz = (Get-Item -LiteralPath $destFile).Length
            $usedBytes += $sz
            Write-Output "[SKIP] $($art.name): already present ($([Math]::Round($sz / 1MB, 2)) MB)"
            $fetchedLarge.Add([ordered]@{ name = $art.name; url = $art.url; bytes = $sz; status = 'cached' })
            continue
        }
        $estBytes = [int64]($art.approxMB * 1MB)
        if (($usedBytes + $estBytes) -gt $budgetBytes) {
            Write-Output "[BUDGET_SKIP] $($art.name): exceeds MaxLargeGB=$MaxLargeGB"
            continue
        }
        Write-Output "[FETCH] $($art.name) (~$($art.approxMB) MB) <- $($art.url)"
        Invoke-DownloadFile -Url $art.url -Destination $destFile
        $sz = (Get-Item -LiteralPath $destFile).Length
        $usedBytes += $sz
        $fetchedLarge.Add([ordered]@{ name = $art.name; url = $art.url; bytes = $sz; status = 'downloaded' })
    }

    $largeManifest = [ordered]@{
        updatedAt  = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ssK')
        totalBytes = $usedBytes
        artifacts  = $fetchedLarge
    }
    $largeManifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $largeDir 'MANIFEST.json') -Encoding utf8
}

Write-Output "RESULT=FETCH_REAL_SAMPLES_OK; profile=$Profile"
exit 0
