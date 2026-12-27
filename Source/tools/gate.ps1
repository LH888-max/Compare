#Requires -Version 7.0

<#
.SYNOPSIS
    Compare 对比大师机械门禁执行器（AGENTS.md §5 唯一真源报告生成器）。
.DESCRIPTION
    由仓库维护者/独立审查方维护，受 CI SHA-256 完整性校验保护。
    支持：
    - Quick       : 配置期全部架构/自检/棘轮/行数/断言守卫 + Inventory 清单校验 + 诚实性检查 + 生成 gate_report.json
    - Full        : 在 Quick 基础上执行 Release Build + 全量 CTest + QmlLint
    - RevertCheck : 回滚必须变红验证（暂存目标改动 -> 回退至基准提交 -> 断言门禁必红 -> 自动恢复现场 -> 断言门禁必绿）
#>
[CmdletBinding()]
param(
    [ValidateSet('Quick', 'Full', 'RevertCheck')]
    [string]$Mode = 'Quick',

    [string]$BuildDir = '',
    [string]$ReportPath = '',
    [string]$QtPrefix = '',
    [switch]$OffscreenTests,

    # Optional integrity verification (used by CI and local audits)
    [string]$ExpectedGuardsSha256 = '',
    [string]$ExpectedGateSha256 = '',

    # Honesty check inputs
    [string]$CommitMessage = '',

    # RevertCheck inputs
    [string]$RevertRef = 'HEAD',
    [string[]]$RevertFiles = @(),
    [ValidateSet('Configure', 'CTest')]
    [string]$RevertCheckPhase = 'Configure',
    [string]$RevertTestRegex = ''
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$guardsFile = Join-Path $sourceDir 'cmake\legacy_guards.cmake'
$gateSelfFile = $PSCommandPath
$inventoryDir = Join-Path $sourceDir 'cmake\inventory'

if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $repoRoot '_build\gate-check'
}
if ([string]::IsNullOrWhiteSpace($ReportPath)) {
    $ReportPath = Join-Path $BuildDir 'gate_report.json'
}

function Get-FileSha256Upper([string]$Path) {
    $normalized = (Get-Content -LiteralPath $Path -Raw -Encoding utf8).Replace("`r`n", "`n")
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($normalized)
    $hashBytes = [System.Security.Cryptography.SHA256]::HashData($bytes)
    return ([System.BitConverter]::ToString($hashBytes)).Replace('-', '').ToUpperInvariant()
}

function Resolve-QtPrefix([string]$Requested) {
    $resolved = Resolve-BfcQtPrefix -Requested $Requested -RequireCmakeConfig
    if (-not [string]::IsNullOrWhiteSpace($resolved)) {
        return $resolved
    }
    throw '未找到 Qt 6.8+ (<7.0) MSVC2022 x64 路径，请通过 -QtPrefix、$env:Qt6_DIR、$env:CMAKE_PREFIX_PATH 或 Source/tools/.toolchain.local.json 指定。'
}

$script:GateToolchain = $null
function Invoke-VsDevCommand([string]$CmdLine) {
    if ($null -eq $script:GateToolchain) {
        $script:GateToolchain = Get-BfcToolchainEnv
        if ($script:GateToolchain.VsPath) {
            [void](Import-BfcMsvcEnv -VsPath $script:GateToolchain.VsPath)
        }
    }
    $tc = $script:GateToolchain
    $prevVslang = $env:VSLANG
    $prevPath = $env:PATH
    $env:VSLANG = '1033'
    $extraPath = [System.Collections.Generic.List[string]]::new()
    if ($tc.Sccache) { $extraPath.Add((Split-Path $tc.Sccache -Parent)) }
    if ($tc.NinjaBinDir) { $extraPath.Add($tc.NinjaBinDir) }
    if ($tc.CmakeBinDir) { $extraPath.Add($tc.CmakeBinDir) }
    if ($extraPath.Count -gt 0) {
        $env:PATH = (($extraPath | Select-Object -Unique) -join ';') + ';' + $env:PATH
    }
    try {
        if ($tc.Vcvars64 -and -not $env:VSCMD_VER) {
            $output = & cmd.exe /c "`"$($tc.Vcvars64)`" >nul && $CmdLine 2>&1"
        } else {
            $output = & cmd.exe /c "$CmdLine 2>&1"
        }
        $code = $LASTEXITCODE
    } finally {
        $env:VSLANG = $prevVslang
        $env:PATH = $prevPath
    }
    return [pscustomobject]@{
        ExitCode = $code
        Output   = @($output | ForEach-Object { $_.ToString() })
    }
}

function Resolve-RevertBuildCommand([string]$BuildPath, [string]$Regex) {
    $baseCmd = "cmake --build `"$BuildPath`""
    if ([string]::IsNullOrWhiteSpace($Regex)) { return $baseCmd }
    $listed = @(& ctest --test-dir $BuildPath -N -R $Regex 2>$null)
    if ($LASTEXITCODE -ne 0) { return $baseCmd }
    $targets = [System.Collections.Generic.List[string]]::new()
    foreach ($line in $listed) {
        if ($line -match '^\s*Test\s+#\d+:\s+(\S+)\s*$') {
            $name = $Matches[1]
            if ($name -eq 'test_large_file_validation_tool') {
                $targets.Add('performance_benchmark')
                continue
            }
            if ($name -eq 'test_explorer_integration_script') {
                $targets.Add('Compare')
                $targets.Add('CompareShellExt')
                continue
            }
            $stem = ($name -replace '_shard\d+$', '') -replace '_150$|_200$', ''
            if (-not [string]::IsNullOrWhiteSpace($stem)) {
                $targets.Add($stem)
                if ($stem -in @('test_cli_process', 'test_scriptengine', 'test_perf_budgets')) {
                    $targets.Add('Compare')
                } elseif ($stem -eq 'test_shellext') {
                    $targets.Add('CompareShellExt')
                }
            }
        }
    }
    $unique = @($targets | Select-Object -Unique)
    if ($unique.Count -eq 0) { return $baseCmd }
    return "$baseCmd --target " + ($unique -join ' ')
}

function Parse-GuardLines([string[]]$Lines) {
    $selfTests = @()
    $ratchets = @()
    $floors = @()
    $ceilings = @()
    $summary = ''
    foreach ($line in $Lines) {
        if ($line -match '^--\s+Guard self-test OK:\s+(.+)$') {
            $selfTests += $Matches[1].Trim()
        } elseif ($line -match '^--\s+Guard ratchet OK:\s+([^\s=]+)\s*=\s*(\d+)/(\d+)(?:\s*\(delete_in=([^)]+)\))?') {
            $ratchets += [ordered]@{
                name      = $Matches[1]
                actual    = [int]$Matches[2]
                quota     = [int]$Matches[3]
                delete_in = if ($Matches[4]) { $Matches[4] } else { $null }
            }
        } elseif ($line -match '^--\s+Guard floor OK:\s+([^\s=]+)\s*=\s*(\d+)\s*>=\s*(\d+)') {
            $floors += [ordered]@{
                name   = $Matches[1]
                actual = [int]$Matches[2]
                floor  = [int]$Matches[3]
            }
        } elseif ($line -match '^--\s+Guard ceiling OK:\s+(.+)$') {
            $ceilings += $Matches[1].Trim()
        } elseif ($line -match '^--\s+A5.+architecture guards verified\.$') {
            $summary = $line.Trim()
        }
    }
    return [ordered]@{
        selfTests = $selfTests
        ratchets  = $ratchets
        floors    = $floors
        ceilings  = $ceilings
        summary   = $summary
    }
}

function Test-InventoryFiles([string]$Dir, [string]$SrcRoot) {
    $errors = @()
    $summary = @()
    if (-not (Test-Path -LiteralPath $Dir)) {
        return [ordered]@{ ok = $false; files = @(); errors = @("Inventory directory missing: $Dir") }
    }
    $jsonFiles = @(Get-ChildItem -LiteralPath $Dir -Filter '*.json' -File | Where-Object { $_.Name -ne 'REFACTOR_LEDGER.json' })
    if ($jsonFiles.Count -eq 0) {
        return [ordered]@{ ok = $false; files = @(); errors = @("No inventory *.json files found in $Dir") }
    }
    foreach ($jf in $jsonFiles) {
        try {
            $doc = Get-Content -LiteralPath $jf.FullName -Raw -Encoding utf8 | ConvertFrom-Json
        } catch {
            $errors += "$($jf.Name): invalid JSON ($($_.Exception.Message))"
            continue
        }
        $seenIds = [System.Collections.Generic.HashSet[string]]::new()
        $converted = 0; $deferred = 0; $orchestration = 0
        foreach ($item in @($doc.items)) {
            if ([string]::IsNullOrWhiteSpace($item.id)) {
                $errors += "$($jf.Name): item missing id"
                continue
            }
            if (-not $seenIds.Add($item.id)) {
                $errors += "$($jf.Name): duplicate id '$($item.id)'"
            }
            if ([string]::IsNullOrWhiteSpace($item.file)) {
                $errors += "$($jf.Name)/$($item.id): missing file"
            } else {
                $full = Join-Path $SrcRoot $item.file
                if (-not (Test-Path -LiteralPath $full)) {
                    $errors += "$($jf.Name)/$($item.id): file does not exist ($($item.file))"
                }
            }
            switch ($item.status) {
                'converted' {
                    $converted++
                    if ([string]::IsNullOrWhiteSpace($item.old) -or [string]::IsNullOrWhiteSpace($item.new)) {
                        $errors += "$($jf.Name)/$($item.id): status=converted requires non-empty 'old' and 'new'"
                    }
                }
                'deferred' {
                    $deferred++
                    if ([string]::IsNullOrWhiteSpace($item.delete_in) -or $item.delete_in -notmatch '^(v\d+\.\d+\.\d+-\d+|Arch-\d+)$') {
                        $errors += "$($jf.Name)/$($item.id): status=deferred requires valid delete_in batch (got '$($item.delete_in)')"
                    }
                    if ([string]::IsNullOrWhiteSpace($item.reason)) {
                        $errors += "$($jf.Name)/$($item.id): status=deferred requires non-empty reason"
                    }
                }
                'orchestration' {
                    $orchestration++
                    if ([string]::IsNullOrWhiteSpace($item.reason)) {
                        $errors += "$($jf.Name)/$($item.id): status=orchestration requires non-empty reason"
                    }
                }
                default {
                    $errors += "$($jf.Name)/$($item.id): invalid status '$($item.status)'"
                }
            }
        }
        $summary += [ordered]@{
            file          = $jf.Name
            guard         = $doc.guard
            total         = @($doc.items).Count
            converted     = $converted
            deferred      = $deferred
            orchestration = $orchestration
        }
    }
    return [ordered]@{
        ok     = ($errors.Count -eq 0)
        files  = $summary
        errors = $errors
    }
}

function Test-Honesty([object[]]$Ratchets, [string]$MessageText) {
    $nonZero = @($Ratchets | Where-Object { $_.quota -gt 0 })
    $violations = @()
    if ($nonZero.Count -gt 0 -and -not [string]::IsNullOrWhiteSpace($MessageText)) {
        # Detect false claims of total zeroing for still-non-zero debt categories
        foreach ($r in $nonZero) {
            if ($r.name -eq 'Src_Direct_QSaveFile_Files' -and $MessageText -match '(QSaveFile.*(清零|全部完成|100%)|全库写盘.*(清零|100%统一))') {
                $violations += "Commit/plan claims QSaveFile/write-path zeroing while Src_Direct_QSaveFile_Files quota > 0."
            } elseif ($r.name -eq 'Shell_ConcretePageTypeRefs' -and $MessageText -match '(Shell.*具体页面.*(清零|0/0|全部消除))') {
                $violations += "Commit/plan claims shell concrete page references zeroed while Shell_ConcretePageTypeRefs quota > 0."
            } elseif ($r.name -eq 'UI_Inline_SetStyleSheet' -and $MessageText -match '(setStyleSheet.*(清零|全部清除|0/0)|全仓样式.*(清零|100%完成))') {
                $violations += "Commit/plan claims inline setStyleSheet zeroed while UI_Inline_SetStyleSheet quota > 0 ($($r.actual)/$($r.quota))."
            } elseif ($r.name -eq 'UI_Raw_BDiagPattern' -and $MessageText -match '(BDiagPattern.*(清零|全部清除|0/0))') {
                $violations += "Commit/plan claims Qt::BDiagPattern zeroed while UI_Raw_BDiagPattern quota > 0 ($($r.actual)/$($r.quota))."
            }
        }
    }
    return [ordered]@{
        ok              = ($violations.Count -eq 0)
        nonZeroRatchets = @($nonZero | ForEach-Object { "$($_.name)=$($_.actual)/$($_.quota)(delete_in=$($_.delete_in))" })
        violations      = $violations
    }
}

# 1. Integrity check
$guardsSha = Get-FileSha256Upper $guardsFile
$gateSha = Get-FileSha256Upper $gateSelfFile
$integrityErrors = @()
if (-not [string]::IsNullOrWhiteSpace($ExpectedGuardsSha256) -and $guardsSha -cne $ExpectedGuardsSha256.ToUpperInvariant()) {
    $integrityErrors += "legacy_guards.cmake SHA-256 mismatch: expected=$($ExpectedGuardsSha256.ToUpperInvariant()), actual=$guardsSha"
}
if (-not [string]::IsNullOrWhiteSpace($ExpectedGateSha256) -and $gateSha -cne $ExpectedGateSha256.ToUpperInvariant()) {
    $integrityErrors += "gate.ps1 SHA-256 mismatch: expected=$($ExpectedGateSha256.ToUpperInvariant()), actual=$gateSha"
}

$headCommit = (& git -C $repoRoot rev-parse --short HEAD 2>$null | Select-Object -First 1)
if (-not $headCommit) { $headCommit = 'unknown' }
$qtPrefixResolved = Resolve-QtPrefix $QtPrefix
$offscreenFlag = if ($OffscreenTests) { 'ON' } else { 'OFF' }

# 2. Configure & parse guards
$configureCmd = "cmake -S `"$sourceDir`" -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBFC_OFFSCREEN_TESTS=$offscreenFlag `"-DCMAKE_PREFIX_PATH=$qtPrefixResolved`""
$cfgRes = Invoke-VsDevCommand $configureCmd
$guardData = Parse-GuardLines $cfgRes.Output

# 3. Inventory check
$inventoryRes = Test-InventoryFiles $inventoryDir $sourceDir

# 4. Honesty check
$msgToCheck = $CommitMessage
if ([string]::IsNullOrWhiteSpace($msgToCheck)) {
    $msgToCheck = ((& git -C $repoRoot log -1 --pretty=%B 2>$null) -join "`n")
}
$honestyRes = Test-Honesty $guardData.ratchets $msgToCheck

# 5. Optional Build + CTest + QmlLint (Full mode)
$buildRes = $null
$ctestRes = $null
$qmlLintRes = $null
$ctestJobs = if ($OffscreenTests) {
    [Math]::Max(4, [Math]::Min(14, [Environment]::ProcessorCount - 2))
} else {
    [Math]::Max(2, [Math]::Min(6, [Environment]::ProcessorCount))
}
if ($Mode -eq 'Full' -and $cfgRes.ExitCode -eq 0) {
    $buildCmd = "cmake --build `"$BuildDir`""
    $b = Invoke-VsDevCommand $buildCmd
    $buildRes = [ordered]@{
        command   = $buildCmd
        exitCode  = $b.ExitCode
        errorTail = if ($b.ExitCode -ne 0) { @($b.Output | Select-Object -Last 60) } else { @() }
    }

    if ($b.ExitCode -eq 0) {
        $prevPath = $env:PATH
        $prevPlatform = $env:QT_QPA_PLATFORM
        try {
            $env:PATH = "$qtPrefixResolved\bin;$env:PATH"
            if ($OffscreenTests) { $env:QT_QPA_PLATFORM = 'offscreen' }
            $ctOut = & ctest --test-dir $BuildDir -j $ctestJobs --output-on-failure --timeout 180 --no-tests=error 2>&1
            $ctCode = $LASTEXITCODE
            $ctLines = @($ctOut | ForEach-Object { $_.ToString() })
            $ctSummary = ($ctLines | Where-Object { $_ -match 'tests passed' } | Select-Object -Last 1)
            $ctTime = ($ctLines | Where-Object { $_ -match 'Total Test time' } | Select-Object -Last 1)
            $ctestRes = [ordered]@{
                exitCode  = $ctCode
                jobs      = $ctestJobs
                summary   = $ctSummary
                duration  = $ctTime
                errorTail = if ($ctCode -ne 0) { @($ctLines | Select-Object -Last 60) } else { @() }
            }
        } finally {
            $env:PATH = $prevPath
            $env:QT_QPA_PLATFORM = $prevPlatform
        }

        $qmllint = Join-Path $qtPrefixResolved 'bin\qmllint.exe'
        $qmlDir = Join-Path $sourceDir 'compare_app'
        $qmlFiles = @(Get-ChildItem -LiteralPath $qmlDir -Filter '*.qml' -File | Sort-Object Name)
        $qlExit = 0
        $qlAllOut = @()
        foreach ($qf in $qmlFiles) {
            $qlOut = & $qmllint $qf.FullName 2>&1
            if ($LASTEXITCODE -ne 0 -and $qlExit -eq 0) { $qlExit = $LASTEXITCODE }
            $qlAllOut += @($qlOut | ForEach-Object { $_.ToString() })
        }
        $qmlLintRes = [ordered]@{
            exitCode = $qlExit
            files    = @($qmlFiles | ForEach-Object { $_.Name })
            output   = $qlAllOut
        }
    }
}

# 6. Optional Revert-Must-Fail check (AGENTS.md §5.2)
$revertRes = $null
if ($Mode -eq 'RevertCheck') {
    $resolvedRevertFiles = @($RevertFiles | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    if ($resolvedRevertFiles.Count -eq 0) {
        throw 'RevertCheck 模式必须通过 -RevertFiles 指定要回滚验证的文件路径（相对仓库根，支持逗号分隔）。'
    }
    $backupDir = Join-Path $env:TEMP ("bfc_gate_revert_" + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force -Path $backupDir | Out-Null
    $savedFiles = @()
    $prevPath = $env:PATH
    $prevPlatform = $env:QT_QPA_PLATFORM
    try {
        foreach ($rf in $resolvedRevertFiles) {
            $abs = Join-Path $repoRoot $rf
            $bak = Join-Path $backupDir ($rf.Replace('\', '__').Replace('/', '__'))
            $existed = Test-Path -LiteralPath $abs
            if ($existed) {
                Copy-Item -LiteralPath $abs -Destination $bak -Force
            }
            $savedFiles += [pscustomobject]@{ Rel = $rf; Abs = $abs; Bak = $bak; Existed = $existed }
            & git -C $repoRoot checkout $RevertRef -- $rf 2>$null
            if ($LASTEXITCODE -ne 0) {
                if (Test-Path -LiteralPath $abs) { Remove-Item -LiteralPath $abs -Force }
            } elseif (Test-Path -LiteralPath $abs) {
                (Get-Item -LiteralPath $abs).LastWriteTimeUtc = [DateTime]::UtcNow
            }
        }

        if ($RevertCheckPhase -eq 'Configure') {
            $revRun = Invoke-VsDevCommand $configureCmd
            $revFailedAsExpected = ($revRun.ExitCode -ne 0)
            $revSnippet = @($revRun.Output | Where-Object { $_ -match 'CMake Error|FATAL_ERROR|EXCEEDED|WEAKENED|violation|FAILED|Next action' } | Select-Object -First 12)
        } else {
            $env:PATH = "$qtPrefixResolved\bin;$env:PATH"
            if ($OffscreenTests) { $env:QT_QPA_PLATFORM = 'offscreen' }
            $revBuildCmd = Resolve-RevertBuildCommand $BuildDir $RevertTestRegex
            $revBuild = Invoke-VsDevCommand $revBuildCmd
            if ($revBuild.ExitCode -ne 0) {
                $revRun = $revBuild
                $revFailedAsExpected = $true
                $revSnippet = @($revBuild.Output | Select-Object -Last 15)
            } else {
                $ctArgs = @('--test-dir', $BuildDir, '-j', $ctestJobs, '--output-on-failure', '--timeout', '180')
                if (-not [string]::IsNullOrWhiteSpace($RevertTestRegex)) { $ctArgs += @('-R', $RevertTestRegex) }
                $ctOut = & ctest @ctArgs 2>&1
                $revRun = [pscustomobject]@{ ExitCode = $LASTEXITCODE; Output = @($ctOut | ForEach-Object { $_.ToString() }) }
                $revFailedAsExpected = ($revRun.ExitCode -ne 0)
                $revSnippet = @($revRun.Output | Select-Object -Last 15)
            }
        }
    } finally {
        foreach ($sf in $savedFiles) {
            if ($sf.Existed) {
                Copy-Item -LiteralPath $sf.Bak -Destination $sf.Abs -Force
                if (Test-Path -LiteralPath $sf.Abs) {
                    (Get-Item -LiteralPath $sf.Abs).LastWriteTimeUtc = [DateTime]::UtcNow
                }
            } elseif (Test-Path -LiteralPath $sf.Abs) {
                Remove-Item -LiteralPath $sf.Abs -Force
            }
        }
        $env:PATH = $prevPath
        $env:QT_QPA_PLATFORM = $prevPlatform
        Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $backupDir
    }
    $postRestoreCfg = Invoke-VsDevCommand $configureCmd
    $postRestoreExit = $postRestoreCfg.ExitCode
    if ($postRestoreExit -eq 0 -and $RevertCheckPhase -eq 'CTest') {
        $prevPath2 = $env:PATH
        $prevPlatform2 = $env:QT_QPA_PLATFORM
        try {
            $env:PATH = "$qtPrefixResolved\bin;$env:PATH"
            if ($OffscreenTests) { $env:QT_QPA_PLATFORM = 'offscreen' }
            $postBuildCmd = Resolve-RevertBuildCommand $BuildDir $RevertTestRegex
            $postBuild = Invoke-VsDevCommand $postBuildCmd
            $postRestoreExit = $postBuild.ExitCode
            if ($postRestoreExit -eq 0) {
                $ctArgs2 = @('--test-dir', $BuildDir, '-j', $ctestJobs, '--output-on-failure', '--timeout', '180', '--no-tests=error')
                if (-not [string]::IsNullOrWhiteSpace($RevertTestRegex)) { $ctArgs2 += @('-R', $RevertTestRegex) }
                $null = & ctest @ctArgs2 2>&1
                $postRestoreExit = $LASTEXITCODE
            }
        } finally {
            $env:PATH = $prevPath2
            $env:QT_QPA_PLATFORM = $prevPlatform2
        }
    }
    $revertRes = [ordered]@{
        revertRef          = $RevertRef
        revertFiles        = $resolvedRevertFiles
        phase              = $RevertCheckPhase
        revertedExitCode   = $revRun.ExitCode
        failedAsExpected   = $revFailedAsExpected
        revertedErrorLines = $revSnippet
        restoredExitCode   = $postRestoreExit
        ok                 = ($revFailedAsExpected -and $postRestoreExit -eq 0)
    }
}

$overallOk = ($integrityErrors.Count -eq 0) `
    -and ($cfgRes.ExitCode -eq 0) `
    -and $inventoryRes.ok `
    -and $honestyRes.ok `
    -and ($null -eq $buildRes -or $buildRes.exitCode -eq 0) `
    -and ($null -eq $ctestRes -or $ctestRes.exitCode -eq 0) `
    -and ($null -eq $qmlLintRes -or $qmlLintRes.exitCode -eq 0) `
    -and ($null -eq $revertRes -or $revertRes.ok)

$report = [ordered]@{
    schemaVersion = 1
    timestampUtc  = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
    mode          = $Mode
    headCommit    = $headCommit
    overallOk     = $overallOk
    integrity     = [ordered]@{
        ok                   = ($integrityErrors.Count -eq 0)
        legacyGuardsSha256   = $guardsSha
        gateScriptSha256     = $gateSha
        errors               = $integrityErrors
    }
    configure     = [ordered]@{
        command   = $configureCmd
        exitCode  = $cfgRes.ExitCode
        guards    = $guardData
        errorTail = if ($cfgRes.ExitCode -ne 0) { @($cfgRes.Output | Select-Object -Last 20) } else { @() }
    }
    inventory     = $inventoryRes
    honesty       = $honestyRes
    build         = $buildRes
    ctest         = $ctestRes
    qmllint       = $qmlLintRes
    revertCheck   = $revertRes
}

$reportDir = Split-Path -Parent $ReportPath
if ($reportDir -and -not (Test-Path -LiteralPath $reportDir)) {
    New-Item -ItemType Directory -Force -Path $reportDir | Out-Null
}
$report | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $ReportPath -Encoding utf8

Write-Output "GATE_REPORT=$ReportPath"
Write-Output "LEGACY_GUARDS_SHA256=$guardsSha"
Write-Output "GATE_SCRIPT_SHA256=$gateSha"
Write-Output "GATE_RESULT=$(if ($overallOk) { 'PASS' } else { 'FAIL' })"

if (-not $overallOk) {
    if ($integrityErrors.Count -gt 0) { Write-Error ($integrityErrors -join "`n") }
    if ($cfgRes.ExitCode -ne 0) {
        Write-Output ($cfgRes.Output | Select-Object -Last 25)
    }
    if (-not $inventoryRes.ok) { Write-Output ($inventoryRes.errors -join "`n") }
    if (-not $honestyRes.ok) { Write-Output ($honestyRes.violations -join "`n") }
    if ($null -ne $buildRes -and $buildRes.exitCode -ne 0 -and $buildRes.errorTail) {
        Write-Output "--- BUILD ERROR TAIL ---"
        Write-Output ($buildRes.errorTail -join "`n")
    }
    if ($null -ne $ctestRes -and $ctestRes.exitCode -ne 0 -and $ctestRes.errorTail) {
        Write-Output "--- CTEST ERROR TAIL ---"
        Write-Output ($ctestRes.errorTail -join "`n")
    }
    if ($null -ne $revertRes -and -not $revertRes.ok) {
        Write-Output "RevertCheck failed: failedAsExpected=$($revertRes.failedAsExpected), restoredExitCode=$($revertRes.restoredExitCode)"
    }
    exit 1
}
exit 0
