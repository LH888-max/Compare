#Requires -Version 7.0
<#
.SYNOPSIS
    Fetch real public datasets and official malformed test suites into _real_samples/ (zero synthetic data).
.DESCRIPTION
    Supports four composable profiles:
      - Malformed     : 12 official conformance/malformed suites covering JSON/TOML/YAML/HTML/XML/PNG/CSV/ZipSlip/Office/Media/PDF/PE
      - WorkflowLarge : GB-scale real samples across ALL workflows (1+ GB XML text, 1.7 GB / 12M-row TSV + 10 GB CSV, 123-324 MP NASA/ESA images,
                        172k-file Linux 6.12.6 vs 6.12.7 folder trees, 160+ MB Electron PE pairs, 1-4 GB 4K Blender MKV/MOV media, 100+ MB real .reg)
      - Large         : Multi-GB ISOs & large compressed source archives into _real_samples/12_large_stress/
      - Extreme100GB  : 90-105 GB real non-sparse single-file stress datasets (OSM Planet PBF ~90 GB & full enwiki XML ~24 GB bz2 / ~100 GB text),
                        optionally placed in -ExtremeDir (or $env:BFC_EXTREME_SAMPLES_DIR) for dual-drive storage without hardcoding drive letters.
      - All           : Runs Malformed + WorkflowLarge + Large (add -IncludeExtreme for Extreme100GB).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile Malformed
    pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile WorkflowLarge
    pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile Large -MaxLargeGB 35
    pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile Extreme100GB -ExtremeDir C:\CompareLargeSamples
#>
[CmdletBinding()]
param(
    [ValidateSet('Malformed', 'WorkflowLarge', 'Large', 'Extreme100GB', 'All')]
    [string]$Profile = 'Malformed',
    [double]$MaxLargeGB = 35.0,
    [string]$ExtremeDir = '',
    [switch]$IncludeExtreme,
    [switch]$DryRun,
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$samplesRoot = Join-Path $repoRoot '_real_samples'
$officialDir = Join-Path $samplesRoot '00_malformed_edge\official_suites'
$largeDir = Join-Path $samplesRoot '12_large_stress'
$helperPy = Join-Path $PSScriptRoot 'download_sample_helper.py'

if ([string]::IsNullOrWhiteSpace($ExtremeDir)) {
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_EXTREME_SAMPLES_DIR)) {
        $ExtremeDir = $env:BFC_EXTREME_SAMPLES_DIR
    } else {
        $ExtremeDir = Join-Path $largeDir 'extreme_100gb'
    }
}

$pythonCmd = Get-Command 'python' -ErrorAction SilentlyContinue
if (-not $pythonCmd) { $pythonCmd = Get-Command 'python3' -ErrorAction SilentlyContinue }
if (-not $pythonCmd) { throw '未找到 Python 3（fetch_real_samples.ps1 需要 Python 执行多线程断点续传与流式解压）。' }
$pythonExe = $pythonCmd.Source

$malformedSuites = @(
    [ordered]@{
        name        = 'json_test_suite'
        url         = 'https://github.com/nst/JSONTestSuite/archive/refs/heads/master.zip'
        subPath     = 'test_parsing'
        extensions  = @('.json')
        description = 'Official nst/JSONTestSuite (~318 valid/invalid JSON edge cases)'
    },
    [ordered]@{
        name        = 'toml_test'
        url         = 'https://github.com/toml-lang/toml-test/archive/refs/heads/main.zip'
        subPath     = 'tests'
        extensions  = @('.toml')
        description = 'Official toml-lang/toml-test (~785 valid/invalid TOML conformance cases)'
    },
    [ordered]@{
        name        = 'yaml_test_suite'
        url         = 'https://github.com/yaml/yaml-test-suite/archive/refs/heads/main.zip'
        subPath     = 'src'
        extensions  = @('.yaml')
        description = 'Official yaml/yaml-test-suite (~351 YAML edge/malformed cases)'
    },
    [ordered]@{
        name        = 'html5lib_tests'
        url         = 'https://github.com/html5lib/html5lib-tests/archive/refs/heads/master.zip'
        subPath     = ''
        extensions  = @('.dat', '.test', '.html')
        description = 'Official html5lib-tests malformed HTML tokenizer & tree cases'
    },
    [ordered]@{
        name        = 'libxml2_xml_errors'
        url         = 'https://github.com/GNOME/libxml2/archive/refs/heads/master.zip'
        subPath     = 'test/errors'
        extensions  = @('.xml')
        description = 'Official GNOME/libxml2 malformed & edge XML conformance suite'
    },
    [ordered]@{
        name        = 'pngsuite'
        url         = 'http://www.schaik.com/pngsuite/PngSuite-2017jul19.zip'
        subPath     = ''
        extensions  = @('.png')
        description = 'Official PngSuite valid/corrupt/interlaced/16-bit PNG suite'
    },
    [ordered]@{
        name        = 'csv_spectrum'
        url         = 'https://github.com/max-mapper/csv-spectrum/archive/refs/heads/master.zip'
        subPath     = 'csvs'
        extensions  = @('.csv')
        description = 'Official csv-spectrum tricky quoting/newline/UTF-8 CSV edge cases'
    },
    [ordered]@{
        name        = 'snyk_zip_slip'
        url         = 'https://github.com/snyk/zip-slip-vulnerability/archive/refs/heads/master.zip'
        subPath     = 'archives'
        extensions  = @('.zip', '.tar', '.gz', '.jar', '.war')
        description = 'Official Snyk zip-slip path-traversal malformed archives'
    },
    [ordered]@{
        name        = 'calamine_office'
        url         = 'https://github.com/tafia/calamine/archive/refs/heads/master.zip'
        subPath     = 'tests'
        extensions  = @('.xls', '.xlsx', '.xlsm', '.xlsb', '.ods')
        description = 'Official calamine edge/malformed Excel & ODS workbook fixtures'
    },
    [ordered]@{
        name        = 'taglib_media'
        url         = 'https://github.com/taglib/taglib/archive/refs/heads/master.zip'
        subPath     = 'tests/data'
        extensions  = @('.mp3', '.mp4', '.m4a', '.flac', '.ogg', '.wav', '.aiff', '.opus')
        description = 'Official TagLib edge/malformed audio/video metadata fixtures'
    },
    [ordered]@{
        name        = 'qpdf_pdf'
        url         = 'https://github.com/qpdf/qpdf/archive/refs/heads/main.zip'
        subPath     = 'qpdf/qtest/qpdf'
        extensions  = @('.pdf')
        description = 'Official qpdf encrypted/broken-xref/edge PDF fixtures'
        maxFiles    = 120
    },
    [ordered]@{
        name        = 'goblin_pe'
        url         = 'https://github.com/m4b/goblin/archive/refs/heads/master.zip'
        subPath     = 'tests/bins'
        extensions  = @('.exe', '.dll', '.o', '.obj', '.bin')
        description = 'Official Rust goblin harmless edge/malformed binary & PE fixtures'
        maxFiles    = 80
    }
)

# Multi-GB / large real workflow samples across all 12 workflows
$workflowLargeArtifacts = @(
    # 02_text: 1+ GB real Wikipedia XML pair + Loghub real production logs
    [ordered]@{
        name        = 'enwiki-latest-pages-articles-multistream2.xml-p41243p151573.bz2'
        url         = 'https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-pages-articles-multistream2.xml-p41243p151573.bz2'
        destDir     = '12_large_stress'
        connections = 1
        approxMB    = 391
        category    = 'large_text_bz2'
    },
    [ordered]@{
        name        = 'loghub_master.zip'
        url         = 'https://github.com/logpai/loghub/archive/refs/heads/master.zip'
        destDir     = '02_text\_downloads'
        connections = 2
        approxMB    = 45
        category    = 'real_prod_logs'
    },
    # 01_table: 1.7 GB / 12M-row GeoNames TSV + 10+ GB OpenFoodFacts global CSV
    [ordered]@{
        name        = 'geonames_allCountries.zip'
        url         = 'https://download.geonames.org/export/dump/allCountries.zip'
        destDir     = '01_table\_downloads'
        connections = 4
        approxMB    = 404
        category    = 'large_tsv_12m_rows'
    },
    [ordered]@{
        name        = 'en.openfoodfacts.org.products.csv.gz'
        url         = 'https://static.openfoodfacts.org/data/en.openfoodfacts.org.products.csv.gz'
        destDir     = '12_large_stress'
        connections = 1
        approxMB    = 1506
        category    = 'large_csv_10gb'
    },
    # 07_image: 123-324 MP real ESA Hubble & Webb full-res originals
    [ordered]@{
        name        = 'esa_hubble_orion_324mp_heic0601a.jpg'
        url         = 'https://cdn.esahubble.org/archives/images/large/heic0601a.jpg'
        destDir     = '07_image'
        connections = 4
        approxMB    = 43
        category    = 'ultra_res_image_324mp'
    },
    [ordered]@{
        name        = 'esa_webb_carina_123mp_weic2205a.jpg'
        url         = 'https://cdn.esawebb.org/archives/images/large/weic2205a.jpg'
        destDir     = '07_image'
        connections = 4
        approxMB    = 18
        category    = 'ultra_res_image_123mp'
    },
    [ordered]@{
        name        = 'esa_webb_cartwheel_weic2208a.jpg'
        url         = 'https://cdn.esawebb.org/archives/images/large/weic2208a.jpg'
        destDir     = '07_image'
        connections = 4
        approxMB    = 24
        category    = 'ultra_res_image'
    },
    # 04_folder & 08_archive: adjacent Linux 6.12.7 kernel (paired with existing 6.12.6 => 172k real files)
    [ordered]@{
        name        = 'linux-6.12.7.tar.xz'
        url         = 'https://mirrors.tuna.tsinghua.edu.cn/kernel/v6.x/linux-6.12.7.tar.xz'
        destDir     = '12_large_stress'
        connections = 4
        approxMB    = 142
        category    = 'large_tar_xz_adjacent'
    },
    # 09_pe_executable: adjacent 160+ MB Electron PE binaries
    [ordered]@{
        name        = 'electron-v33.2.0-win32-x64.zip'
        url         = 'https://github.com/electron/electron/releases/download/v33.2.0/electron-v33.2.0-win32-x64.zip'
        destDir     = '09_pe_executable\_downloads'
        connections = 4
        approxMB    = 110
        category    = 'large_pe_pair'
    },
    [ordered]@{
        name        = 'electron-v33.2.1-win32-x64.zip'
        url         = 'https://github.com/electron/electron/releases/download/v33.2.1/electron-v33.2.1-win32-x64.zip'
        destDir     = '09_pe_executable\_downloads'
        connections = 4
        approxMB    = 110
        category    = 'large_pe_pair'
    },
    # 10_media: 705 MB - 4.2 GB real Blender 4K/1080p open movies
    [ordered]@{
        name        = 'ToS-4k-1920.mov.zip'
        url         = 'https://download.blender.org/demo/movies/ToS/ToS-4k-1920.mov.zip'
        destDir     = '10_media\_downloads'
        connections = 4
        approxMB    = 705
        category    = 'large_media_4k_mov'
    },
    [ordered]@{
        name        = 'Sintel.2010.1080p.mkv.zip'
        url         = 'https://download.blender.org/durian/movies/Sintel.2010.1080p.mkv.zip'
        destDir     = '10_media\_downloads'
        connections = 4
        approxMB    = 1125
        category    = 'large_media_mkv'
    },
    [ordered]@{
        name        = 'Sintel.2010.4k.mkv.zip'
        url         = 'https://download.blender.org/durian/movies/Sintel.2010.4k.mkv.zip'
        destDir     = '10_media\_downloads'
        connections = 4
        approxMB    = 4300
        category    = 'large_media_4k_mkv'
    }
)

# Public authoritative multi-GB ISOs & large archives (~20-35 GB total in 12_large_stress)
$largeArtifacts = @(
    [ordered]@{
        name        = 'sqlite-amalgamation-3490100.zip'
        url         = 'https://www.sqlite.org/2025/sqlite-amalgamation-3490100.zip'
        approxMB    = 3
        connections = 2
        category    = 'archive_source'
    },
    [ordered]@{
        name        = 'linux-6.12.6.tar.xz'
        url         = 'https://mirrors.tuna.tsinghua.edu.cn/kernel/v6.x/linux-6.12.6.tar.xz'
        approxMB    = 145
        connections = 4
        category    = 'large_tar_xz'
    },
    [ordered]@{
        name        = 'llvm-project-19.1.7.src.tar.xz'
        url         = 'https://github.com/llvm/llvm-project/releases/download/llvmorg-19.1.7/llvm-project-19.1.7.src.tar.xz'
        approxMB    = 140
        connections = 4
        category    = 'large_tar_xz'
    },
    [ordered]@{
        name        = 'ubuntu-24.04.2-desktop-amd64.iso'
        url         = 'https://old-releases.ubuntu.com/releases/24.04.2/ubuntu-24.04.2-desktop-amd64.iso'
        approxMB    = 6050
        connections = 4
        category    = 'multi_gb_binary_iso'
    },
    [ordered]@{
        name        = 'ubuntu-24.04.4-desktop-amd64.iso'
        url         = 'https://mirrors.tuna.tsinghua.edu.cn/ubuntu-releases/24.04/ubuntu-24.04.4-desktop-amd64.iso'
        approxMB    = 6350
        connections = 6
        category    = 'multi_gb_binary_iso_adjacent'
    },
    [ordered]@{
        name        = 'debian-12.9.0-amd64-DVD-1.iso'
        url         = 'https://cdimage.debian.org/cdimage/archive/12.9.0/amd64/iso-dvd/debian-12.9.0-amd64-DVD-1.iso'
        approxMB    = 3800
        connections = 4
        category    = 'multi_gb_binary_iso'
    },
    [ordered]@{
        name        = 'debian-13.8.0-amd64-DVD-1.iso'
        url         = 'https://mirrors.tuna.tsinghua.edu.cn/debian-cd/current/amd64/iso-dvd/debian-13.8.0-amd64-DVD-1.iso'
        approxMB    = 3790
        connections = 6
        category    = 'multi_gb_binary_iso_adjacent'
    },
    [ordered]@{
        name        = 'enwiki-latest-pages-articles-multistream1.xml-p1p41242.bz2'
        url         = 'https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-pages-articles-multistream1.xml-p1p41242.bz2'
        approxMB    = 288
        connections = 1
        category    = 'large_xml_bz2'
    }
)

# 90-105 GB real non-sparse single-file extreme stress artifacts (dual-drive capable: PBF -> -ExtremeDir, enwiki bz2 -> 12_large_stress)
$extremeArtifacts = @(
    [ordered]@{
        name        = 'planet-latest.osm.pbf'
        url         = 'https://ftp5.gwdg.de/pub/misc/openstreetmap/planet.openstreetmap.org/pbf/planet-latest.osm.pbf'
        approxMB    = 92100
        connections = 6
        targetPool  = 'extreme'
        category    = 'extreme_90gb_binary_pbf'
    },
    [ordered]@{
        name        = 'enwiki-latest-pages-articles.xml.bz2'
        url         = 'https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-pages-articles.xml.bz2'
        approxMB    = 24805
        connections = 1
        targetPool  = 'large'
        category    = 'extreme_24gb_bz2_100gb_text'
    }
)

function Invoke-DownloadFile {
    param(
        [Parameter(Mandatory = $true)][string]$Url,
        [Parameter(Mandatory = $true)][string]$Destination,
        [int]$Connections = 1
    )
    $dlArgs = @($helperPy, 'download', '--url', $Url, '--dest', $Destination, '--connections', "$Connections")
    if ($Force) { $dlArgs += '--force' }
    & $pythonExe @dlArgs
    if ($LASTEXITCODE -ne 0) {
        throw "下载失败（exit=$LASTEXITCODE）：$Url -> $Destination"
    }
}

if ($DryRun) {
    Write-Output "=== DRY RUN: fetch_real_samples.ps1 (Profile=$Profile, MaxLargeGB=$MaxLargeGB, ExtremeDir=$ExtremeDir) ==="
    if ($Profile -in @('Malformed', 'All')) {
        Write-Output "[Malformed Official Suites -> $officialDir]"
        foreach ($s in $malformedSuites) {
            Write-Output ("  - {0,-20} : {1}" -f $s.name, $s.description)
        }
    }
    if ($Profile -in @('WorkflowLarge', 'All')) {
        Write-Output "[Workflow Large Public Samples -> $samplesRoot]"
        foreach ($a in $workflowLargeArtifacts) {
            Write-Output ("  - {0,-62} ~{1,5} MB -> {2}" -f $a.name, $a.approxMB, $a.destDir)
        }
    }
    if ($Profile -in @('Large', 'All')) {
        Write-Output "[Large ISOs & Archives -> $largeDir]"
        foreach ($a in $largeArtifacts) {
            Write-Output ("  - {0,-62} ~{1,5} MB [{2}]" -f $a.name, $a.approxMB, $a.category)
        }
    }
    if ($Profile -eq 'Extreme100GB' -or ($Profile -eq 'All' -and $IncludeExtreme)) {
        Write-Output "[Extreme 90-105 GB Real Single-File Samples -> $ExtremeDir]"
        foreach ($a in $extremeArtifacts) {
            Write-Output ("  - {0,-62} ~{1,6} MB [{2}]" -f $a.name, $a.approxMB, $a.category)
        }
    }
    Write-Output 'RESULT=FETCH_DRY_RUN_OK'
    exit 0
}

# 1. Malformed Official Suites (12 suites covering all workflows)
if ($Profile -in @('Malformed', 'All')) {
    $fetchedSuites = [System.Collections.Generic.List[object]]::new()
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
            Invoke-DownloadFile -Url $suite.url -Destination $zipPath -Connections 2
            Expand-Archive -LiteralPath $zipPath -DestinationPath $extractDir -Force

            if (Test-Path -LiteralPath $destSuiteDir) {
                Remove-Item -LiteralPath $destSuiteDir -Recurse -Force
            }
            New-Item -ItemType Directory -Path $destSuiteDir -Force | Out-Null

            $topDirs = @(Get-ChildItem -LiteralPath $extractDir -Directory)
            $rootFolder = if ($topDirs.Count -eq 1) { $topDirs[0] } else { $null }
            $scanBase = if ($rootFolder -and $suite.subPath) {
                Join-Path $rootFolder.FullName $suite.subPath
            } elseif ($rootFolder) {
                $rootFolder.FullName
            } else {
                $extractDir
            }

            $copied = 0
            $limit = if ($suite.Contains('maxFiles')) { [int]$suite.maxFiles } else { 0 }
            if (Test-Path -LiteralPath $scanBase -PathType Container) {
                $srcFiles = @(Get-ChildItem -LiteralPath $scanBase -Recurse -File -ErrorAction SilentlyContinue |
                    Where-Object { $_.Extension.ToLowerInvariant() -in $suite.extensions } |
                    Sort-Object FullName)
                if ($limit -gt 0 -and $srcFiles.Count -gt $limit) {
                    $srcFiles = @($srcFiles | Select-Object -First $limit)
                }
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

# 2. WorkflowLarge: GB-scale real samples across every workflow + extraction
if ($Profile -in @('WorkflowLarge', 'All')) {
    $wfSummary = [System.Collections.Generic.List[object]]::new()
    foreach ($art in $workflowLargeArtifacts) {
        $targetDir = Join-Path $samplesRoot $art.destDir
        $destFile = Join-Path $targetDir $art.name
        Invoke-DownloadFile -Url $art.url -Destination $destFile -Connections $art.connections
        $sz = (Get-Item -LiteralPath $destFile).Length
        $wfSummary.Add([ordered]@{ name = $art.name; dest = $art.destDir; bytes = $sz; category = $art.category })
    }

    # Decompress real 1+ GB Wikipedia XML text pair into 02_text/large_text/
    $largeTextDir = Join-Path $samplesRoot '02_text\large_text'
    $ms1Bz2 = Join-Path $largeDir 'enwiki-latest-pages-articles-multistream1.xml-p1p41242.bz2'
    $ms2Bz2 = Join-Path $largeDir 'enwiki-latest-pages-articles-multistream2.xml-p41243p151573.bz2'
    if (Test-Path -LiteralPath $ms1Bz2 -PathType Leaf) {
        & $pythonExe $helperPy decompress --src $ms1Bz2 --dest (Join-Path $largeTextDir 'enwiki_multistream1_real.xml') --kind bz2
    }
    if (Test-Path -LiteralPath $ms2Bz2 -PathType Leaf) {
        & $pythonExe $helperPy decompress --src $ms2Bz2 --dest (Join-Path $largeTextDir 'enwiki_multistream2_real.xml') --kind bz2
    }

    # Extract Loghub real production logs into 02_text/loghub/
    $loghubZip = Join-Path $samplesRoot '02_text\_downloads\loghub_master.zip'
    $loghubOut = Join-Path $samplesRoot '02_text\loghub'
    if ((Test-Path -LiteralPath $loghubZip -PathType Leaf) -and ($Force -or -not (Test-Path -LiteralPath $loghubOut))) {
        $tmpLog = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_loghub_" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
        try {
            Expand-Archive -LiteralPath $loghubZip -DestinationPath $tmpLog -Force
            New-Item -ItemType Directory -Path $loghubOut -Force | Out-Null
            Get-ChildItem -LiteralPath $tmpLog -Recurse -File -Filter '*.log' | ForEach-Object {
                Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $loghubOut $_.Name) -Force
            }
            Write-Output "[OK] Extracted Loghub real production logs -> $loghubOut"
        } finally {
            if (Test-Path -LiteralPath $tmpLog) { Remove-Item -LiteralPath $tmpLog -Recurse -Force -ErrorAction SilentlyContinue }
        }
    }

    # Decompress 1.7 GB / 12M-row GeoNames TSV & 10+ GB OpenFoodFacts CSV into 01_table/large_table/
    $largeTableDir = Join-Path $samplesRoot '01_table\large_table'
    $geoZip = Join-Path $samplesRoot '01_table\_downloads\geonames_allCountries.zip'
    if (Test-Path -LiteralPath $geoZip -PathType Leaf) {
        & $pythonExe $helperPy decompress --src $geoZip --dest (Join-Path $largeTableDir 'geonames_allCountries_12m.tsv') --kind zip-member --member 'allCountries.txt'
    }
    $offGz = Join-Path $largeDir 'en.openfoodfacts.org.products.csv.gz'
    if (Test-Path -LiteralPath $offGz -PathType Leaf) {
        & $pythonExe $helperPy decompress --src $offGz --dest (Join-Path $largeTableDir 'openfoodfacts_global_products.csv') --kind gz
    }

    # Extract 86k-file adjacent Linux 6.12.6 vs 6.12.7 trees into 04_folder/linux_large_pair/
    $k6Tar = Join-Path $largeDir 'linux-6.12.6.tar.xz'
    $k7Tar = Join-Path $largeDir 'linux-6.12.7.tar.xz'
    $linuxPairRoot = Join-Path $samplesRoot '04_folder\linux_large_pair'
    if (Test-Path -LiteralPath $k6Tar -PathType Leaf) {
        & $pythonExe $helperPy extract-tar --src $k6Tar --dest (Join-Path $linuxPairRoot 'left')
    }
    if (Test-Path -LiteralPath $k7Tar -PathType Leaf) {
        & $pythonExe $helperPy extract-tar --src $k7Tar --dest (Join-Path $linuxPairRoot 'right')
    }

    # Extract adjacent 160+ MB Electron PE binaries into 09_pe_executable/large_pe/
    $largePeDir = Join-Path $samplesRoot '09_pe_executable\large_pe'
    foreach ($ver in @('v33.2.0', 'v33.2.1')) {
        $ezip = Join-Path $samplesRoot "09_pe_executable\_downloads\electron-$ver-win32-x64.zip"
        if (Test-Path -LiteralPath $ezip -PathType Leaf) {
            & $pythonExe $helperPy decompress --src $ezip --dest (Join-Path $largePeDir "electron_${ver}.exe") --kind zip-member --member 'electron.exe'
            & $pythonExe $helperPy decompress --src $ezip --dest (Join-Path $largePeDir "ffmpeg_${ver}.dll") --kind zip-member --member 'ffmpeg.dll'
        }
    }

    # Extract Blender 4K/1080p media into 10_media/large_media/
    $largeMediaDir = Join-Path $samplesRoot '10_media\large_media'
    foreach ($pair in @(
        @{ zip = 'ToS-4k-1920.mov.zip'; out = 'tears_of_steel_4k.mov'; ext = '.mov' },
        @{ zip = 'Sintel.2010.1080p.mkv.zip'; out = 'sintel_1080p.mkv'; ext = '.mkv' },
        @{ zip = 'Sintel.2010.4k.mkv.zip'; out = 'sintel_4k.mkv'; ext = '.mkv' }
    )) {
        $mzip = Join-Path $samplesRoot "10_media\_downloads\$($pair.zip)"
        if (Test-Path -LiteralPath $mzip -PathType Leaf) {
            & $pythonExe $helperPy decompress --src $mzip --dest (Join-Path $largeMediaDir $pair.out) --kind zip-member --member $pair.ext
        }
    }

    # Export real 50-150 MB Windows UTF-16LE registry hives into 11_registry/large_registry/ (read-only reg export)
    $regDir = Join-Path $samplesRoot '11_registry\large_registry'
    New-Item -ItemType Directory -Path $regDir -Force | Out-Null
    $regExe = Join-Path $env:SystemRoot 'System32\reg.exe'
    if (Test-Path -LiteralPath $regExe -PathType Leaf) {
        $regClasses = Join-Path $regDir 'hklm_software_classes_real.reg'
        $regMs = Join-Path $regDir 'hklm_software_microsoft_windows_real.reg'
        if ($Force -or -not (Test-Path -LiteralPath $regClasses)) {
            & $regExe export 'HKLM\SOFTWARE\Classes' $regClasses /y | Out-Null
            Write-Output "[OK] Exported real registry: $regClasses ($([Math]::Round((Get-Item $regClasses).Length / 1MB, 2)) MiB)"
        }
        if ($Force -or -not (Test-Path -LiteralPath $regMs)) {
            & $regExe export 'HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion' $regMs /y | Out-Null
            Write-Output "[OK] Exported real registry: $regMs ($([Math]::Round((Get-Item $regMs).Length / 1MB, 2)) MiB)"
        }
    }

    # Assemble real cross-format mixed folder pair (04_folder/mixed_multiformat_v1 vs v2) from real samples only
    $mixLeft = Join-Path $samplesRoot '04_folder\mixed_multiformat_v1'
    $mixRight = Join-Path $samplesRoot '04_folder\mixed_multiformat_v2'
    if ($Force -or -not (Test-Path -LiteralPath $mixLeft)) {
        New-Item -ItemType Directory -Path $mixLeft, $mixRight -Force | Out-Null
        $realPairs = @(
            @('02_text\thesis_9mb_rev1.docx', '02_text\thesis_9mb_rev2.docx', 'docs\thesis.docx'),
            @('02_text\book_effective_cpp_18mb.pdf', '02_text\book_cpp_ruminations_16mb.pdf', 'docs\manual.pdf'),
            @('01_table\finance_erp_gbk_v1.csv', '01_table\finance_erp_gbk_v2.csv', 'tables\finance.csv'),
            @('07_image\esa_webb_carina_123mp_weic2205a.jpg', '07_image\esa_webb_cartwheel_weic2208a.jpg', 'media\space.jpg'),
            @('02_text\sql_export_utf16le_v1.sql', '02_text\sql_export_utf16le_v2.sql', 'sql\schema.sql')
        )
        foreach ($rp in $realPairs) {
            $srcA = Join-Path $samplesRoot $rp[0]
            $srcB = Join-Path $samplesRoot $rp[1]
            if ((Test-Path -LiteralPath $srcA) -and (Test-Path -LiteralPath $srcB)) {
                $dstA = Join-Path $mixLeft $rp[2]
                $dstB = Join-Path $mixRight $rp[2]
                New-Item -ItemType Directory -Path (Split-Path $dstA -Parent), (Split-Path $dstB -Parent) -Force | Out-Null
                Copy-Item -LiteralPath $srcA -Destination $dstA -Force
                Copy-Item -LiteralPath $srcB -Destination $dstB -Force
            }
        }
        Write-Output "[OK] Assembled real cross-format mixed folder pair -> $mixLeft / $mixRight"
    }

    $wfManifest = [ordered]@{
        updatedAt = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ssK')
        artifacts = $wfSummary
    }
    $wfManifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $samplesRoot 'WORKFLOW_LARGE_MANIFEST.json') -Encoding utf8
}

# 3. Large: Multi-GB ISOs & source archives
if ($Profile -in @('Large', 'All')) {
    $fetchedLarge = [System.Collections.Generic.List[object]]::new()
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
        Invoke-DownloadFile -Url $art.url -Destination $destFile -Connections $art.connections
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

# 4. Extreme100GB: 90-105 GB single-file real non-sparse stress pool (dual-drive capable)
if ($Profile -eq 'Extreme100GB' -or ($Profile -eq 'All' -and $IncludeExtreme)) {
    New-Item -ItemType Directory -Path $ExtremeDir -Force | Out-Null
    New-Item -ItemType Directory -Path $largeDir -Force | Out-Null
    $extList = [System.Collections.Generic.List[object]]::new()
    foreach ($art in $extremeArtifacts) {
        $poolDir = if ($art.targetPool -eq 'large') { $largeDir } else { $ExtremeDir }
        $destFile = Join-Path $poolDir $art.name
        Invoke-DownloadFile -Url $art.url -Destination $destFile -Connections $art.connections
        $sz = (Get-Item -LiteralPath $destFile).Length
        $extList.Add([ordered]@{ name = $art.name; url = $art.url; destDir = $poolDir; bytes = $sz; category = $art.category })
    }
    $extManifest = [ordered]@{
        updatedAt  = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ssK')
        extremeDir = $ExtremeDir
        artifacts  = $extList
    }
    $extManifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $ExtremeDir 'MANIFEST.json') -Encoding utf8
    # Record external pool pointer (ignored by git inside _real_samples) so test_real_samples.ps1 discovers it without hardcoded paths
    Set-Content -LiteralPath (Join-Path $largeDir 'extreme_pool_path.txt') -Value $ExtremeDir -Encoding utf8
}

Write-Output "RESULT=FETCH_REAL_SAMPLES_OK; profile=$Profile"
exit 0
