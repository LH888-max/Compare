#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('Toolchain', 'Configure', 'Build', 'Test', 'QmlLint', 'Install')]
    [string]$Phase,
    [switch]$CleanFirst,
    [string[]]$Targets = @(),
    [string]$TestRegex = ''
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
$originalPsModulePath = $env:PSModulePath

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

$vsDevCmd = Resolve-BfcVsDevCmd -VsPath $vsPath
if (-not $vsDevCmd) {
    throw "VsDevCmd.bat was not found under $vsPath"
}

$environmentCommand = '"' + $vsDevCmd + '" -arch=x64 -host_arch=x64 >nul && set'
$environmentLines = & $env:ComSpec /d /s /c $environmentCommand
if ($LASTEXITCODE -ne 0) {
    throw "VsDevCmd.bat failed with exit code $LASTEXITCODE"
}
foreach ($line in $environmentLines) {
    $separator = $line.IndexOf('=')
    if ($separator -gt 0) {
        $name = $line.Substring(0, $separator)
        $value = $line.Substring($separator + 1)
        if ($name -ieq 'Path' -and $value -notmatch '\\VC\\Tools\\MSVC\\') {
            continue
        }
        Set-Item -LiteralPath ("Env:" + $name) -Value $value
    }
}
$env:PSModulePath = $originalPsModulePath

# Keep /showIncludes output stable for CMake's Ninja dependency scanner.
$env:VSLANG = '1033'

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
            & cmake.exe --preset v3-msvc2022-release
            if ($LASTEXITCODE -ne 0) {
                throw "CMake 配置失败，退出码 $LASTEXITCODE"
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
            & cmake.exe @buildArgs
            if ($LASTEXITCODE -ne 0) {
                throw "CMake 构建失败，退出码 $LASTEXITCODE"
            }
            if ($resolvedTargets.Count -eq 0) {
                $headerDependencies = & ninja.exe -C $buildDir -t deps 'CMakeFiles/bfc_ui_text.dir/ui/text/textcomparepage.cpp.obj'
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
            & ctest.exe @testArgs
            if ($LASTEXITCODE -ne 0) {
                throw "CTest 失败，退出码 $LASTEXITCODE"
            }
        }
        'QmlLint' {
            $qmlFiles = @(Get-ChildItem -LiteralPath (Join-Path $sourceDir 'compare_app') -Filter '*.qml' -File -ErrorAction SilentlyContinue)
            if ($qmlFiles.Count -eq 0) {
                Write-Output 'QMLLINT_SKIPPED_NO_QML_FILES'
            } else {
                & cmake.exe --build $buildDir --target all_qmllint
                if ($LASTEXITCODE -ne 0) {
                    throw "QML lint 失败，退出码 $LASTEXITCODE"
                }
            }
        }
        'Install' {
            & cmake.exe --install $buildDir
            if ($LASTEXITCODE -ne 0) {
                throw "CMake 安装失败，退出码 $LASTEXITCODE"
            }
        }
    }
} finally {
    Pop-Location
}

Write-Output "RESULT=$($Phase.ToUpperInvariant())_READY; build=$buildDir; install=$installDir"
