#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RuntimeDir,

    [string]$QtRoot = '',
    [string]$Dumpbin = ''
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

if ([string]::IsNullOrWhiteSpace($QtRoot)) {
    $QtRoot = Resolve-BfcQtPrefix
}
if ([string]::IsNullOrWhiteSpace($QtRoot)) {
    throw '未找到 Qt 6.8+ (<7.0) 路径，请通过 -QtRoot、$env:Qt6_DIR、$env:CMAKE_PREFIX_PATH 或 Source/tools/.toolchain.local.json 指定。'
}

if ([string]::IsNullOrWhiteSpace($Dumpbin)) {
    $msvcBin = Resolve-BfcMsvcBinDir
    if ($msvcBin) {
        $candidate = Join-Path $msvcBin 'dumpbin.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $Dumpbin = $candidate
        }
    }
}
if ([string]::IsNullOrWhiteSpace($Dumpbin)) {
    throw '找不到 dumpbin.exe，请安装 Visual Studio 2022 C++ 工具链或显式传入 -Dumpbin。'
}

$resolvedRuntime = (Resolve-Path -LiteralPath $RuntimeDir).Path
$resolvedQtRoot = (Resolve-Path -LiteralPath $QtRoot).Path
$resolvedDumpbin = (Resolve-Path -LiteralPath $Dumpbin).Path
$executable = Join-Path $resolvedRuntime 'Compare.exe'
if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
    throw "找不到 Compare.exe：$executable"
}

$dumpbinOutput = @(& $resolvedDumpbin /DEPENDENTS $executable 2>&1)
if ($LASTEXITCODE -ne 0) {
    throw "dumpbin /DEPENDENTS 失败，退出码 $LASTEXITCODE：`n$($dumpbinOutput -join "`n")"
}

$dependencies = @(
    foreach ($line in $dumpbinOutput) {
        if ($line -match '^\s+([A-Za-z0-9_.-]+\.dll)\s*$') {
            $Matches[1]
        }
    }
)
if ($dependencies.Count -eq 0) {
    throw 'dumpbin 没有返回可审计的 DLL 直接依赖。'
}

$systemDependencies = @('KERNEL32.dll', 'USER32.dll', 'SHELL32.dll', 'VERSION.dll', 'ADVAPI32.dll', 'CRYPT32.dll', 'bcrypt.dll', 'XmlLite.dll', 'ole32.dll')
$appLocalDependencies = @($dependencies | Where-Object { $_ -notin $systemDependencies })
foreach ($dependency in $appLocalDependencies) {
    $dependencyPath = Join-Path $resolvedRuntime $dependency
    if (-not (Test-Path -LiteralPath $dependencyPath -PathType Leaf)) {
        throw "运行包缺少 app-local 直接依赖：$dependency"
    }
}

$requiredFiles = @(
    'ucrtbase.dll',
    'plugins\platforms\qwindows.dll',
    'plugins\styles\qmodernwindowsstyle.dll',
    'plugins\imageformats\qsvg.dll',
    'plugins\iconengines\qsvgicon.dll'
)
foreach ($relativePath in $requiredFiles) {
    $requiredPath = Join-Path $resolvedRuntime $relativePath
    if (-not (Test-Path -LiteralPath $requiredPath -PathType Leaf)) {
        throw "运行包缺少关键运行时文件：$relativePath"
    }
}

$forbiddenRuntimeItems = @(
    'vc_redist.x64.exe',
    'CompareLargeFileValidation.exe',
    'Qt6Quick.dll',
    'Qt6Qml.dll',
    'd3dcompiler_47.dll',
    'dxcompiler.dll',
    'qml'
)
foreach ($forbidden in $forbiddenRuntimeItems) {
    $forbiddenPath = Join-Path $resolvedRuntime $forbidden
    if (Test-Path -LiteralPath $forbiddenPath) {
        throw "运行包不应包含已瘦身剔除的冗余产物：$forbidden"
    }
}

$runtimeQtCore = Join-Path $resolvedRuntime 'Qt6Core.dll'
$officialQtCore = Join-Path $resolvedQtRoot 'bin\Qt6Core.dll'
$runtimeQtCoreHash = (Get-FileHash -LiteralPath $runtimeQtCore -Algorithm SHA256).Hash
$officialQtCoreHash = (Get-FileHash -LiteralPath $officialQtCore -Algorithm SHA256).Hash
if ($runtimeQtCoreHash -ne $officialQtCoreHash) {
    throw "运行包 Qt6Core.dll 与官方 Qt 副本哈希不一致：runtime=$runtimeQtCoreHash; official=$officialQtCoreHash"
}

$referencesDir = Join-Path $resolvedRuntime 'docs\references'
if (Test-Path -LiteralPath $referencesDir) {
    throw "运行包不应包含官方参考目录：$referencesDir"
}

$files = @(Get-ChildItem -LiteralPath $resolvedRuntime -File -Recurse)
$totalBytes = ($files | Measure-Object -Property Length -Sum).Sum
Write-Output "RESULT=INSTALL_AUDIT_READY; runtime=$resolvedRuntime; directDependencies=$($dependencies.Count); appLocalDependencies=$($appLocalDependencies.Count); files=$($files.Count); bytes=$totalBytes; qt6CoreSha256=$runtimeQtCoreHash; references=excluded"
