#Requires -Version 7.0
<#
.SYNOPSIS
    Machine-verifiable refactor ledger scanner for Compare v7.7.1 (21 items across P1-P4).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -Mode Baseline
    pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -UpdateBaseline
    pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -Mode Phase -Phase P2
    pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -Mode All
#>
[CmdletBinding()]
param(
    [ValidateSet('Baseline', 'Phase', 'All')]
    [string]$Mode = 'Baseline',
    [ValidateSet('P1', 'P2', 'P3', 'P4')]
    [string]$Phase = 'P1',
    [switch]$UpdateBaseline,
    [string]$LedgerPath = '',
    [string]$ReportJson = ''
)

$ErrorActionPreference = 'Stop'
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
if ([string]::IsNullOrWhiteSpace($LedgerPath)) {
    $LedgerPath = Join-Path $sourceDir 'cmake\inventory\REFACTOR_LEDGER.json'
}
if (-not (Test-Path -LiteralPath $LedgerPath -PathType Leaf)) {
    throw "未找到总账单文件：$LedgerPath"
}

$ledger = Get-Content -LiteralPath $LedgerPath -Raw -Encoding utf8 | ConvertFrom-Json

function Get-RepoFiles {
    param(
        [string[]]$Roots,
        [string[]]$Extensions,
        [switch]$ExcludeThirdParty
    )
    $result = [System.Collections.Generic.List[System.IO.FileInfo]]::new()
    foreach ($rel in $Roots) {
        $dir = Join-Path $repoRoot $rel
        if (-not (Test-Path -LiteralPath $dir -PathType Container)) { continue }
        foreach ($f in (Get-ChildItem -LiteralPath $dir -Recurse -File -ErrorAction SilentlyContinue)) {
            if ($Extensions -and ($f.Extension.ToLowerInvariant() -notin $Extensions)) { continue }
            if ($ExcludeThirdParty -and ($f.FullName -match '[\\/]third_party[\\/]')) { continue }
            $result.Add($f)
        }
    }
    return @($result)
}

function Count-RegexMatchesInFiles {
    param(
        [System.IO.FileInfo[]]$Files,
        [string]$Pattern,
        [switch]$CountFilesOnly,
        [switch]$IgnoreCommentLines
    )
    $count = 0
    $samples = [System.Collections.Generic.List[string]]::new()
    foreach ($f in $Files) {
        $lines = @(Get-Content -LiteralPath $f.FullName -Encoding utf8 -ErrorAction SilentlyContinue)
        $fileMatched = $false
        for ($i = 0; $i -lt $lines.Count; $i++) {
            $line = $lines[$i]
            if ($IgnoreCommentLines -and ($line -match '^\s*(//|/\*|\*)')) { continue }
            if ($line -match $Pattern) {
                $fileMatched = $true
                if (-not $CountFilesOnly) {
                    $count++
                    if ($samples.Count -lt 8) {
                        $rel = [System.IO.Path]::GetRelativePath($repoRoot, $f.FullName).Replace('\', '/')
                        $samples.Add("${rel}:$($i + 1)")
                    }
                }
            }
        }
        if ($CountFilesOnly -and $fileMatched) {
            $count++
            if ($samples.Count -lt 8) {
                $samples.Add([System.IO.Path]::GetRelativePath($repoRoot, $f.FullName).Replace('\', '/'))
            }
        }
    }
    return [pscustomobject]@{ Count = $count; Samples = @($samples) }
}

$srcFiles = Get-RepoFiles -Roots @('Source/src') -Extensions @('.h', '.hpp', '.c', '.cpp') -ExcludeThirdParty
$srcUiFiles = Get-RepoFiles -Roots @('Source/src', 'Source/ui') -Extensions @('.h', '.hpp', '.c', '.cpp') -ExcludeThirdParty
$srcUiShellFiles = Get-RepoFiles -Roots @('Source/src', 'Source/ui', 'Source/shell_ext') -Extensions @('.h', '.hpp', '.c', '.cpp') -ExcludeThirdParty
$implFiles = Get-RepoFiles -Roots @('Source/src', 'Source/ui', 'Source/compare_app', 'Source/shell_ext') -Extensions @('.c', '.cpp', '.qml') -ExcludeThirdParty
$qmlFiles = Get-RepoFiles -Roots @('Source/ui', 'Source/compare_app') -Extensions @('.qml') -ExcludeThirdParty
$testFiles = Get-RepoFiles -Roots @('Source/tests') -Extensions @('.h', '.cpp') -ExcludeThirdParty

function Measure-LedgerItem([string]$ItemId) {
    switch ($ItemId) {
        'p1_external_tar_exe' {
            return Count-RegexMatchesInFiles -Files @($srcFiles + $testFiles) -Pattern 'tar\.exe' -IgnoreCommentLines
        }
        'p1_external_winsqlite3' {
            return Count-RegexMatchesInFiles -Files @($srcFiles + $testFiles) -Pattern 'winsqlite3' -IgnoreCommentLines
        }
        'p1_third_party_oss_adoption' {
            $libs = @('xxhash', 'xdiff', 'sqlite', 'tomlplusplus', 'ryml', 'yyjson', 'lexbor', 'taglib', 'libarchive')
            $missing = [System.Collections.Generic.List[string]]::new()
            foreach ($lib in $libs) {
                $dir = Join-Path $sourceDir "src\third_party\$lib"
                if (-not (Test-Path -LiteralPath $dir -PathType Container)) {
                    $missing.Add($lib)
                }
            }
            return [pscustomobject]@{ Count = $missing.Count; Samples = @($missing) }
        }
        'p2_header_only_split' {
            $headers = Get-RepoFiles -Roots @('Source/src', 'Source/ui') -Extensions @('.h') -ExcludeThirdParty
            $hits = [System.Collections.Generic.List[string]]::new()
            foreach ($h in $headers) {
                if ($h.Name -like '*_internal.h' -or $h.Name -eq 'winhandle.h') { continue }
                $cpp = [System.IO.Path]::ChangeExtension($h.FullName, '.cpp')
                if (Test-Path -LiteralPath $cpp -PathType Leaf) { continue }
                $lines = @(Get-Content -LiteralPath $h.FullName -Encoding utf8 -ErrorAction SilentlyContinue)
                if ($lines.Count -gt 80) {
                    $hasFuncBody = $false
                    foreach ($ln in $lines) {
                        if ($ln -match '^\s*(inline\s+)?(?!namespace|class|struct|enum)[A-Za-z0-9_:<>*&,\s]+\s+[A-Za-z_][A-Za-z0-9_]*\s*\([^;]*\)\s*$' -or $ln -match '^\s*inline\s+[A-Za-z0-9_:<>*&]+\s+[A-Za-z_][A-Za-z0-9_]*\s*\(') {
                            $hasFuncBody = $true
                            break
                        }
                    }
                    if ($hasFuncBody) {
                        $hits.Add(("$([System.IO.Path]::GetRelativePath($repoRoot, $h.FullName).Replace('\', '/')) ($($lines.Count)L)"))
                    }
                }
            }
            return [pscustomobject]@{ Count = $hits.Count; Samples = @($hits | Select-Object -First 8) }
        }
        'p2_src_qsettings' {
            $filtered = @($srcFiles | Where-Object { $_.Name -notlike 'settingsstore.*' })
            $r1 = Count-RegexMatchesInFiles -Files $filtered -Pattern '\bQSettings\b' -CountFilesOnly -IgnoreCommentLines
            $srcCmakeFiles = @(
                (Join-Path $sourceDir 'CMakeLists.txt'),
                (Join-Path $sourceDir 'src\CMakeLists.txt')
            ) | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }
            $cmakeText = ($srcCmakeFiles | ForEach-Object { Get-Content -LiteralPath $_ -Raw -Encoding utf8 }) -join "`n"
            $domainHit = @()
            if ($cmakeText -match '(?s)add_library\s*\(\s*bfc_domain\b[^\)]*settingsstore') {
                $domainHit = @('Source/src/CMakeLists.txt (bfc_domain contains settingsstore)')
            }
            return [pscustomobject]@{ Count = $r1.Count + $domainHit.Count; Samples = @($r1.Samples + $domainHit | Select-Object -First 8) }
        }
        'p2_dead_compat_controls' {
            return Count-RegexMatchesInFiles -Files $srcUiFiles -Pattern 'legacySessionFolderKey|legacySessionPinnedKey|\blegacyKey\b|lookaheadSpin_|mergeLookahead|Myers O\(ND\)|Patience Diff|QLatin1String\("(smart|quick)"\)' -IgnoreCommentLines
        }
        'p2_single_source_contracts' {
            $nonFmt = @($srcUiFiles | Where-Object { $_.Name -notlike 'formatutils.*' })
            $r1 = Count-RegexMatchesInFiles -Files $nonFmt -Pattern '(QString\s+formatBytes\s*\(|inline\s+QString\s+(formatSize|formatTime)\s*\()' -IgnoreCommentLines
            $nonTheme = @($srcUiFiles | Where-Object { $_.Name -notlike 'apptheme.*' -and $_.Name -notlike 'apptheme_*' })
            $r2 = Count-RegexMatchesInFiles -Files $nonTheme -Pattern '\bbool\s+isDarkPalette\s*\(' -IgnoreCommentLines
            $uiNonTheme = @(Get-RepoFiles -Roots @('Source/ui') -Extensions @('.h', '.cpp') -ExcludeThirdParty | Where-Object { $_.Name -ne 'apptheme.cpp' })
            $r3 = Count-RegexMatchesInFiles -Files $uiNonTheme -Pattern '\.lightnessF\s*\(\s*\)' -IgnoreCommentLines
            $r4 = Count-RegexMatchesInFiles -Files $uiNonTheme -Pattern '#232326|#F3F3F6' -IgnoreCommentLines
            return [pscustomobject]@{
                Count   = $r1.Count + $r2.Count + $r3.Count + $r4.Count
                Samples = @($r1.Samples + $r2.Samples + $r3.Samples + $r4.Samples | Select-Object -First 8)
            }
        }
        'p2_unbounded_readall' {
            return Count-RegexMatchesInFiles -Files $srcUiFiles -Pattern '\.readAll\s*\(\s*\)' -IgnoreCommentLines
        }
        'p2_raw_delete' {
            return Count-RegexMatchesInFiles -Files $srcUiFiles -Pattern '\bdelete(\[\])?\s+[A-Za-z_]' -IgnoreCommentLines
        }
        'p2_raw_win32_handles' {
            $nonRaii = @($srcUiShellFiles | Where-Object { $_.Name -ne 'winhandle.h' })
            return Count-RegexMatchesInFiles -Files $nonRaii -Pattern '\b(RegOpenKeyExW|LoadLibraryExW|CertCloseStore|CryptMsgClose|CertFreeCertificateContext)\s*\(' -CountFilesOnly -IgnoreCommentLines
        }
        'p2_qt_container_detach' {
            return Count-RegexMatchesInFiles -Files $srcUiFiles -Pattern 'for\s*\([^:]+:\s*[A-Za-z0-9_>.-]+\.(keys|values|split|entryList|entryInfoList)\s*\(' -IgnoreCommentLines
        }
        'p2_cli_org_name_bug' {
            $mainCpp = Join-Path $sourceDir 'compare_app\main.cpp'
            $raw = Get-Content -LiteralPath $mainCpp -Raw -Encoding utf8
            if ($raw -match '(?s)isCliRequest\(argc,\s*argv\)\)\s*\{(?<body>.*?)\n    \}') {
                $body = $Matches['body']
                if ($body -notmatch 'setOrganizationName') {
                    return [pscustomobject]@{ Count = 1; Samples = @('Source/compare_app/main.cpp (CLI branch missing setOrganizationName)') }
                }
            }
            return [pscustomobject]@{ Count = 0; Samples = @() }
        }
        'p2_hotspot_over_1050' {
            $hits = [System.Collections.Generic.List[string]]::new()
            foreach ($f in $implFiles) {
                $cnt = (Get-Content -LiteralPath $f.FullName -Encoding utf8 -ErrorAction SilentlyContinue).Count
                if ($cnt -gt 1050) {
                    $rel = [System.IO.Path]::GetRelativePath($repoRoot, $f.FullName).Replace('\', '/')
                    $hits.Add("${rel} (${cnt}L)")
                }
            }
            return [pscustomobject]@{ Count = $hits.Count; Samples = @($hits | Select-Object -First 8) }
        }
        'p2_ops_fake_split' {
            $ops = @(Get-ChildItem -LiteralPath $sourceDir -Recurse -Filter '*_ops.cpp' -File -ErrorAction SilentlyContinue)
            return [pscustomobject]@{
                Count   = $ops.Count
                Samples = @($ops | ForEach-Object { [System.IO.Path]::GetRelativePath($repoRoot, $_.FullName).Replace('\', '/') })
            }
        }
        'p2_hexview_class_size' {
            $hexFiles = @(Get-ChildItem -LiteralPath (Join-Path $sourceDir 'ui\binary') -Filter 'hexviewwidget*.cpp' -File -ErrorAction SilentlyContinue)
            $totalLines = 0
            foreach ($hf in $hexFiles) {
                $totalLines += (Get-Content -LiteralPath $hf.FullName -Encoding utf8).Count
            }
            $excess = [Math]::Max(0, $totalLines - 1800)
            return [pscustomobject]@{ Count = $excess; Samples = @("hexviewwidget*.cpp total=${totalLines}L (limit=1800L)") }
        }
        'p2_core_deprecated_macro' {
            $srcCmakeFiles = @(
                (Join-Path $sourceDir 'CMakeLists.txt'),
                (Join-Path $sourceDir 'src\CMakeLists.txt')
            ) | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }
            $cmake = ($srcCmakeFiles | ForEach-Object { Get-Content -LiteralPath $_ -Raw -Encoding utf8 }) -join "`n"
            $targets = @('bfc_domain', 'bfc_io', 'bfc_algo_archive', 'bfc_algo_table', 'bfc_table_adapters', 'bfc_algo_core', 'bfc_algo_media', 'bfc_algo_platform', 'bfc_algorithms', 'bfc_execution', 'bfc_infrastructure', 'bfc_application')
            $missing = [System.Collections.Generic.List[string]]::new()
            foreach ($t in $targets) {
                if ($cmake -notmatch "(?s)target_compile_definitions\s*\(\s*$t\b[^\)]*QT_DISABLE_DEPRECATED_BEFORE") {
                    $missing.Add($t)
                }
            }
            return [pscustomobject]@{ Count = $missing.Count; Samples = @($missing) }
        }
        'p2_qml_font_and_syntax_theme' {
            return Count-RegexMatchesInFiles -Files $qmlFiles -Pattern 'pixelSize\s*:\s*10\b' -IgnoreCommentLines
        }
        'p3_workflow_page_rename' {
            $workflowDialogs = @(
                'ui/folder/foldercomparedialog.h',
                'ui/folder/foldermergedialog.h',
                'ui/image/imagecomparedialog.h',
                'ui/table/tablecomparedialog.h',
                'ui/text/textcomparedialog.h',
                'ui/text/textmergedialog.h',
                'ui/viewers/archivecomparedialog.h',
                'ui/viewers/executablecomparedialog.h',
                'ui/viewers/mediacomparedialog.h',
                'ui/viewers/registrycomparedialog.h'
            )
            $remaining = [System.Collections.Generic.List[string]]::new()
            foreach ($rel in $workflowDialogs) {
                if (Test-Path -LiteralPath (Join-Path $sourceDir $rel) -PathType Leaf) {
                    $remaining.Add("Source/$rel")
                }
            }
            return [pscustomobject]@{ Count = $remaining.Count; Samples = @($remaining | Select-Object -First 8) }
        }
        'p3_src_subdirs_and_algo_split' {
            $flatSrc = @(Get-ChildItem -LiteralPath (Join-Path $sourceDir 'src') -File -ErrorAction SilentlyContinue |
                Where-Object { $_.Extension -in @('.h', '.cpp') })
            return [pscustomobject]@{
                Count   = $flatSrc.Count
                Samples = @("Source/src flat files=$($flatSrc.Count)")
            }
        }
        'p3_guards_and_ci_upgrade' {
            $guardsText = Get-Content -LiteralPath (Join-Path $sourceDir 'cmake\legacy_guards.cmake') -Raw -Encoding utf8
            $ciText = Get-Content -LiteralPath (Join-Path $repoRoot '.github\workflows\ci.yml') -Raw -Encoding utf8
            $pending = [System.Collections.Generic.List[string]]::new()
            if ($guardsText -notmatch 'V771_NO_EXTERNAL_TAR_OR_WINSQLITE') { $pending.Add('guard:no_external_tar_or_winsqlite') }
            if ($guardsText -notmatch 'V771_NO_OPS_FAKE_SPLIT') { $pending.Add('guard:no_ops_fake_split') }
            if ($guardsText -notmatch 'V771_NO_RAW_WIN32_HANDLE') { $pending.Add('guard:no_raw_win32_handle') }
            if ($guardsText -notmatch 'HexViewWidget\|ui/binary/hexviewwidget\*') { $pending.Add('guard:hexviewwidget_hard_lock') }
            if (-not (Test-Path -LiteralPath (Join-Path $repoRoot '.clang-tidy') -PathType Leaf)) { $pending.Add('repo:clang_tidy_config') }
            if ($ciText -notmatch 'check_refactor_ledger\.ps1') { $pending.Add('ci:refactor_ledger_gate') }
            return [pscustomobject]@{ Count = $pending.Count; Samples = @($pending) }
        }
        'p4_test_legacy_signal_macro' {
            return Count-RegexMatchesInFiles -Files $testFiles -Pattern '\b(SIGNAL|SLOT)\s*\(' -IgnoreCommentLines
        }
        default {
            throw "未知账单检查项：$ItemId"
        }
    }
}

$results = [System.Collections.Generic.List[object]]::new()
$failures = [System.Collections.Generic.List[string]]::new()
$clearedCount = 0

foreach ($item in $ledger.items) {
    $m = Measure-LedgerItem -ItemId $item.id
    if ($UpdateBaseline) {
        $item.baseline = $m.Count
    }
    $isCleared = ($m.Count -le $item.target)
    if ($isCleared) { $clearedCount++ }

    $status = if ($isCleared) { 'CLEARED' } elseif ($m.Count -le $item.baseline) { 'TRACKED' } else { 'REGRESSED' }
    if ($Mode -eq 'Baseline' -and $m.Count -gt $item.baseline) {
        $failures.Add("$($item.id): current=$($m.Count) > baseline=$($item.baseline)")
    } elseif ($Mode -eq 'Phase' -and $item.phase -eq $Phase -and -not $isCleared) {
        $failures.Add("$($item.id) [$Phase]: current=$($m.Count) > target=$($item.target)")
    } elseif ($Mode -eq 'All' -and -not $isCleared) {
        $failures.Add("$($item.id) [$($item.phase)]: current=$($m.Count) > target=$($item.target)")
    }

    $results.Add([ordered]@{
        id       = $item.id
        phase    = $item.phase
        title    = $item.title
        baseline = $item.baseline
        current  = $m.Count
        target   = $item.target
        status   = $status
        samples  = $m.Samples
    })
}

if ($UpdateBaseline) {
    $ledger.baselineCapturedAt = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ssK')
    $ledger | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $LedgerPath -Encoding utf8
    Write-Output "BASELINE_UPDATED: $LedgerPath ($($ledger.items.Count) items)"
}

foreach ($r in $results) {
    Write-Output ("[{0,-9}] [{1}] {2,-32} baseline={3,4} current={4,4} target={5,2}" -f $r.status, $r.phase, $r.id, $r.baseline, $r.current, $r.target)
}

$summary = [ordered]@{
    version    = $ledger.version
    mode       = $Mode
    phase      = if ($Mode -eq 'Phase') { $Phase } else { 'ALL' }
    totalItems = $results.Count
    cleared    = $clearedCount
    failures   = $failures.Count
    capturedAt = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ssK')
    items      = $results
}

if (-not [string]::IsNullOrWhiteSpace($ReportJson)) {
    $dir = Split-Path $ReportJson -Parent
    if ($dir) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    $summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $ReportJson -Encoding utf8
}

Write-Output ("RESULT=REFACTOR_LEDGER_{0}; mode={1}; cleared={2}/{3}; failures={4}" -f $(if ($failures.Count -eq 0) { 'PASS' } else { 'FAIL' }), $Mode, $clearedCount, $results.Count, $failures.Count)
if ($failures.Count -gt 0) {
    foreach ($f in $failures) { Write-Error "LEDGER_FAIL: $f" }
    exit 1
}
exit 0
