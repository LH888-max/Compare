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
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $repoRoot '_build\gate-check'
}

Set-Location -LiteralPath $repoRoot

# 1. Version single-source & .iss/.isl UTF-8 BOM
& pwsh -NoProfile -File (Join-Path $PSScriptRoot 'bump_version.ps1') -CheckOnly
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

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
    $qmllint = Get-Command qmllint -ErrorAction SilentlyContinue
    $qmllintPath = if ($qmllint) { $qmllint.Source } else {
        @('C:\Qt\6.8.3\msvc2022_64\bin\qmllint.exe', 'D:\Qt\6.8.3\msvc2022_64\bin\qmllint.exe') |
            Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    }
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

$vsLlvmBin = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin'
if ($FormatCheck -and $cppFiles.Count -gt 0) {
    $cfCmd = Get-Command clang-format -ErrorAction SilentlyContinue
    $cfPath = if ($cfCmd) { $cfCmd.Source } elseif (Test-Path -LiteralPath (Join-Path $vsLlvmBin 'clang-format.exe')) { Join-Path $vsLlvmBin 'clang-format.exe' } else { $null }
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
    $ctCmd = Get-Command clang-tidy -ErrorAction SilentlyContinue
    $ctPath = if ($ctCmd) { $ctCmd.Source } elseif (Test-Path -LiteralPath (Join-Path $vsLlvmBin 'clang-tidy.exe')) { Join-Path $vsLlvmBin 'clang-tidy.exe' } else { $null }
    if (-not $ctPath) { throw '未找到 clang-tidy.exe' }
    foreach ($tf in $tuFiles) {
        Write-Output "CLANG_TIDY: $tf"
        & $ctPath -p $BuildDir --quiet (Join-Path $repoRoot $tf)
        if ($LASTEXITCODE -ne 0) { throw "clang-tidy 检查未通过：$tf" }
    }
    Write-Output "CLANG_TIDY_DIFF_OK: $($tuFiles.Count) file(s)"
}

Write-Output "RESULT=LINT_DIFF_OK; changedFiles=$($Files.Count); cppFiles=$($cppFiles.Count); qmlFiles=$($qmlFiles.Count)"
