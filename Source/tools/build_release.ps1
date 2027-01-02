#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Toolchain', 'Configure', 'Build', 'Test', 'QmlLint', 'Install')]
    [string]$Phase,
    [switch]$CleanFirst,
    [string[]]$Targets = @(),
    [string]$TestRegex = '',
    [switch]$Compact
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force
if ($CleanFirst -and $Phase -ne 'Build') {
    throw 'CleanFirst 仅适用于 Build 阶段'
}
$sourceDir = Split-Path $PSScriptRoot -Parent
$workDir = Split-Path $sourceDir -Parent
$buildDir = Join-Path $workDir '_build\v3-msvc2022-release'
$installDir = Join-Path $workDir '_install\v3-msvc2022-release'
$logDir = Join-Path $workDir '_build\logs'
$originalPsModulePath = $env:PSModulePath

function Invoke-PhaseCommand {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [Parameter(Mandatory = $true)][string[]]$Arguments,
        [Parameter(Mandatory = $true)][string]$StepLabel,
        [switch]$UseCompact
    )
    if (-not $UseCompact) {
        & $FilePath @Arguments
        return $LASTEXITCODE
    }
    New-Item -ItemType Directory -Path $logDir -Force | Out-Null
    $logFile = Join-Path $logDir ("build_release_{0}.log" -f $StepLabel)
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $lines = @(& $FilePath @Arguments 2>&1 | ForEach-Object { $_.ToString() })
    $code = $LASTEXITCODE
    $sw.Stop()
    Set-Content -LiteralPath $logFile -Value $lines -Encoding utf8
    if ($code -eq 0) {
        $warns = @($lines | Where-Object { $_ -match ':\s*warning C\d+' }).Count
        $summaryLine = @($lines | Where-Object { $_ -match 'tests passed|RESULT=|Configuring done|Generating done|Total Test time' } | Select-Object -Last 2) -join ' | '
        [Console]::WriteLine(("COMPACT_OK step={0}; elapsedMs={1}; warnings={2}; log={3}{4}" -f $StepLabel, $sw.ElapsedMilliseconds, $warns, $logFile, $(if ($summaryLine) { "; detail=$summaryLine" } else { '' })))
        return 0
    }
    [Console]::WriteLine(("COMPACT_FAIL step={0}; exit={1}; elapsedMs={2}; log={3}" -f $StepLabel, $code, $sw.ElapsedMilliseconds, $logFile))
    $errs = @($lines | Where-Object {
        ($_ -match '^(FAILED:|ninja:|CMake Error|LINK :|fatal error|\s*\d+\s*-\s*.*\(Failed\))') -or
        ($_ -match ':\s*error (C|LNK)\d+') -or
        ($_ -match 'tests passed')
    })
    foreach ($l in ($errs | Select-Object -First 40)) { [Console]::WriteLine($l) }
    if ($errs.Count -eq 0) {
        foreach ($l in ($lines | Select-Object -Last 30)) { [Console]::WriteLine($l) }
    }
    return $code
}

if (($Phase -eq 'Configure') -and
    ((Test-Path -LiteralPath $buildDir) -or (Test-Path -LiteralPath $installDir))) {
    throw "配置前必须删除已有构建和安装目录：$workDir"
}
if (($Phase -in @('Build', 'Test', 'Install')) -and
    (-not (Test-Path -LiteralPath $buildDir))) {
    throw "构建目录不存在，请先执行 Configure 阶段：$buildDir"
}

$vsPath = Resolve-BfcVsInstallation
if ([string]::IsNullOrWhiteSpace($vsPath)) {
    throw 'A Visual Studio 2022 instance with x64 C++ tools was not found.'
}

if (-not (Import-BfcMsvcEnv -VsPath $vsPath)) {
    throw "Failed to initialize MSVC x64 environment under $vsPath"
}
$env:PSModulePath = $originalPsModulePath

# Keep /showIncludes output stable for CMake's Ninja dependency scanner.
$env:VSLANG = '1033'

$sccachePath = Resolve-BfcSccache
if ($sccachePath) {
    $env:PATH = (Split-Path $sccachePath -Parent) + ';' + $env:PATH
}
$ninjaPath = Resolve-BfcNinja -VsPath $vsPath
if ($ninjaPath) {
    $env:PATH = (Split-Path $ninjaPath -Parent) + ';' + $env:PATH
}
$cmakePath = Resolve-BfcCmake -VsPath $vsPath
if ($cmakePath) {
    $env:PATH = (Split-Path $cmakePath -Parent) + ';' + $env:PATH
}

$qtPrefix = Resolve-BfcQtPrefix -RequireCmakeConfig
if ($qtPrefix) {
    $env:CMAKE_PREFIX_PATH = $qtPrefix
}

Push-Location $sourceDir
try {
    switch ($Phase) {
        'Toolchain' {
            & (Join-Path $PSScriptRoot 'verify_toolchain.ps1') -AllowMissingImageFormats
            if ($LASTEXITCODE -ne 0) {
                throw "工具链验证失败，退出码 $LASTEXITCODE"
            }
        }
        'Configure' {
            $ec = Invoke-PhaseCommand -FilePath 'cmake.exe' -Arguments @('--preset', 'v3-msvc2022-release') -StepLabel 'configure' -UseCompact:$Compact
            if ($ec -ne 0) {
                throw "CMake 配置失败，退出码 $ec"
            }
        }
        'Build' {
            $buildArgs = @('--build', '--preset', 'v3-msvc2022-release')
            if ($CleanFirst) {
                $buildArgs += '--clean-first'
            }
            $resolvedTargets = @($Targets | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
            if ($resolvedTargets.Count -gt 0) {
                $buildArgs += '--target'
                $buildArgs += $resolvedTargets
            }
            $ec = Invoke-PhaseCommand -FilePath 'cmake.exe' -Arguments $buildArgs -StepLabel 'build' -UseCompact:$Compact
            if ($ec -ne 0) {
                throw "CMake 构建失败，退出码 $ec"
            }
            if ($resolvedTargets.Count -eq 0) {
                $objTarget = @('ui/text/CMakeFiles/bfc_ui_text.dir/textcomparepage.cpp.obj', 'CMakeFiles/bfc_ui_text.dir/ui/text/textcomparepage.cpp.obj') | Where-Object {
                    $null = & ninja.exe -C $buildDir -t query $_ 2>$null
                    $LASTEXITCODE -eq 0
                } | Select-Object -First 1
                if (-not $objTarget) {
                    throw 'Ninja 未找到 textcomparepage.cpp.obj 构建节点，禁止将本次构建视为有效'
                }
                $headerDependencies = & ninja.exe -C $buildDir -t deps $objTarget
                if ($LASTEXITCODE -ne 0) {
                    throw "Ninja 头文件依赖检查失败，退出码 $LASTEXITCODE"
                }
                if (-not ($headerDependencies -match '[/\\]workflowux\.h$')) {
                    throw 'Ninja 未记录 Text 对 workflowux.h 的依赖，禁止将本次构建视为有效'
                }
                Write-Output 'RESULT=HEADER_DEPENDENCIES_READY'
            }
        }
        'Test' {
            $testArgs = @('--preset', 'v3-msvc2022-release')
            if (-not [string]::IsNullOrWhiteSpace($TestRegex)) {
                $testArgs += @('-R', $TestRegex, '--output-on-failure')
            }
            $ec = Invoke-PhaseCommand -FilePath 'ctest.exe' -Arguments $testArgs -StepLabel 'test' -UseCompact:$Compact
            if ($ec -ne 0) {
                throw "CTest 失败，退出码 $ec"
            }
        }
        'QmlLint' {
            $qmlFiles = @(Get-ChildItem -LiteralPath (Join-Path $sourceDir 'compare_app') -Filter '*.qml' -File -ErrorAction SilentlyContinue)
            if ($qmlFiles.Count -eq 0) {
                Write-Output 'QMLLINT_SKIPPED_NO_QML_FILES'
            } else {
                $ec = Invoke-PhaseCommand -FilePath 'cmake.exe' -Arguments @('--build', $buildDir, '--target', 'all_qmllint') -StepLabel 'qmllint' -UseCompact:$Compact
                if ($ec -ne 0) {
                    throw "QML lint 失败，退出码 $ec"
                }
            }
        }
        'Install' {
            $ec = Invoke-PhaseCommand -FilePath 'cmake.exe' -Arguments @('--install', $buildDir) -StepLabel 'install' -UseCompact:$Compact
            if ($ec -ne 0) {
                throw "CMake 安装失败，退出码 $ec"
            }
        }
    }
} finally {
    Pop-Location
}

Write-Output "RESULT=$($Phase.ToUpperInvariant())_READY; build=$buildDir; install=$installDir"
