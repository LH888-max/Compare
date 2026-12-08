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

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'vswhere.exe was not found. Install Visual Studio 2022 Desktop development with C++.'
}

$vsPath = (& $vswhere -latest -version '[17.0,18.0)' -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
if ([string]::IsNullOrWhiteSpace($vsPath)) {
    throw 'A Visual Studio 2022 instance with x64 C++ tools was not found.'
}

$vsDevCmd = Join-Path $vsPath 'Common7\Tools\VsDevCmd.bat'
if (-not (Test-Path -LiteralPath $vsDevCmd)) {
    throw "VsDevCmd.bat was not found: $vsDevCmd"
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

$ninja = Get-Command ninja.exe -ErrorAction SilentlyContinue
if (-not $ninja) {
    $ninjaCandidates = @(
        (Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'),
        'C:\Qt\Tools\Ninja\ninja.exe',
        'D:\Qt\Tools\Ninja\ninja.exe',
        'E:\Qt\Tools\Ninja\ninja.exe'
    )
    $ninjaPath = $ninjaCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if ($ninjaPath) {
        $env:PATH = (Split-Path $ninjaPath -Parent) + ';' + $env:PATH
    }
}

$qtPrefixes = New-Object System.Collections.Generic.List[string]
if ($env:CMAKE_PREFIX_PATH) {
    foreach ($entry in ($env:CMAKE_PREFIX_PATH -split ';')) {
        if (-not [string]::IsNullOrWhiteSpace($entry)) {
            $qtPrefixes.Add($entry.Trim())
        }
    }
}
foreach ($base in @('C:\Qt', 'D:\Qt', 'E:\Qt')) {
    if (Test-Path -LiteralPath $base) {
        Get-ChildItem -LiteralPath $base -Directory -Filter '6.8*' -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending |
            ForEach-Object { Join-Path $_.FullName 'msvc2022_64' } |
            Where-Object { Test-Path -LiteralPath (Join-Path $_ 'lib\cmake\Qt6\Qt6Config.cmake') } |
            ForEach-Object { $qtPrefixes.Add($_) }
    }
}
$qtPrefix = $qtPrefixes |
    Select-Object -Unique |
    Where-Object { Test-Path -LiteralPath (Join-Path $_ 'lib\cmake\Qt6\Qt6Config.cmake') } |
    Select-Object -First 1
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
                $headerDependencies = & ninja.exe -C $buildDir -t deps 'CMakeFiles/bfc_ui_text.dir/ui/text/textcomparedialog.cpp.obj'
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
            & cmake.exe --build $buildDir --target all_qmllint
            if ($LASTEXITCODE -ne 0) {
                throw "QML lint 失败，退出码 $LASTEXITCODE"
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
