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
    },
    # 01_table: NOAA GHCND fixed-width tables (GB-scale CSV diff + large multi-table SQLite built locally from real datasets)
    [ordered]@{
        name        = 'noaa_ghcnd_stations_fixed.txt'
        url         = 'https://www.ncei.noaa.gov/pub/data/ghcn/daily/ghcnd-stations.txt'
        destDir     = '01_table'
        connections = 2
        approxMB    = 11
        category    = 'fixed_width_table'
    },
    [ordered]@{
        name        = 'noaa_ghcnd_inventory_fixed.txt'
        url         = 'https://www.ncei.noaa.gov/pub/data/ghcn/daily/ghcnd-inventory.txt'
        destDir     = '01_table'
        connections = 2
        approxMB    = 35
        category    = 'fixed_width_table'
    },
    [ordered]@{
        name        = 'noaa_ghcnd_2024.csv.gz'
        url         = 'https://www.ncei.noaa.gov/pub/data/ghcn/daily/by_year/2024.csv.gz'
        destDir     = '01_table\_downloads'
        connections = 6
        approxMB    = 168
        category    = 'large_csv_adjacent_pair'
    },
    [ordered]@{
        name        = 'noaa_ghcnd_2025.csv.gz'
        url         = 'https://www.ncei.noaa.gov/pub/data/ghcn/daily/by_year/2025.csv.gz'
        destDir     = '01_table\_downloads'
        connections = 6
        approxMB    = 158
        category    = 'large_csv_adjacent_pair'
    },
    # 02_text: real PPTX / ODT documents + 181 MiB GeoJSON
    [ordered]@{
        name        = 'poi_sample_show.pptx'
        url         = 'https://raw.githubusercontent.com/apache/poi/trunk/test-data/slideshow/SampleShow.pptx'
        destDir     = '02_text'
        connections = 1
        approxMB    = 1
        category    = 'office_pptx'
    },
    [ordered]@{
        name        = 'poi_table_test.pptx'
        url         = 'https://raw.githubusercontent.com/apache/poi/trunk/test-data/slideshow/table_test.pptx'
        destDir     = '02_text'
        connections = 1
        approxMB    = 1
        category    = 'office_pptx'
    },
    [ordered]@{
        name        = 'pypptx_test.pptx'
        url         = 'https://raw.githubusercontent.com/scanny/python-pptx/master/tests/test_files/test.pptx'
        destDir     = '02_text'
        connections = 1
        approxMB    = 1
        category    = 'office_pptx'
    },
    [ordered]@{
        name        = 'libreoffice_tdf100033_1.odt'
        url         = 'https://raw.githubusercontent.com/LibreOffice/core/master/sw/qa/extras/odfimport/data/tdf100033_1.odt'
        destDir     = '02_text'
        connections = 1
        approxMB    = 1
        category    = 'office_odt'
    },
    [ordered]@{
        name        = 'libreoffice_tdf100033_2.odt'
        url         = 'https://raw.githubusercontent.com/LibreOffice/core/master/sw/qa/extras/odfimport/data/tdf100033_2.odt'
        destDir     = '02_text'
        connections = 1
        approxMB    = 1
        category    = 'office_odt'
    },
    [ordered]@{
        name        = 'libreoffice_fdo38244.odt'
        url         = 'https://raw.githubusercontent.com/LibreOffice/core/master/sw/qa/extras/odfexport/data/fdo38244.odt'
        destDir     = '02_text'
        connections = 1
        approxMB    = 1
        category    = 'office_odt'
    },
    [ordered]@{
        name        = 'libreoffice_fdo60769.odt'
        url         = 'https://raw.githubusercontent.com/LibreOffice/core/master/sw/qa/extras/odfexport/data/fdo60769.odt'
        destDir     = '02_text'
        connections = 1
        approxMB    = 1
        category    = 'office_odt'
    },
    [ordered]@{
        name        = 'sf_citylots_190mb.json'
        url         = 'https://raw.githubusercontent.com/zemirco/sf-city-lots-json/master/citylots.json'
        destDir     = '02_text\large_text'
        connections = 4
        approxMB    = 181
        category    = 'large_structured_json'
    },
    # 03_text_merge: 9 MB 3-way C merge (SQLite 3.47/3.48/3.49) + JSON/YAML/TOML/XML structured 3-way merges
    [ordered]@{
        name        = 'sqlite-amalgamation-3470200.zip'
        url         = 'https://www.sqlite.org/2024/sqlite-amalgamation-3470200.zip'
        destDir     = '03_text_merge\_downloads'
        connections = 2
        approxMB    = 3
        category    = 'large_text_merge_c'
    },
    [ordered]@{
        name        = 'sqlite-amalgamation-3480000.zip'
        url         = 'https://www.sqlite.org/2025/sqlite-amalgamation-3480000.zip'
        destDir     = '03_text_merge\_downloads'
        connections = 2
        approxMB    = 3
        category    = 'large_text_merge_c'
    },
    [ordered]@{
        name        = 'k8s_swagger_base.json'
        url         = 'https://raw.githubusercontent.com/kubernetes/kubernetes/v1.30.0/api/openapi-spec/swagger.json'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 3
        category    = 'structured_merge_json'
    },
    [ordered]@{
        name        = 'k8s_swagger_left.json'
        url         = 'https://raw.githubusercontent.com/kubernetes/kubernetes/v1.31.0/api/openapi-spec/swagger.json'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 3
        category    = 'structured_merge_json'
    },
    [ordered]@{
        name        = 'k8s_swagger_right.json'
        url         = 'https://raw.githubusercontent.com/kubernetes/kubernetes/v1.32.0/api/openapi-spec/swagger.json'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 3
        category    = 'structured_merge_json'
    },
    [ordered]@{
        name        = 'linguist_base.yml'
        url         = 'https://raw.githubusercontent.com/github-linguist/linguist/v7.29.0/lib/linguist/languages.yml'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_yaml'
    },
    [ordered]@{
        name        = 'linguist_left.yml'
        url         = 'https://raw.githubusercontent.com/github-linguist/linguist/v8.0.0/lib/linguist/languages.yml'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_yaml'
    },
    [ordered]@{
        name        = 'linguist_right.yml'
        url         = 'https://raw.githubusercontent.com/github-linguist/linguist/v9.0.0/lib/linguist/languages.yml'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_yaml'
    },
    [ordered]@{
        name        = 'ruff_cargo_base.toml'
        url         = 'https://raw.githubusercontent.com/astral-sh/ruff/0.7.0/Cargo.lock'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_toml'
    },
    [ordered]@{
        name        = 'ruff_cargo_left.toml'
        url         = 'https://raw.githubusercontent.com/astral-sh/ruff/0.8.0/Cargo.lock'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_toml'
    },
    [ordered]@{
        name        = 'ruff_cargo_right.toml'
        url         = 'https://raw.githubusercontent.com/astral-sh/ruff/0.9.0/Cargo.lock'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_toml'
    },
    [ordered]@{
        name        = 'cldr_zh_base.xml'
        url         = 'https://raw.githubusercontent.com/unicode-org/cldr/release-44/common/main/zh.xml'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_xml'
    },
    [ordered]@{
        name        = 'cldr_zh_left.xml'
        url         = 'https://raw.githubusercontent.com/unicode-org/cldr/release-45/common/main/zh.xml'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_xml'
    },
    [ordered]@{
        name        = 'cldr_zh_right.xml'
        url         = 'https://raw.githubusercontent.com/unicode-org/cldr/release-46/common/main/zh.xml'
        destDir     = '03_text_merge'
        connections = 1
        approxMB    = 1
        category    = 'structured_merge_xml'
    },
    # 07_image: animated WebP & ICO real pairs
    [ordered]@{
        name        = 'animated_webp_v1.webp'
        url         = 'https://www.gstatic.com/webp/animated/1.webp'
        destDir     = '07_image'
        connections = 1
        approxMB    = 1
        category    = 'animated_webp'
    },
    [ordered]@{
        name        = 'animated_webp_v2.webp'
        url         = 'https://mathiasbynens.be/demo/animated-webp-supported.webp'
        destDir     = '07_image'
        connections = 1
        approxMB    = 1
        category    = 'animated_webp'
    },
    [ordered]@{
        name        = 'icon_terminal_v1.ico'
        url         = 'https://github.com/microsoft/terminal/raw/main/res/terminal.ico'
        destDir     = '07_image'
        connections = 1
        approxMB    = 1
        category    = 'ico_pair'
    },
    [ordered]@{
        name        = 'icon_vscode_v2.ico'
        url         = 'https://github.com/microsoft/vscode/raw/main/resources/win32/code.ico'
        destDir     = '07_image'
        connections = 1
        approxMB    = 1
        category    = 'ico_pair'
    },
    # 08_archive: official LZ4 tool to build genuine .tar.lz4 archives from real source trees
    [ordered]@{
        name        = 'lz4_win64_v1_10_0.zip'
        url         = 'https://github.com/lz4/lz4/releases/download/v1.10.0/lz4_win64_v1_10_0.zip'
        destDir     = '08_archive\_downloads'
        connections = 2
        approxMB    = 1
        category    = 'lz4_archiver_tool'
    },
    # 09_pe_executable: adjacent 180 MB ARM64 Windows PE pair
    [ordered]@{
        name        = 'electron-v33.2.0-win32-arm64.zip'
        url         = 'https://github.com/electron/electron/releases/download/v33.2.0/electron-v33.2.0-win32-arm64.zip'
        destDir     = '09_pe_executable\_downloads'
        connections = 4
        approxMB    = 115
        category    = 'large_pe_arm64_pair'
    },
    [ordered]@{
        name        = 'electron-v33.2.1-win32-arm64.zip'
        url         = 'https://github.com/electron/electron/releases/download/v33.2.1/electron-v33.2.1-win32-arm64.zip'
        destDir     = '09_pe_executable\_downloads'
        connections = 4
        approxMB    = 115
        category    = 'large_pe_arm64_pair'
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

# 44-103+ GiB real non-sparse extreme binary stress pool (ModelScope high-speed CDN + local real 100+ GiB bundle)
$extremeArtifacts = @(
    [ordered]@{
        name        = 'Qwen2.5-72B-Instruct-Q4_K_M.gguf'
        url         = 'https://modelscope.cn/models/bartowski/Qwen2.5-72B-Instruct-GGUF/resolve/master/Qwen2.5-72B-Instruct-Q4_K_M.gguf'
        approxMB    = 45220
        connections = 8
        targetPool  = 'extreme'
        category    = 'extreme_44gib_binary_gguf'
    },
    [ordered]@{
        name        = 'DeepSeek-R1-Distill-Llama-70B-Q5_K_M.gguf'
        url         = 'https://modelscope.cn/models/unsloth/DeepSeek-R1-Distill-Llama-70B-GGUF/resolve/master/DeepSeek-R1-Distill-Llama-70B-Q5_K_M.gguf'
        approxMB    = 47640
        connections = 8
        targetPool  = 'extreme'
        category    = 'extreme_46gib_binary_gguf'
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

# 2. WorkflowLarge: GB-scale real samples across every workflow + extraction (parallel download pool)
if ($Profile -in @('WorkflowLarge', 'All')) {
    $wfSummary = [System.Collections.Generic.List[object]]::new()
    $dlResults = @($workflowLargeArtifacts | ForEach-Object -Parallel {
        $art = $_
        $targetDir = Join-Path $using:samplesRoot $art.destDir
        $destFile = Join-Path $targetDir $art.name
        $dlArgs = @($using:helperPy, 'download', '--url', $art.url, '--dest', $destFile, '--connections', "$($art.connections)")
        if ($using:Force) { $dlArgs += '--force' }
        & $using:pythonExe @dlArgs
        if ($LASTEXITCODE -ne 0) {
            throw "下载失败（exit=$LASTEXITCODE）：$($art.url) -> $destFile"
        }
        $sz = (Get-Item -LiteralPath $destFile).Length
        [ordered]@{ name = $art.name; dest = $art.destDir; bytes = $sz; category = $art.category }
    } -ThrottleLimit 8)
    foreach ($item in $dlResults) { $wfSummary.Add($item) }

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

    # Decompress 1.7 GB / 12M-row GeoNames TSV, 13.6 GB OpenFoodFacts CSV, adjacent-year NOAA CSVs & 500 MB MTGJSON SQLite into 01_table/large_table/
    $largeTableDir = Join-Path $samplesRoot '01_table\large_table'
    $geoZip = Join-Path $samplesRoot '01_table\_downloads\geonames_allCountries.zip'
    if (Test-Path -LiteralPath $geoZip -PathType Leaf) {
        & $pythonExe $helperPy decompress --src $geoZip --dest (Join-Path $largeTableDir 'geonames_allCountries_12m.tsv') --kind zip-member --member 'allCountries.txt'
    }
    $offGz = Join-Path $largeDir 'en.openfoodfacts.org.products.csv.gz'
    if (Test-Path -LiteralPath $offGz -PathType Leaf) {
        & $pythonExe $helperPy decompress --src $offGz --dest (Join-Path $largeTableDir 'openfoodfacts_global_products.csv') --kind gz
    }
    foreach ($yr in @('2024', '2025')) {
        $noaaGz = Join-Path $samplesRoot "01_table\_downloads\noaa_ghcnd_${yr}.csv.gz"
        if (Test-Path -LiteralPath $noaaGz -PathType Leaf) {
            & $pythonExe $helperPy decompress --src $noaaGz --dest (Join-Path $largeTableDir "noaa_ghcnd_${yr}.csv") --kind gz
        }
    }
    $geoTsv = Join-Path $largeTableDir 'geonames_allCountries_12m.tsv'
    if (Test-Path -LiteralPath $geoTsv -PathType Leaf) {
        & $pythonExe $helperPy build-sqlite-tsv --src $geoTsv --dest (Join-Path $largeTableDir 'geonames_3m_real.sqlite') --max-rows 3000000
    }

    # Copy MB-scale Kubernetes OpenAPI JSON pair into 02_text/ & extract 9 MB SQLite 3-way C merge into 03_text_merge/
    $k8sL = Join-Path $samplesRoot '03_text_merge\k8s_swagger_left.json'
    $k8sR = Join-Path $samplesRoot '03_text_merge\k8s_swagger_right.json'
    if ((Test-Path -LiteralPath $k8sL -PathType Leaf) -and (Test-Path -LiteralPath $k8sR -PathType Leaf)) {
        $k8sTextA = Join-Path $samplesRoot '02_text\k8s_swagger_v1.31.json'
        $k8sTextB = Join-Path $samplesRoot '02_text\k8s_swagger_v1.32.json'
        if ($Force -or -not (Test-Path -LiteralPath $k8sTextA)) { Copy-Item -LiteralPath $k8sL -Destination $k8sTextA -Force }
        if ($Force -or -not (Test-Path -LiteralPath $k8sR)) { Copy-Item -LiteralPath $k8sR -Destination $k8sTextB -Force }
    }
    $sqliteMergeMap = @(
        @{ zip = (Join-Path $samplesRoot '03_text_merge\_downloads\sqlite-amalgamation-3470200.zip'); out = (Join-Path $samplesRoot '03_text_merge\sqlite3_amalgamation_base.c') },
        @{ zip = (Join-Path $samplesRoot '03_text_merge\_downloads\sqlite-amalgamation-3480000.zip'); out = (Join-Path $samplesRoot '03_text_merge\sqlite3_amalgamation_left.c') },
        @{ zip = (Join-Path $largeDir 'sqlite-amalgamation-3490100.zip'); out = (Join-Path $samplesRoot '03_text_merge\sqlite3_amalgamation_right.c') }
    )
    foreach ($sm in $sqliteMergeMap) {
        if (Test-Path -LiteralPath $sm.zip -PathType Leaf) {
            & $pythonExe $helperPy decompress --src $sm.zip --dest $sm.out --kind zip-member --member 'sqlite3.c'
        }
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

    # Build genuine .tar.zst, .tar.lz4, >65535-entry ZIP64 and >4.5 GiB ZIP64 real archive pairs
    $tarExe = (Get-Command 'tar.exe' -ErrorAction SilentlyContinue)?.Source
    $archiveDir = Join-Path $samplesRoot '08_archive'
    $lz4Zip = Join-Path $samplesRoot '08_archive\_downloads\lz4_win64_v1_10_0.zip'
    $lz4Exe = Join-Path $samplesRoot '08_archive\_downloads\lz4.exe'
    if ((Test-Path -LiteralPath $lz4Zip -PathType Leaf) -and -not (Test-Path -LiteralPath $lz4Exe -PathType Leaf)) {
        & $pythonExe $helperPy decompress --src $lz4Zip --dest $lz4Exe --kind zip-member --member 'lz4.exe'
    }
    if ($tarExe) {
        foreach ($verTag in @('v640', 'v650')) {
            $srcTgz = Join-Path $archiveDir "compare_source_${verTag}.tar.gz"
            $dstZst = Join-Path $archiveDir "compare_source_${verTag}.tar.zst"
            $dstLz4 = Join-Path $archiveDir "compare_source_${verTag}.tar.lz4"
            if (Test-Path -LiteralPath $srcTgz -PathType Leaf) {
                $needZst = $Force -or -not (Test-Path -LiteralPath $dstZst -PathType Leaf)
                $needLz4 = (Test-Path -LiteralPath $lz4Exe -PathType Leaf) -and ($Force -or -not (Test-Path -LiteralPath $dstLz4 -PathType Leaf))
                if ($needZst -or $needLz4) {
                    $tmpRepack = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_repack_${verTag}_" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
                    New-Item -ItemType Directory -Path $tmpRepack -Force | Out-Null
                    try {
                        & $tarExe -xf $srcTgz -C $tmpRepack
                        if ($needZst) {
                            & $tarExe --zstd -cf $dstZst -C $tmpRepack .
                            Write-Output "[OK] Built real ZSTD archive -> $dstZst"
                        }
                        if ($needLz4) {
                            $tmpTar = Join-Path $tmpRepack "src_${verTag}.tar"
                            & $tarExe -cf $tmpTar -C $tmpRepack .
                            & $lz4Exe -f -q $tmpTar $dstLz4
                            Write-Output "[OK] Built real LZ4 archive -> $dstLz4"
                        }
                    } finally {
                        Remove-Item -LiteralPath $tmpRepack -Recurse -Force -ErrorAction SilentlyContinue
                    }
                }
            }
        }
        $linuxL = Join-Path $linuxPairRoot 'left'
        $linuxR = Join-Path $linuxPairRoot 'right'
        $k6Zst = Join-Path $largeDir 'linux-6.12.6.tar.zst'
        $k7Zst = Join-Path $largeDir 'linux-6.12.7.tar.zst'
        if ((Test-Path -LiteralPath $linuxL -PathType Container) -and ($Force -or -not (Test-Path -LiteralPath $k6Zst))) {
            & $tarExe --zstd -cf $k6Zst -C $linuxL .
            Write-Output "[OK] Built 86k-file ZSTD archive -> $k6Zst"
        }
        if ((Test-Path -LiteralPath $linuxR -PathType Container) -and ($Force -or -not (Test-Path -LiteralPath $k7Zst))) {
            & $tarExe --zstd -cf $k7Zst -C $linuxR .
            Write-Output "[OK] Built 86k-file ZSTD archive -> $k7Zst"
        }
    }
    $linuxZip1 = Join-Path $largeDir 'linux_86k_entries_v1.zip'
    $linuxZip2 = Join-Path $largeDir 'linux_86k_entries_v2.zip'
    if (Test-Path -LiteralPath (Join-Path $linuxPairRoot 'left') -PathType Container) {
        & $pythonExe $helperPy pack-zip64 --dest $linuxZip1 --compress (Join-Path $linuxPairRoot 'left')
    }
    if (Test-Path -LiteralPath (Join-Path $linuxPairRoot 'right') -PathType Container) {
        & $pythonExe $helperPy pack-zip64 --dest $linuxZip2 --compress (Join-Path $linuxPairRoot 'right')
    }
    $deb12 = Join-Path $largeDir 'debian-12.9.0-amd64-DVD-1.iso'
    $deb13 = Join-Path $largeDir 'debian-13.8.0-amd64-DVD-1.iso'
    $tosMov = Join-Path $samplesRoot '10_media\large_media\tears_of_steel_4k.mov'
    $sinMkv = Join-Path $samplesRoot '10_media\large_media\sintel_1080p.mkv'
    if ((Test-Path -LiteralPath $deb12 -PathType Leaf) -and (Test-Path -LiteralPath $tosMov -PathType Leaf)) {
        & $pythonExe $helperPy pack-zip64 --dest (Join-Path $largeDir 'real_zip64_4.5gb_v1.zip') $deb12 $tosMov
    }
    if ((Test-Path -LiteralPath $deb13 -PathType Leaf) -and (Test-Path -LiteralPath $sinMkv -PathType Leaf)) {
        & $pythonExe $helperPy pack-zip64 --dest (Join-Path $largeDir 'real_zip64_4.5gb_v2.zip') $deb13 $sinMkv
    }

    # Copy official 16-bit/ch PNG pair from PngSuite & build lossless real-photo BMP pair into 07_image/
    $imgDir = Join-Path $samplesRoot '07_image'
    $png16A = Join-Path $officialDir 'pngsuite\basi6a16.png'
    $png16B = Join-Path $officialDir 'pngsuite\basn6a16.png'
    if ((Test-Path -LiteralPath $png16A -PathType Leaf) -and ($Force -or -not (Test-Path -LiteralPath (Join-Path $imgDir 'pngsuite_16bit_rgba_v1.png')))) {
        Copy-Item -LiteralPath $png16A -Destination (Join-Path $imgDir 'pngsuite_16bit_rgba_v1.png') -Force
    }
    if ((Test-Path -LiteralPath $png16B -PathType Leaf) -and ($Force -or -not (Test-Path -LiteralPath (Join-Path $imgDir 'pngsuite_16bit_rgba_v2.png')))) {
        Copy-Item -LiteralPath $png16B -Destination (Join-Path $imgDir 'pngsuite_16bit_rgba_v2.png') -Force
    }
    $ffmpegExe = (Get-Command 'ffmpeg' -ErrorAction SilentlyContinue)?.Source
    if ($ffmpegExe) {
        foreach ($bp in @(
            @{ src = (Join-Path $imgDir 'win11_wallpaper_4k_v1.jpg'); dst = (Join-Path $imgDir 'real_photo_v1.bmp') },
            @{ src = (Join-Path $imgDir 'win11_wallpaper_4k_v2.jpg'); dst = (Join-Path $imgDir 'real_photo_v2.bmp') }
        )) {
            if ((Test-Path -LiteralPath $bp.src -PathType Leaf) -and ($Force -or -not (Test-Path -LiteralPath $bp.dst))) {
                & $ffmpegExe -y -loglevel error -i $bp.src -vf 'scale=1920:-1' $bp.dst
                Write-Output "[OK] Converted real photo BMP -> $($bp.dst)"
            }
        }
    }

    # Extract adjacent 160+ MB Electron x64 & ARM64 PE binaries into 09_pe_executable/large_pe/
    $largePeDir = Join-Path $samplesRoot '09_pe_executable\large_pe'
    foreach ($ver in @('v33.2.0', 'v33.2.1')) {
        $ezip = Join-Path $samplesRoot "09_pe_executable\_downloads\electron-$ver-win32-x64.zip"
        if (Test-Path -LiteralPath $ezip -PathType Leaf) {
            & $pythonExe $helperPy decompress --src $ezip --dest (Join-Path $largePeDir "electron_${ver}.exe") --kind zip-member --member 'electron.exe'
            & $pythonExe $helperPy decompress --src $ezip --dest (Join-Path $largePeDir "ffmpeg_${ver}.dll") --kind zip-member --member 'ffmpeg.dll'
        }
        $armZip = Join-Path $samplesRoot "09_pe_executable\_downloads\electron-$ver-win32-arm64.zip"
        if (Test-Path -LiteralPath $armZip -PathType Leaf) {
            & $pythonExe $helperPy decompress --src $armZip --dest (Join-Path $largePeDir "electron_arm64_${ver}.exe") --kind zip-member --member 'electron.exe'
            & $pythonExe $helperPy decompress --src $armZip --dest (Join-Path $largePeDir "ffmpeg_arm64_${ver}.dll") --kind zip-member --member 'ffmpeg.dll'
        }
    }

    # Extract Blender 4K/1080p media into 10_media/large_media/ + real Opus/AIFF pairs & >4 GiB RF64 WAV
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
    if ($ffmpegExe) {
        $mediaDir = Join-Path $samplesRoot '10_media'
        $sintel1080 = Join-Path $largeMediaDir 'sintel_1080p.mkv'
        $tos4k = Join-Path $largeMediaDir 'tears_of_steel_4k.mov'
        $sintel4k = Join-Path $largeMediaDir 'sintel_4k.mkv'
        if (Test-Path -LiteralPath $sintel1080 -PathType Leaf) {
            $opus1 = Join-Path $mediaDir 'real_movie_audio_v1.opus'
            $aiff1 = Join-Path $mediaDir 'real_movie_audio_v1.aiff'
            if ($Force -or -not (Test-Path -LiteralPath $opus1)) {
                & $ffmpegExe -y -loglevel error -i $sintel1080 -t 45 -vn -c:a libopus -b:a 128k -metadata title='Sintel Real Audio V1' -metadata artist='Blender Foundation' $opus1
                Write-Output "[OK] Encoded real Opus -> $opus1"
            }
            if ($Force -or -not (Test-Path -LiteralPath $aiff1)) {
                & $ffmpegExe -y -loglevel error -i $sintel1080 -t 15 -vn -ac 2 -c:a pcm_s16be -metadata title='Sintel Real Audio V1' -metadata artist='Blender Foundation' $aiff1
                Write-Output "[OK] Encoded real AIFF -> $aiff1"
            }
        }
        if (Test-Path -LiteralPath $tos4k -PathType Leaf) {
            $opus2 = Join-Path $mediaDir 'real_movie_audio_v2.opus'
            $aiff2 = Join-Path $mediaDir 'real_movie_audio_v2.aiff'
            if ($Force -or -not (Test-Path -LiteralPath $opus2)) {
                & $ffmpegExe -y -loglevel error -i $tos4k -t 45 -vn -c:a libopus -b:a 128k -metadata title='Tears of Steel Real Audio V2' -metadata artist='Blender Foundation' $opus2
                Write-Output "[OK] Encoded real Opus -> $opus2"
            }
            if ($Force -or -not (Test-Path -LiteralPath $aiff2)) {
                & $ffmpegExe -y -loglevel error -i $tos4k -t 15 -vn -ac 2 -c:a pcm_s16be -metadata title='Tears of Steel Real Audio V2' -metadata artist='Blender Foundation' $aiff2
                Write-Output "[OK] Encoded real AIFF -> $aiff2"
            }
        }
        $rf64Wav = Join-Path $largeDir 'sintel_4k_rf64_real.wav'
        if ((Test-Path -LiteralPath $sintel4k -PathType Leaf) -and (Test-Path -LiteralPath $tos4k -PathType Leaf) -and ($Force -or -not (Test-Path -LiteralPath $rf64Wav))) {
            # Export >4.5 GiB genuine RF64 6ch 192kHz 24-bit PCM soundtrack from real Blender open movies
            & $ffmpegExe -y -loglevel error -i $sintel4k -i $tos4k -filter_complex '[0:a]aresample=192000,aformat=channel_layouts=5.1[a0];[1:a]aresample=192000,aformat=channel_layouts=5.1[a1];[a0][a1]concat=n=2:v=0:a=1[aout]' -map '[aout]' -c:a pcm_s24le -rf64 always $rf64Wav
            Write-Output "[OK] Exported >4 GiB real RF64 WAV -> $rf64Wav ($([Math]::Round((Get-Item $rf64Wav).Length / 1GB, 2)) GiB)"
        }
    }

    # Export real 50-150 MB Windows UTF-16LE registry hives + multi-line REG_BINARY/REG_MULTI_SZ pair into 11_registry/
    $regRootDir = Join-Path $samplesRoot '11_registry'
    $regDir = Join-Path $regRootDir 'large_registry'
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
        $regSm = Join-Path $regRootDir 'win_session_mgr_multiline_v1.reg'
        $regPn = Join-Path $regRootDir 'win_session_mgr_multiline_v2.reg'
        if ($Force -or -not (Test-Path -LiteralPath $regSm)) {
            & $regExe export 'HKLM\SYSTEM\CurrentControlSet\Control\Session Manager' $regSm /y | Out-Null
            Write-Output "[OK] Exported real multi-line REG_MULTI_SZ/BINARY registry: $regSm"
        }
        if ($Force -or -not (Test-Path -LiteralPath $regPn)) {
            & $regExe export 'HKLM\SYSTEM\CurrentControlSet\Control\Print' $regPn /y | Out-Null
            Write-Output "[OK] Exported real multi-line REG_MULTI_SZ/BINARY registry: $regPn"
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

# 4. Extreme100GB: 44-90+ GiB real non-sparse single-file stress pool (dual-drive capable + free-space guard)
if ($Profile -eq 'Extreme100GB' -or ($Profile -eq 'All' -and $IncludeExtreme)) {
    New-Item -ItemType Directory -Path $ExtremeDir -Force | Out-Null
    New-Item -ItemType Directory -Path $largeDir -Force | Out-Null
    $extList = [System.Collections.Generic.List[object]]::new()
    foreach ($art in $extremeArtifacts) {
        $poolDir = if ($art.targetPool -eq 'large') { $largeDir } else { $ExtremeDir }
        $destFile = Join-Path $poolDir $art.name
        if (-not $Force -and (Test-Path -LiteralPath $destFile -PathType Leaf) -and (Get-Item -LiteralPath $destFile).Length -gt 0) {
            $sz = (Get-Item -LiteralPath $destFile).Length
            Write-Output "[SKIP] $($art.name): already present ($([Math]::Round($sz / 1GB, 2)) GiB)"
            $extList.Add([ordered]@{ name = $art.name; url = $art.url; destDir = $poolDir; bytes = $sz; category = $art.category })
            continue
        }
        $driveRoot = [System.IO.Path]::GetPathRoot((Resolve-Path -LiteralPath $poolDir).Path)
        $driveInfo = [System.IO.DriveInfo]::new($driveRoot)
        $needBytes = [int64]($art.approxMB * 1MB) + [int64](35GB)
        if ($driveInfo.AvailableFreeSpace -lt $needBytes) {
            Write-Output "[SPACE_SKIP] $($art.name): free=$([Math]::Round($driveInfo.AvailableFreeSpace / 1GB, 1)) GiB on $driveRoot, need ~$([Math]::Round($needBytes / 1GB, 1)) GiB (incl. 35 GiB safety headroom)"
            continue
        }
        Invoke-DownloadFile -Url $art.url -Destination $destFile -Connections $art.connections
        $sz = (Get-Item -LiteralPath $destFile).Length
        $extList.Add([ordered]@{ name = $art.name; url = $art.url; destDir = $poolDir; bytes = $sz; category = $art.category })
    }
    # Assemble a genuine >100 GiB non-sparse real single-file archive/binary from downloaded 44+46 GiB GGUFs + 12 GiB Ubuntu ISOs (NVMe local ~60s)
    $ggufA = Join-Path $ExtremeDir 'Qwen2.5-72B-Instruct-Q4_K_M.gguf'
    $ggufB = Join-Path $ExtremeDir 'DeepSeek-R1-Distill-Llama-70B-Q5_K_M.gguf'
    $isoU1 = Join-Path $largeDir 'ubuntu-24.04.2-desktop-amd64.iso'
    $isoU2 = Join-Path $largeDir 'ubuntu-24.04.4-desktop-amd64.iso'
    $bundle100g = Join-Path $ExtremeDir 'real_102gib_models_isos_bundle.zip'
    if ((Test-Path -LiteralPath $ggufA -PathType Leaf) -and (Test-Path -LiteralPath $ggufB -PathType Leaf) -and (Test-Path -LiteralPath $isoU1 -PathType Leaf) -and (Test-Path -LiteralPath $isoU2 -PathType Leaf)) {
        $driveRoot = [System.IO.Path]::GetPathRoot((Resolve-Path -LiteralPath $ExtremeDir).Path)
        $driveInfo = [System.IO.DriveInfo]::new($driveRoot)
        if ($Force -or -not (Test-Path -LiteralPath $bundle100g -PathType Leaf)) {
            if ($driveInfo.AvailableFreeSpace -ge 135GB) {
                & $pythonExe $helperPy pack-zip64 --dest $bundle100g $ggufA $ggufB $isoU1 $isoU2
                $sz100 = (Get-Item -LiteralPath $bundle100g).Length
                $extList.Add([ordered]@{ name = 'real_102gib_models_isos_bundle.zip'; url = 'local-zip64-from-real-datasets'; destDir = $ExtremeDir; bytes = $sz100; category = 'extreme_102gib_zip64_binary' })
            } else {
                Write-Output "[SPACE_SKIP] real_102gib_models_isos_bundle.zip: free=$([Math]::Round($driveInfo.AvailableFreeSpace / 1GB, 1)) GiB (need >= 135 GiB)"
            }
        }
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
