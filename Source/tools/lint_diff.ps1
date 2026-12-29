#Requires -Version 7.0
<#
.SYNOPSIS
    Fast incremental quality check on git diff files: version sync, BOM, protected gates, qmllint, clang-tidy, optional clang-format.
.EXAMPLE
    pwsh -NoProfile -File Source/tools/lint_diff.ps1
    pwsh -NoProfile -File Source/tools/lint_diff.ps1 -FormatCheck -RunClangTidy
#>
[CmdletBinding()]
param(
    [string]$BuildDir = '',
    [string[]]$Files = @(),
    [switch]$RunClangTidy,
    [switch]$FormatCheck,
    [switch]$AllowProtectedEdit
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $repoRoot '_build\gate-check'
}

Set-Location -LiteralPath $repoRoot

# 1. Version single-source & .iss/.isl UTF-8 BOM
& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'bump_version.ps1') -CheckOnly
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 1b. Always-injected AGENTS.md truncation guard (<= 10 KiB hard ceiling, keeping 2 KiB safety margin under 12 KiB) & root 7-doc hygiene
$agentsPath = Join-Path $repoRoot 'AGENTS.md'
if (Test-Path -LiteralPath $agentsPath -PathType Leaf) {
    $agentsBytes = (Get-Item -LiteralPath $agentsPath).Length
    if ($agentsBytes -gt 10240) {
        throw "AGENTS.md 体积超限：$agentsBytes bytes > 10240 bytes (10 KiB)。请压缩或下沉详规至 Source/docs/，防止规则注入截断！"
    }
}
$allowedRootDocs = @('AGENTS.md', 'BUILD_FAILURE_LOG.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'ITERATION_PLAN.md', 'LICENSE', 'README.md', 'README.zh-CN.md', 'SECURITY.md')
$rootExtraDocs = @(Get-ChildItem -LiteralPath $repoRoot -File |
    Where-Object { ($_.Extension -in @('.md', '.txt')) -and ($_.Name -notin $allowedRootDocs) } |
    Select-Object -ExpandProperty Name)
if ($rootExtraDocs.Count -gt 0) {
    throw "仓库根目录仅允许 9 份核心文档，发现多余文档：$($rootExtraDocs -join ', ')"
}

# 2. Collect changed files from git if -Files not passed
if ($Files.Count -eq 0) {
    $gitStatus = @(& git status --porcelain)
    $collected = [System.Collections.Generic.List[string]]::new()
    foreach ($line in $gitStatus) {
        if ($line.Length -gt 3) {
            $entry = $line.Substring(3).Trim()
            if ($entry -match ' -> (.+)$') { $entry = $Matches[1].Trim() }
            $entry = $entry.Trim('"')
            if (Test-Path -LiteralPath (Join-Path $repoRoot $entry) -PathType Leaf) {
                $collected.Add($entry.Replace('\', '/'))
            }
        }
    }
    $Files = @($collected | Select-Object -Unique)
}

# 3. Protected gate file ownership check
if (-not $AllowProtectedEdit) {
    $protected = @(
        'Source/cmake/legacy_guards.cmake',
        'Source/tools/gate.ps1',
        '.github/workflows/ci.yml'
    )
    foreach ($f in $Files) {
        if ($f -in $protected -or $f -like 'Source/cmake/guard_selftest/*') {
            throw "受保护门禁文件未经授权禁止修改：$f（如已获明确授权请加 -AllowProtectedEdit）"
        }
    }
}

# 4. Active PowerShell 7 script check when any Source/tools/*.ps1 changed
$psFiles = @($Files | Where-Object { $_ -like 'Source/tools/*.ps1' })
if ($psFiles.Count -gt 0) {
    foreach ($pf in $psFiles) {
        $full = Join-Path $repoRoot $pf
        $raw = Get-Content -LiteralPath $full -Raw -Encoding utf8
        if ($raw -notmatch '(?im)^\s*#Requires\s+-Version\s+7(?:\.0)?\s*$') {
            throw "$pf 缺少 #Requires -Version 7.0"
        }
        if ($raw -match '(?i)\bpowershell\.exe\b|#Requires\s+-Version\s+5(?:\.1)?') {
            throw "$pf 含旧 Windows PowerShell 5.1 入口"
        }
        $null = [ScriptBlock]::Create($raw)
    }
    Write-Output "POWERSHELL7_SCRIPTS_OK: $($psFiles.Count) file(s)"
}

# 5. qmllint on changed QML files
$qmlFiles = @($Files | Where-Object { $_ -like '*.qml' })
if ($qmlFiles.Count -gt 0) {
    $qmllintPath = Resolve-BfcQtTool -ToolName 'qmllint.exe'
    if ($qmllintPath) {
        foreach ($qf in $qmlFiles) {
            & $qmllintPath (Join-Path $repoRoot $qf)
            if ($LASTEXITCODE -ne 0) { throw "qmllint 失败：$qf" }
        }
        Write-Output "QMLLINT_DIFF_OK: $($qmlFiles.Count) file(s)"
    }
}

# 6. Optional clang-format dry-run on changed C++ files (excluding third_party)
$cppFiles = @($Files | Where-Object {
    ($_ -match '^Source/(src|ui|compare_app|shell_ext|test_support|tests)/.*\.(cpp|h)$') -and
    ($_ -notmatch 'third_party/')
})

# 6b. CI-aligned incremental production file guard (<=1050 .cpp, <=300 .h, 0 raw delete — prevents local-green/CI-red drift)
$prodCppHeaders = @($Files | Where-Object {
    ($_ -match '^Source/(src|ui|compare_app|shell_ext)/.*\.(cpp|h|hpp)$') -and
    ($_ -notmatch 'third_party/')
})
if ($prodCppHeaders.Count -gt 0) {
    $ledgerViolations = [System.Collections.Generic.List[string]]::new()
    foreach ($pf in $prodCppHeaders) {
        $fullPf = Join-Path $repoRoot $pf
        $lines = [System.IO.File]::ReadAllLines($fullPf)
        if ($pf -like '*.cpp' -and $lines.Count -gt 1050) {
            $ledgerViolations.Add("$pf 行数超 CI 红线：$($lines.Count) > 1050 (p2_hotspot_over_1050)")
        } elseif (($pf -like '*.h' -or $pf -like '*.hpp') -and $lines.Count -gt 300) {
            $ledgerViolations.Add("$pf 头文件行数超红线：$($lines.Count) > 300")
        }
        $lineNo = 0
        foreach ($ln in $lines) {
            $lineNo++
            if ($ln -match '^\s*//') { continue }
            if ($ln -match '\bdelete(\[\])?\s+[A-Za-z_]' -and $ln -notmatch '=\s*delete\b') {
                $ledgerViolations.Add("${pf}:${lineNo} 存在裸 delete (p2_raw_delete)")
            }
        }
    }
    if ($ledgerViolations.Count -gt 0) {
        throw ("CI 同口径增量守卫失败：`n  - " + ($ledgerViolations -join "`n  - "))
    }
}

# 6c. Local host source-path leakage guard on changed text files (aligned with audit_install.ps1 local-source-path)
$pathLeakCandidates = @($Files | Where-Object {
    ($_ -match '\.(cpp|h|hpp|c|cmake|ps1|psm1|py|md|txt|json|yaml|yml|xml|iss|isl|html|qss|ts|in)$') -and
    ($_ -notmatch '(^|/)third_party/') -and
    ($_ -notmatch '^Final_Releases/') -and
    ($_ -notmatch '^_real_samples/')
})
if ($pathLeakCandidates.Count -gt 0) {
    $localPathRegex = [regex]'(?i)[A-Z]:[\\/]+(?:software|users|src|work|dev|repo|projects)[\\/][A-Za-z0-9_-][A-Za-z0-9_.\-\\/]{1,80}'
    $pathLeaks = [System.Collections.Generic.List[string]]::new()
    foreach ($lf in $pathLeakCandidates) {
        if ($lf -in @('Source/tools/audit_install.ps1', 'Source/tools/lint_diff.ps1')) { continue }
        $fullLf = Join-Path $repoRoot $lf
        if (-not (Test-Path -LiteralPath $fullLf -PathType Leaf)) { continue }
        $lines = [System.IO.File]::ReadAllLines($fullLf)
        $lineNo = 0
        foreach ($ln in $lines) {
            $lineNo++
            $m = $localPathRegex.Match($ln)
            if ($m.Success) {
                $pathLeaks.Add("${lf}:${lineNo} 检测到硬编码本机路径泄露 (local-source-path) -> '$($m.Value)'")
            }
        }
    }
    if ($pathLeaks.Count -gt 0) {
        throw ("本机路径泄露门禁失败：`n  - " + ($pathLeaks -join "`n  - "))
    }
}

if ($FormatCheck -and $cppFiles.Count -gt 0) {
    $cfPath = Resolve-BfcLlvmTool -ToolName 'clang-format.exe'
    if (-not $cfPath) { throw '未找到 clang-format.exe' }
    foreach ($cf in $cppFiles) {
        & $cfPath --dry-run --Werror (Join-Path $repoRoot $cf)
        if ($LASTEXITCODE -ne 0) { throw "clang-format 格式不符：$cf" }
    }
    Write-Output "CLANG_FORMAT_DIFF_OK: $($cppFiles.Count) file(s)"
}

# 7. Incremental clang-tidy on changed .cpp files (requires compile_commands.json)
$tuFiles = @($cppFiles | Where-Object { $_ -like '*.cpp' })
$compileDb = Join-Path $BuildDir 'compile_commands.json'
if ($RunClangTidy -and $tuFiles.Count -gt 0) {
    if (-not (Test-Path -LiteralPath $compileDb -PathType Leaf)) {
        throw "未找到 $compileDb；请先运行 Source/tools/dev.ps1 -Configure 生成编译数据库。"
    }
    $ctPath = Resolve-BfcLlvmTool -ToolName 'clang-tidy.exe'
    if (-not $ctPath) { throw '未找到 clang-tidy.exe' }
    # Strip MSVC binary PCH flags (/Yu, /Fp) so clang-tidy parses the /FI header directly instead of failing on MSVC .pch
    $tidyDbDir = Join-Path $BuildDir 'clang-tidy-db'
    New-Item -ItemType Directory -Path $tidyDbDir -Force | Out-Null
    $tidyDbPath = Join-Path $tidyDbDir 'compile_commands.json'
    $dbRaw = Get-Content -LiteralPath $compileDb -Raw -Encoding utf8
    $dbFiltered = [regex]::Replace($dbRaw, '\s+/Y[uc](?:\\"[^\\"]*\\"|\S+)|\s+/Fp(?:\\"[^\\"]*\\"|\S+)', '')
    Set-Content -LiteralPath $tidyDbPath -Value $dbFiltered -Encoding utf8 -NoNewline
    $jobs = [Math]::Max(2, [Math]::Min(4, [Environment]::ProcessorCount))
    $tidyErrors = $tuFiles | ForEach-Object -ThrottleLimit $jobs -Parallel {
        $tf = $_
        $out = & $using:ctPath -p $using:tidyDbDir --quiet --extra-arg=/D_CRT_USE_BUILTIN_OFFSETOF (Join-Path $using:repoRoot $tf) 2>&1
        if ($LASTEXITCODE -ne 0) {
            return "clang-tidy 检查未通过：$tf`n$($out -join "`n")"
        }
        return $null
    } | Where-Object { $_ }
    if (@($tidyErrors).Count -gt 0) {
        throw (@($tidyErrors) -join "`n---`n")
    }
    Write-Output "CLANG_TIDY_DIFF_OK: $($tuFiles.Count) file(s)"
}

# 8. Performance & UX hot-path ledger check (<0.5s) when Source/ files changed
$perfScript = Join-Path $PSScriptRoot 'audit_perf_hotpaths.py'
$perfLedger = Join-Path $sourceDir 'cmake\inventory\PERF_UX_LEDGER.json'
$shouldRunPerfAudit = ($cppFiles.Count -gt 0) `
    -or ($Files -contains 'Source/tools/audit_perf_hotpaths.py') `
    -or ($Files -contains 'Source/cmake/inventory/PERF_UX_LEDGER.json')
if ($shouldRunPerfAudit -and (Test-Path -LiteralPath $perfScript -PathType Leaf) -and (Test-Path -LiteralPath $perfLedger -PathType Leaf)) {
    $pyCmd = Get-Command python -ErrorAction SilentlyContinue
    if (-not $pyCmd) { $pyCmd = Get-Command python3 -ErrorAction SilentlyContinue }
    if ($pyCmd) {
        & $pyCmd.Source $perfScript --check-ledger $perfLedger
        if ($LASTEXITCODE -ne 0) { throw "性能与交互热路径静态门禁失败（请运行 audit_perf_hotpaths.py 查看详情）" }
    }
}

# 9. Local Markdown dead-link check on changed .md files
$mdFiles = @($Files | Where-Object { $_ -like '*.md' })
if ($mdFiles.Count -gt 0) {
    $deadLinks = [System.Collections.Generic.List[string]]::new()
    $linkRegex = [regex]'\[[^\]]*\]\(([^)]+)\)'
    foreach ($mf in $mdFiles) {
        $fullMd = Join-Path $repoRoot $mf
        if (-not (Test-Path -LiteralPath $fullMd -PathType Leaf)) { continue }
        $mdDir = Split-Path -Parent $fullMd
        $lines = [System.IO.File]::ReadAllLines($fullMd)
        $inFence = $false
        $lineNo = 0
        foreach ($rawLine in $lines) {
            $lineNo++
            if ($rawLine -match '^\s*`{3,}') {
                $inFence = -not $inFence
                continue
            }
            if ($inFence) { continue }
            $scrubbed = [regex]::Replace($rawLine, '`[^`]*`', '')
            foreach ($m in $linkRegex.Matches($scrubbed)) {
                $target = $m.Groups[1].Value.Trim()
                if ($target.StartsWith('<') -and $target.EndsWith('>') -and $target.Length -gt 2) {
                    $target = $target.Substring(1, $target.Length - 2).Trim()
                }
                if ($target -match '^(\S+)\s+["'']') {
                    $target = $Matches[1]
                }
                if ([string]::IsNullOrWhiteSpace($target)) { continue }
                if ($target.StartsWith('#')) { continue }
                if ($target -match '^(?i)(https?|mailto|file|conversation|ftp|tel):') { continue }
                if ($target -match '[<>{}\*]') { continue }
                $pathPart = ($target -split '[#?]')[0].Trim()
                if ([string]::IsNullOrWhiteSpace($pathPart)) { continue }
                try { $pathPart = [System.Uri]::UnescapeDataString($pathPart) } catch { }
                $resolved = if ($pathPart.StartsWith('/')) {
                    Join-Path $repoRoot $pathPart.TrimStart('/')
                } else {
                    Join-Path $mdDir $pathPart
                }
                if (-not (Test-Path -LiteralPath $resolved)) {
                    $deadLinks.Add("${mf}:${lineNo} 本地 Markdown 死链 -> $target")
                }
            }
        }
    }
    if ($deadLinks.Count -gt 0) {
        throw ("本地 Markdown 死链检查失败：`n  - " + ($deadLinks -join "`n  - "))
    }
    Write-Output "MARKDOWN_LINKS_OK: $($mdFiles.Count) file(s)"
}

Write-Output "RESULT=LINT_DIFF_OK; changedFiles=$($Files.Count); cppFiles=$($cppFiles.Count); qmlFiles=$($qmlFiles.Count); mdFiles=$($mdFiles.Count)"
