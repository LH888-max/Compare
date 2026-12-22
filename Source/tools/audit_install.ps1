#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RuntimeDir,

    [string]$QtRoot = '',
    [string]$Dumpbin = ''
)

$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($QtRoot)) {
    $qtCandidates = [System.Collections.Generic.List[string]]::new()
    if (-not [string]::IsNullOrWhiteSpace($env:Qt6_DIR)) { $qtCandidates.Add($env:Qt6_DIR.Trim()) }
    if (-not [string]::IsNullOrWhiteSpace($env:CMAKE_PREFIX_PATH)) {
        foreach ($entry in ($env:CMAKE_PREFIX_PATH -split ';')) {
            if (-not [string]::IsNullOrWhiteSpace($entry)) { $qtCandidates.Add($entry.Trim()) }
        }
    }
    foreach ($base in @('C:\Qt', 'D:\Qt', 'E:\Qt')) {
        if (Test-Path -LiteralPath $base) {
            Get-ChildItem -LiteralPath $base -Directory -Filter '6.8*' -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending |
                ForEach-Object { Join-Path $_.FullName 'msvc2022_64' } |
                Where-Object { Test-Path -LiteralPath (Join-Path $_ 'bin\Qt6Core.dll') } |
                ForEach-Object { $qtCandidates.Add($_) }
        }
    }
    $QtRoot = $qtCandidates | Select-Object -Unique | Where-Object { Test-Path -LiteralPath (Join-Path $_ 'bin\Qt6Core.dll') } | Select-Object -First 1
}
if ([string]::IsNullOrWhiteSpace($QtRoot)) {
    throw '未找到 Qt 6.8.x 路径，请通过 -QtRoot、$env:Qt6_DIR 或 $env:CMAKE_PREFIX_PATH 指定。'
}

if ([string]::IsNullOrWhiteSpace($Dumpbin)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $vsPath = (& $vswhere -latest -version '[17.0,18.0)' -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
        if (-not [string]::IsNullOrWhiteSpace($vsPath)) {
            $msvcBase = Join-Path $vsPath 'VC\Tools\MSVC'
            if (Test-Path -LiteralPath $msvcBase -PathType Container) {
                $latestTool = Get-ChildItem -LiteralPath $msvcBase -Directory | Sort-Object Name -Descending | Select-Object -First 1
                if ($null -ne $latestTool) {
                    $candidate = Join-Path $latestTool.FullName 'bin\Hostx64\x64\dumpbin.exe'
                    if (Test-Path -LiteralPath $candidate -PathType Leaf) {
                        $Dumpbin = $candidate
                    }
                }
            }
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

$systemDependencies = @('KERNEL32.dll', 'USER32.dll', 'SHELL32.dll', 'VERSION.dll', 'ADVAPI32.dll', 'CRYPT32.dll')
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
    'plugins\iconengines\qsvgicon.dll',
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
