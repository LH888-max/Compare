#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RuntimeDir,

    [string]$QtRoot = 'C:\Qt\6.8.3\msvc2022_64',
    [string]$Dumpbin = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\dumpbin.exe'
)

$ErrorActionPreference = 'Stop'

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

$systemDependencies = @('KERNEL32.dll', 'USER32.dll', 'SHELL32.dll', 'VERSION.dll')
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
    'qml\QtQuick\qtquick2plugin.dll',
    'qml\QtQml\qmlplugin.dll'
)
foreach ($relativePath in $requiredFiles) {
    $requiredPath = Join-Path $resolvedRuntime $relativePath
    if (-not (Test-Path -LiteralPath $requiredPath -PathType Leaf)) {
        throw "运行包缺少关键运行时文件：$relativePath"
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
