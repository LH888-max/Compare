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

$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$repoLeafName = Split-Path $repoRoot -Leaf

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
$compareCom = Join-Path $resolvedRuntime 'Compare.com'
if (-not (Test-Path -LiteralPath $compareCom -PathType Leaf)) {
    throw "找不到 Compare.com：$compareCom"
}
$shellExtDll = Join-Path $resolvedRuntime 'CompareShellExt.dll'
if (-not (Test-Path -LiteralPath $shellExtDll -PathType Leaf)) {
    throw "找不到 CompareShellExt.dll：$shellExtDll"
}

function Get-PeDirectDependencies([string]$BinaryPath) {
    $out = @(& $resolvedDumpbin /DEPENDENTS $BinaryPath 2>&1)
    if ($LASTEXITCODE -ne 0) {
        throw "dumpbin /DEPENDENTS 失败（$BinaryPath），退出码 $LASTEXITCODE：`n$($out -join "`n")"
    }
    $deps = @(
        foreach ($line in $out) {
            if ($line -match '^\s+([A-Za-z0-9_.-]+\.dll)\s*$') {
                $Matches[1]
            }
        }
    )
    if ($deps.Count -eq 0) {
        throw "dumpbin 未返回可审计的 DLL 直接依赖：$BinaryPath"
    }
    return $deps
}

function Assert-PeHardening([string]$BinaryPath) {
    $label = Split-Path $BinaryPath -Leaf
    $headersOut = (@(& $resolvedDumpbin /HEADERS $BinaryPath 2>&1) -join "`n")
    if ($LASTEXITCODE -ne 0) {
        throw "dumpbin /HEADERS 失败（$label），退出码 $LASTEXITCODE"
    }
    if ($headersOut -notmatch '(?i)\bControl\s+Flow\s+Guard\b') {
        throw "二进制安全加固缺失：$label 未启用 Control Flow Guard (GUARD_CF)"
    }
    if ($headersOut -notmatch '(?i)\bCET\s+compatible\b') {
        throw "二进制安全加固缺失：$label 未启用 Intel CET 兼容标志 (/CETCOMPAT)"
    }
    if ($headersOut -notmatch '(?i)\brepro\b') {
        throw "二进制可复现构建标记缺失：$label 未启用 /Brepro"
    }

    $loadCfgOut = (@(& $resolvedDumpbin /LOADCONFIG $BinaryPath 2>&1) -join "`n")
    if ($LASTEXITCODE -ne 0) {
        throw "dumpbin /LOADCONFIG 失败（$label），退出码 $LASTEXITCODE"
    }
    if ($loadCfgOut -notmatch '(?i)CF\s+Instrumented') {
        throw "二进制安全加固缺失：$label LOADCONFIG 缺少 CF Instrumented 表（请检查 /guard:cf 编译选项）"
    }
}

function Assert-NoLocalPathLeak([string]$BinaryPath) {
    $label = Split-Path $BinaryPath -Leaf
    $bytes = [System.IO.File]::ReadAllBytes($BinaryPath)
    $asciiText = [System.Text.Encoding]::Latin1.GetString($bytes)
    $utf16Text = [System.Text.Encoding]::Unicode.GetString($bytes)

    $escapedRepoLeaf = [regex]::Escape($repoLeafName)
    $escapedRepoWin = [regex]::Escape($repoRoot.Replace('/', '\'))
    $escapedRepoPosix = [regex]::Escape($repoRoot.Replace('\', '/'))
    $patterns = [System.Collections.Generic.List[hashtable]]::new()
    # Skip bare product name 'Compare' when checked out under a directory named 'Compare' (e.g. GitHub Actions D:\a\Compare\Compare),
    # while still catching full checkout roots and runner paths explicitly below.
    if ($repoLeafName -ine 'Compare') {
        $patterns.Add(@{ Name = "repo-name($repoLeafName)"; Regex = "(?i)(?:^|[^A-Za-z0-9_])$escapedRepoLeaf(?:$|[^A-Za-z0-9_])" })
    }
    $patterns.Add(@{ Name = 'repo-root-win'; Regex = "(?i)$escapedRepoWin" })
    $patterns.Add(@{ Name = 'repo-root-posix'; Regex = "(?i)$escapedRepoPosix" })
    $patterns.Add(@{ Name = 'github-runner-checkout'; Regex = '(?i)[A-Z]:[\\/]+a[\\/]+Compare[\\/]+Compare' })
    $patterns.Add(@{ Name = 'local-source-path'; Regex = '(?i)[A-Z]:[\\/]+(?:software|users|src|work|dev|repo|projects)[\\/][A-Za-z0-9_-][A-Za-z0-9_.\-\\/]{1,80}' })
    $patterns.Add(@{ Name = 'absolute-pdb-path'; Regex = '(?i)[A-Z]:[\\/][^\x00\r\n"<>|]{1,200}\.pdb' })

    foreach ($encPair in @(
        @{ Enc = 'ASCII'; Text = $asciiText },
        @{ Enc = 'UTF16LE'; Text = $utf16Text }
    )) {
        foreach ($p in $patterns) {
            $m = [regex]::Match($encPair.Text, $p.Regex)
            if ($m.Success) {
                $sample = $m.Value.Trim()
                if ($sample.Length -gt 120) { $sample = $sample.Substring(0, 120) + '...' }
                throw "检测到本机路径泄露：$label ($($encPair.Enc) / $($p.Name)) -> '$sample'"
            }
        }
    }
}

function Assert-PngFile([string]$PngPath, [string]$Label) {
    if (-not (Test-Path -LiteralPath $PngPath -PathType Leaf)) {
        throw "AppxManifest.xml 声明的 PNG 资产缺失（$Label）：$PngPath"
    }
    $bytes = [System.IO.File]::ReadAllBytes($PngPath)
    if ($bytes.Length -lt 24 -or
        $bytes[0] -ne 0x89 -or $bytes[1] -ne 0x50 -or $bytes[2] -ne 0x4E -or $bytes[3] -ne 0x47 -or
        $bytes[4] -ne 0x0D -or $bytes[5] -ne 0x0A -or $bytes[6] -ne 0x1A -or $bytes[7] -ne 0x0A) {
        throw "AppxManifest.xml 声明的资产不是有效 PNG 文件（$Label）：$PngPath"
    }
}

# 1. Compare.exe direct DLL dependencies
$dependencies = Get-PeDirectDependencies -BinaryPath $executable
$systemDependencies = @(
    'KERNEL32.dll', 'USER32.dll', 'GDI32.dll', 'SHELL32.dll', 'SHLWAPI.dll', 'VERSION.dll',
    'ADVAPI32.dll', 'CRYPT32.dll', 'bcrypt.dll', 'XmlLite.dll', 'ole32.dll', 'OLEAUT32.dll'
)
$appLocalDependencies = @($dependencies | Where-Object {
    ($_ -notin $systemDependencies) -and ($_ -notlike 'api-ms-win-crt-*.dll')
})
foreach ($dependency in $appLocalDependencies) {
    $dependencyPath = Join-Path $resolvedRuntime $dependency
    if (-not (Test-Path -LiteralPath $dependencyPath -PathType Leaf)) {
        throw "运行包缺少 Compare.exe 的 app-local 直接依赖：$dependency"
    }
}

# 2. CompareShellExt.dll & Compare.com direct DLL dependencies (must remain pure Win32, zero Qt)
$shellExtDeps = Get-PeDirectDependencies -BinaryPath $shellExtDll
foreach ($dep in $shellExtDeps) {
    if ($dep -match '(?i)^Qt\d') {
        throw "CompareShellExt.dll 违规依赖 Qt 运行库：$dep"
    }
    if (($dep -notin $systemDependencies) -and ($dep -notlike 'api-ms-win-crt-*.dll')) {
        $depPath = Join-Path $resolvedRuntime $dep
        if (-not (Test-Path -LiteralPath $depPath -PathType Leaf)) {
            throw "运行包缺少 CompareShellExt.dll 的 app-local 直接依赖：$dep"
        }
    }
}
$compareComDeps = Get-PeDirectDependencies -BinaryPath $compareCom
foreach ($dep in $compareComDeps) {
    if ($dep -match '(?i)^Qt\d') {
        throw "Compare.com 违规依赖 Qt 运行库：$dep"
    }
    if (($dep -notin $systemDependencies) -and ($dep -notlike 'api-ms-win-crt-*.dll')) {
        $depPath = Join-Path $resolvedRuntime $dep
        if (-not (Test-Path -LiteralPath $depPath -PathType Leaf)) {
            throw "运行包缺少 Compare.com 的 app-local 直接依赖：$dep"
        }
    }
}
foreach ($verTarget in @($executable, $compareCom, $shellExtDll)) {
    $vi = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($verTarget)
    if ([string]::IsNullOrWhiteSpace($vi.FileVersion)) {
        throw "缺少 PE VERSIONINFO FileVersion：$(Split-Path $verTarget -Leaf)"
    }
}

# 3. Required license, metadata, and runtime files
$requiredFiles = @(
    'LICENSE',
    'THIRD_PARTY_NOTICES.md',
    'VERSION.txt',
    'ucrtbase.dll',
    'shell_ext\AppxManifest.xml',
    'plugins\platforms\qwindows.dll',
    'plugins\styles\qmodernwindowsstyle.dll',
    'plugins\imageformats\qsvg.dll',
    'plugins\iconengines\qsvgicon.dll'
)
foreach ($relativePath in $requiredFiles) {
    $requiredPath = Join-Path $resolvedRuntime $relativePath
    if (-not (Test-Path -LiteralPath $requiredPath -PathType Leaf)) {
        throw "运行包缺少关键运行时或合规文件：$relativePath"
    }
}

$licenseText = Get-Content -LiteralPath (Join-Path $resolvedRuntime 'LICENSE') -Raw -Encoding utf8
if ($licenseText -notmatch 'GNU GENERAL PUBLIC LICENSE' -or $licenseText -notmatch 'Version 3') {
    throw '运行包根目录 LICENSE 文件内容不完整（应为完整 GPLv3 许可全文）。'
}

# 4. AppxManifest.xml PNG logo asset verification
$manifestPath = Join-Path $resolvedRuntime 'shell_ext\AppxManifest.xml'
$manifestDir = Split-Path -Parent $manifestPath
[xml]$manifestXml = Get-Content -LiteralPath $manifestPath -Raw -Encoding utf8
$ns = New-Object System.Xml.XmlNamespaceManager($manifestXml.NameTable)
$ns.AddNamespace('m', 'http://schemas.microsoft.com/appx/manifest/foundation/windows10')
$ns.AddNamespace('uap', 'http://schemas.microsoft.com/appx/manifest/uap/windows10')
$logoNode = $manifestXml.SelectSingleNode('/m:Package/m:Properties/m:Logo', $ns)
$veNode = $manifestXml.SelectSingleNode('/m:Package/m:Applications/m:Application/uap:VisualElements', $ns)
$logoSpecs = @(
    @{ Label = 'Properties/Logo'; Value = if ($logoNode) { $logoNode.InnerText.Trim() } else { '' } },
    @{ Label = 'VisualElements/Square150x150Logo'; Value = if ($veNode) { [string]$veNode.GetAttribute('Square150x150Logo') } else { '' } },
    @{ Label = 'VisualElements/Square44x44Logo'; Value = if ($veNode) { [string]$veNode.GetAttribute('Square44x44Logo') } else { '' } }
)
foreach ($spec in $logoSpecs) {
    if ([string]::IsNullOrWhiteSpace($spec.Value) -or -not $spec.Value.EndsWith('.png', [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "AppxManifest.xml 的 $($spec.Label) 必须指向合规 .png 资产，当前为 '$($spec.Value)'"
    }
    $candidatePath = Join-Path $manifestDir $spec.Value
    if (-not (Test-Path -LiteralPath $candidatePath -PathType Leaf)) {
        $candidatePath = Join-Path $resolvedRuntime $spec.Value
    }
    Assert-PngFile -PngPath $candidatePath -Label $spec.Label
}

# 5. Binary hardening (GUARD_CF + CETCOMPAT) and zero local path leak
Assert-PeHardening -BinaryPath $executable
Assert-PeHardening -BinaryPath $compareCom
Assert-PeHardening -BinaryPath $shellExtDll
Assert-NoLocalPathLeak -BinaryPath $executable
Assert-NoLocalPathLeak -BinaryPath $compareCom
Assert-NoLocalPathLeak -BinaryPath $shellExtDll

# 6. Forbidden bloated runtime artifacts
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
Write-Output "RESULT=INSTALL_AUDIT_READY; runtime=$resolvedRuntime; directDependencies=$($dependencies.Count); appLocalDependencies=$($appLocalDependencies.Count); shellExtDeps=$($shellExtDeps.Count); license=GPLv3; appxPng=OK; hardening=GUARD_CF+CETCOMPAT; pathLeak=0; files=$($files.Count); bytes=$totalBytes; qt6CoreSha256=$runtimeQtCoreHash; references=excluded"
