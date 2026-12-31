#Requires -Version 7.0
<#
.SYNOPSIS
    Fast local incremental configure, build & targeted CTest runner (cached vcvars64 + VSLANG=1033 + Qt + Ninja + affected-target auto selection).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/dev.ps1 -Targets test_apptheme_kit,Compare -TestRegex "^test_apptheme_kit$"
    pwsh -NoProfile -File Source/tools/dev.ps1 -Targets test_textcomparer -Labels core_algorithms
    pwsh -NoProfile -File Source/tools/dev.ps1 -Affected -Compact
    pwsh -NoProfile -File Source/tools/dev.ps1 -Asan -Targets test_textcomparer -TestRegex "^test_textcomparer$"
#>
[CmdletBinding()]
param(
    [string]$BuildDir = '',
    [string]$Targets = '',
    [string]$TestRegex = '',
    [string]$Labels = '',
    [string]$QtPrefix = '',
    [int]$Jobs = 0,
    [switch]$Configure,
    [switch]$Asan,
    [switch]$Affected,
    [string]$AffectedBase = 'HEAD',
    [switch]$NoBuild,
    [switch]$NoLld,
    [switch]$KeepGoing,
    [switch]$Compact,
    [switch]$Offscreen = $true
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force
$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = if ($Asan) {
        Join-Path $repoRoot '_build\asan'
    } else {
        Join-Path $repoRoot '_build\gate-check'
    }
}
if ($Jobs -le 0) {
    $cpu = [Environment]::ProcessorCount
    $Jobs = if ($Offscreen) {
        [Math]::Max(4, [Math]::Min(14, $cpu - 2))
    } else {
        [Math]::Max(2, [Math]::Min(6, $cpu))
    }
}

$tc = Get-BfcToolchainEnv -QtPrefix $QtPrefix
$qtRoot = $tc.QtPrefix
if ([string]::IsNullOrWhiteSpace($qtRoot)) {
    throw '未找到 Qt 6.8+ (<7.0) 路径，请通过 -QtPrefix、$env:Qt6_DIR、$env:CMAKE_PREFIX_PATH 或 Source/tools/.toolchain.local.json 指定。'
}

if ($tc.VsPath) {
    [void](Import-BfcMsvcEnv -VsPath $tc.VsPath)
}

$env:VSLANG = '1033'
$lldPath = if (-not $NoLld -and -not $Asan) { Resolve-BfcLlvmTool -ToolName 'lld-link.exe' -VsPath $tc.VsPath } else { $null }
$extraPath = [System.Collections.Generic.List[string]]::new()
if ($tc.Sccache) { $extraPath.Add((Split-Path $tc.Sccache -Parent)) }
if ($tc.NinjaBinDir) { $extraPath.Add($tc.NinjaBinDir) }
if ($tc.CmakeBinDir) { $extraPath.Add($tc.CmakeBinDir) }
if ($tc.QtBinDir) { $extraPath.Add($tc.QtBinDir) }
if ($Asan -and $tc.MsvcBinDir -and (Test-Path -LiteralPath (Join-Path $tc.MsvcBinDir 'clang_rt.asan_dynamic-x86_64.dll') -PathType Leaf)) {
    $extraPath.Add($tc.MsvcBinDir)
}
if ($extraPath.Count -gt 0) {
    $env:PATH = (($extraPath | Select-Object -Unique) -join ';') + ';' + $env:PATH
}
if ($lldPath) {
    $lldDir = Split-Path $lldPath -Parent
    if ($env:PATH -notlike "*$lldDir*") {
        $env:PATH = $env:PATH + ';' + $lldDir
    }
}

function Invoke-BuildTool([string]$FilePath, [string[]]$Arguments, [bool]$CompactOutput = $false) {
    if (-not $CompactOutput) {
        & $FilePath @Arguments
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        return
    }
    $lines = @(& $FilePath @Arguments 2>&1 | ForEach-Object { $_.ToString() })
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        $warns = @($lines | Where-Object { $_ -match ':\s*warning C\d+' })
        Write-Output ("BUILD_OK (warnings=$($warns.Count))")
        foreach ($w in ($warns | Select-Object -First 20)) { Write-Output $w }
        return
    }
    $filtered = @($lines | Where-Object {
        ($_ -match '^(FAILED:|ninja:|CMake Error|LINK :|fatal error)') -or
        ($_ -match ':\s*(error|warning) C\d+') -or
        ($_ -match ':\s*error LNK\d+')
    })
    foreach ($l in ($filtered | Select-Object -First 60)) { Write-Output $l }
    if ($filtered.Count -eq 0) {
        foreach ($l in ($lines | Select-Object -Last 30)) { Write-Output $l }
    }
    exit $code
}

function Resolve-AffectedTargetsAndRegex([string]$BuildPath, [string]$BaseRef) {
    $changed = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($gitArgs in @(
        @('-C', $repoRoot, 'diff', '--name-only', $BaseRef),
        @('-C', $repoRoot, 'diff', '--name-only', '--cached'),
        @('-C', $repoRoot, 'ls-files', '--others', '--exclude-standard')
    )) {
        $out = @(& git @gitArgs 2>$null)
        foreach ($line in $out) {
            if (-not [string]::IsNullOrWhiteSpace($line)) { [void]$changed.Add($line.Trim().Replace('\', '/')) }
        }
    }
    $targets = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    $allTests = @(& ctest --test-dir $BuildPath -N 2>$null | ForEach-Object {
        if ($_ -match '^\s*Test\s+#\d+:\s+(\S+)\s*$') { $Matches[1] }
    })
    $testExeSet = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($t in $allTests) {
        $base = ($t -replace '_shard\d+$', '') -replace '_150$|_200$', ''
        [void]$testExeSet.Add($base)
    }

    # Walk Ninja dependency graph forward from changed Source files to discover affected test targets
    $ninja = if ($tc.Ninja) { $tc.Ninja } else { 'ninja.exe' }
    $queue = [System.Collections.Generic.Queue[string]]::new()
    $visited = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    $subCmakeMap = @{
        'Source/ui/binary/CMakeLists.txt'  = @('ui/binary/bfc_ui_binary.lib')
        'Source/ui/text/CMakeLists.txt'    = @('ui/text/bfc_ui_text.lib')
        'Source/ui/folder/CMakeLists.txt'  = @('ui/folder/bfc_ui_folder.lib')
        'Source/ui/table/CMakeLists.txt'   = @('ui/table/bfc_ui_table.lib')
        'Source/ui/image/CMakeLists.txt'   = @('ui/image/bfc_ui_image.lib')
        'Source/ui/viewers/CMakeLists.txt' = @('ui/viewers/bfc_ui_archive.lib', 'ui/viewers/bfc_ui_executable.lib', 'ui/viewers/bfc_ui_media.lib', 'ui/viewers/bfc_ui_registry.lib')
        'Source/ui/kit/CMakeLists.txt'     = @('ui/kit/bfc_ui_kit.lib')
        'Source/ui/shell/CMakeLists.txt'   = @('ui/shell/bfc_shell.lib')
        'Source/src/CMakeLists.txt'        = @('src/bfc_domain.lib', 'src/bfc_io.lib', 'src/bfc_algo_archive.lib', 'src/bfc_algo_table.lib', 'src/bfc_table_adapters.lib', 'src/bfc_algo_core.lib', 'src/bfc_algo_media.lib', 'src/bfc_algo_platform.lib', 'src/bfc_execution.lib', 'src/bfc_infrastructure.lib', 'src/bfc_application.lib')
    }
    foreach ($rel in $changed) {
        if ($rel -match '^Source/CMakeLists\.txt$|^Source/cmake/|^Source/src/third_party/CMakeLists\.txt$') {
            return [pscustomobject]@{ FullFallback = $true; Targets = @(); Regex = '' }
        }
        if ($rel -eq 'Source/tests/CMakeLists.txt') {
            # If only specific test files changed alongside tests/CMakeLists.txt, let them drive selection;
            # if only tests/CMakeLists.txt changed, fall back to full test check.
            $hasOtherTestChange = @($changed | Where-Object { $_ -like 'Source/tests/*' -and $_ -ne 'Source/tests/CMakeLists.txt' }).Count -gt 0
            if (-not $hasOtherTestChange) {
                return [pscustomobject]@{ FullFallback = $true; Targets = @(); Regex = '' }
            }
            continue
        }
        if ($subCmakeMap.ContainsKey($rel)) {
            $mappedAny = $false
            foreach ($libNode in $subCmakeMap[$rel]) {
                $null = & $ninja -C $BuildPath -t query $libNode 2>$null
                if ($LASTEXITCODE -eq 0) {
                    $mappedAny = $true
                    if ($visited.Add($libNode)) { $queue.Enqueue($libNode) }
                }
            }
            if (-not $mappedAny) {
                return [pscustomobject]@{ FullFallback = $true; Targets = @(); Regex = '' }
            }
            continue
        }
        if ($rel.StartsWith('Source/', [System.StringComparison]::OrdinalIgnoreCase)) {
            $abs = (Join-Path $repoRoot $rel).Replace('\', '/')
            if ($visited.Add($abs)) { $queue.Enqueue($abs) }
            $relFromSource = $rel.Substring(7)
            if ($visited.Add($relFromSource)) { $queue.Enqueue($relFromSource) }
            # Also seed owning module library when a brand-new .cpp/.h is not yet in Ninja's dep graph
            if ($rel -match '^Source/ui/(binary|text|folder|table|image|kit|shell)/') {
                $mod = $Matches[1]
                $modLib = if ($mod -eq 'shell') { 'ui/shell/bfc_shell.lib' } else { "ui/$mod/bfc_ui_$mod.lib" }
                $null = & $ninja -C $BuildPath -t query $abs 2>$null
                if ($LASTEXITCODE -ne 0 -and $visited.Add($modLib)) { $queue.Enqueue($modLib) }
            } elseif ($rel -match '^Source/ui/viewers/(archive|executable|media|registry)') {
                $vmod = $Matches[1]
                $vLib = "ui/viewers/bfc_ui_$vmod.lib"
                $null = & $ninja -C $BuildPath -t query $abs 2>$null
                if ($LASTEXITCODE -ne 0 -and $visited.Add($vLib)) { $queue.Enqueue($vLib) }
            }
        }
    }

    $steps = 0
    while ($queue.Count -gt 0 -and $steps -lt 400) {
        $node = $queue.Dequeue()
        $steps++
        $qOut = @(& $ninja -C $BuildPath -t query $node 2>$null)
        if ($LASTEXITCODE -ne 0) { continue }
        $inOutputs = $false
        foreach ($line in $qOut) {
            if ($line -match '^\s*outputs:\s*$') { $inOutputs = $true; continue }
            if ($line -match '^\s*input:') { $inOutputs = $false; continue }
            if ($inOutputs -and $line -match '^\s{4}(\S.*)$') {
                $outNode = $Matches[1].Trim()
                if ($outNode -match '(?:^|/)([^/]+)\.exe$') {
                    $exeStem = $Matches[1]
                    if ($exeStem -eq 'Compare' -or $testExeSet.Contains($exeStem)) {
                        [void]$targets.Add($exeStem)
                    }
                } elseif ($outNode -match '\.(obj|lib|pch|cpp|h)$' -and $visited.Add($outNode)) {
                    $queue.Enqueue($outNode)
                }
            }
        }
    }

    $matchedTests = @($allTests | Where-Object {
        $base = ($_ -replace '_shard\d+$', '') -replace '_150$|_200$', ''
        $targets.Contains($base)
    })
    $regex = if ($matchedTests.Count -gt 0) {
        '^(' + (($matchedTests | ForEach-Object { [regex]::Escape($_) }) -join '|') + ')$'
    } else {
        ''
    }
    return [pscustomobject]@{
        FullFallback = $false
        Targets      = @($targets | Sort-Object)
        Regex        = $regex
    }
}

$cacheFile = Join-Path $BuildDir 'CMakeCache.txt'
if ($Configure -or -not (Test-Path -LiteralPath $cacheFile -PathType Leaf)) {
    $buildType = if ($Asan) { 'RelWithDebInfo' } else { 'Release' }
    $offscreenFlag = if ($Offscreen) { 'ON' } else { 'OFF' }
    $asanFlag = if ($Asan) { 'ON' } else { 'OFF' }
    $pchFlag = if ($Asan) { 'OFF' } else { 'ON' }
    $lldFlag = if ($lldPath) { 'ON' } else { 'OFF' }
    $cfgArgs = @(
        '-S', $sourceDir,
        '-B', $BuildDir,
        '-G', 'Ninja',
        '-DCMAKE_C_COMPILER=cl.exe',
        '-DCMAKE_CXX_COMPILER=cl.exe',
        "-DCMAKE_BUILD_TYPE=$buildType",
        "-DBFC_OFFSCREEN_TESTS=$offscreenFlag",
        "-DBFC_ENABLE_ASAN=$asanFlag",
        "-DBFC_ENABLE_PCH=$pchFlag",
        "-DBFC_USE_LLD=$lldFlag",
        '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
        "-DCMAKE_PREFIX_PATH=$qtRoot"
    )
    Invoke-BuildTool 'cmake.exe' $cfgArgs $false
}

$targetList = @($Targets -split ',' | ForEach-Object { $_.Trim() } | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
if ($Affected -and $targetList.Count -eq 0 -and [string]::IsNullOrWhiteSpace($TestRegex) -and [string]::IsNullOrWhiteSpace($Labels)) {
    $aff = Resolve-AffectedTargetsAndRegex -BuildPath $BuildDir -BaseRef $AffectedBase
    if ($aff.FullFallback) {
        Write-Output 'AFFECTED_MODE: CMakeLists/cmake changed -> falling back to full build & test'
        $TestRegex = '.*'
    } elseif ($aff.Targets.Count -eq 0) {
        Write-Output 'AFFECTED_MODE: no C++ build targets affected by current git diff'
        exit 0
    } else {
        $targetList = @($aff.Targets)
        $TestRegex = $aff.Regex
        Write-Output ("AFFECTED_MODE: targets=({0})" -f ($targetList -join ', '))
    }
}

if (-not $NoBuild) {
    $buildArgs = [System.Collections.Generic.List[string]]::new()
    $buildArgs.Add('--build')
    $buildArgs.Add($BuildDir)
    if ($targetList.Count -eq 0 -and -not [string]::IsNullOrWhiteSpace($Labels)) {
        $listed = @(& ctest --test-dir $BuildDir -N -L $Labels)
        $targetList = @($listed | ForEach-Object {
            if ($_ -match '^\s*Test\s+#\d+:\s+(\S+)\s*$') {
                $t = $Matches[1]
                $t = $t -replace '_shard\d+$', ''
                $t = $t -replace '_150$|_200$', ''
                $t
            }
        } | Where-Object { $_ -and $_ -notmatch '^test_(large_file_validation_tool|explorer_integration_script)$' } | Select-Object -Unique)
    }
    if ($targetList.Count -gt 0) {
        $buildArgs.Add('--target')
        foreach ($t in $targetList) { $buildArgs.Add($t) }
    }
    if ($KeepGoing) {
        $buildArgs.Add('--')
        $buildArgs.Add('-k')
        $buildArgs.Add('0')
    }
    Invoke-BuildTool 'cmake.exe' @($buildArgs) $Compact.IsPresent
}

if (-not [string]::IsNullOrWhiteSpace($TestRegex) -or -not [string]::IsNullOrWhiteSpace($Labels)) {
    if ($Offscreen) { $env:QT_QPA_PLATFORM = 'offscreen' }
    $ctestArgs = @('--test-dir', $BuildDir, '-j', "$Jobs", '--output-on-failure', '--timeout', '180', '--no-tests=error')
    if (-not [string]::IsNullOrWhiteSpace($TestRegex)) {
        $ctestArgs += @('-R', $TestRegex)
    }
    if (-not [string]::IsNullOrWhiteSpace($Labels)) {
        $ctestArgs += @('-L', $Labels)
    }
    & ctest @ctestArgs
    exit $LASTEXITCODE
}
exit 0
