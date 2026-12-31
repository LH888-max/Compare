#Requires -Version 7.0
<#
.SYNOPSIS
    One-stop local host accelerator configurator for Compare (generates .toolchain.local.json, checks/installs VS English pack for sccache, configures Defender exclusions for rebuildable build dirs).
.EXAMPLE
    pwsh -NoProfile -File Source/tools/setup_fast_host.ps1 -WriteLocalConfig
    pwsh -NoProfile -File Source/tools/setup_fast_host.ps1 -WriteLocalConfig -InstallVsEnglishPack -ConfigureDefenderExclusions
#>
[CmdletBinding()]
param(
    [switch]$WriteLocalConfig,
    [switch]$InstallVsEnglishPack,
    [switch]$InstallLldLink,
    [switch]$ConfigureUserEnv,
    [switch]$ConfigureDefenderExclusions,
    [string]$SccacheDir = '',
    [string]$SccacheSize = '24G',
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'toolchain_env.psm1') -Force

$sourceDir = Split-Path $PSScriptRoot -Parent
$repoRoot = Split-Path $sourceDir -Parent
$localConfigPath = Join-Path $PSScriptRoot '.toolchain.local.json'

if (-not $WriteLocalConfig -and -not $InstallVsEnglishPack -and -not $InstallLldLink -and -not $ConfigureUserEnv -and -not $ConfigureDefenderExclusions) {
    $WriteLocalConfig = $true
}

$tc = Get-BfcToolchainEnv
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator
)
$hasEnPack = $false
if ($tc.MsvcBinDir) {
    $hasEnPack = Test-Path -LiteralPath (Join-Path $tc.MsvcBinDir '1033\clui.dll') -PathType Leaf
}
$lldPath = Resolve-BfcLlvmTool -ToolName 'lld-link.exe' -VsPath $tc.VsPath

Write-Output "=== Host Toolchain & Hardware Audit ==="
Write-Output ("CPU_THREADS={0}" -f [Environment]::ProcessorCount)
Write-Output ("VS_PATH={0}" -f $tc.VsPath)
Write-Output ("MSVC_BIN={0}" -f $tc.MsvcBinDir)
Write-Output ("MSVC_EN_1033={0}" -f $hasEnPack)
Write-Output ("LLD_LINK={0}" -f $(if ($lldPath) { $lldPath } else { 'NOT_INSTALLED' }))
Write-Output ("QT_PREFIX={0}" -f $tc.QtPrefix)
Write-Output ("CMAKE={0}" -f $tc.Cmake)
Write-Output ("NINJA={0}" -f $tc.Ninja)
Write-Output ("SCCACHE={0}" -f $tc.Sccache)
Write-Output ("ISCC={0}" -f $tc.Iscc)

$existingCorpusRoot = ''
if (Test-Path -LiteralPath $localConfigPath -PathType Leaf) {
    try {
        $prevCfg = Get-Content -LiteralPath $localConfigPath -Raw | ConvertFrom-Json
        if ($prevCfg.corpusRoot -and -not [string]::IsNullOrWhiteSpace([string]$prevCfg.corpusRoot)) {
            $existingCorpusRoot = [string]$prevCfg.corpusRoot
        }
    } catch { }
}
if (-not $existingCorpusRoot -and -not [string]::IsNullOrWhiteSpace($env:BFC_CORPUS_ROOT)) {
    $existingCorpusRoot = $env:BFC_CORPUS_ROOT
}
if (-not $existingCorpusRoot) {
    $defaultCorpusDir = Join-Path $repoRoot '_real_samples\13_stress_corpus'
    if (Test-Path -LiteralPath $defaultCorpusDir -PathType Container) {
        $existingCorpusRoot = $defaultCorpusDir
    }
}

if ($WriteLocalConfig) {
    $cfgObj = [ordered]@{
        vsPath   = $tc.VsPath
        qtPrefix = $tc.QtPrefix
        cmake    = $tc.Cmake
        ninja    = $tc.Ninja
        iscc     = $tc.Iscc
        sccache  = $tc.Sccache
    }
    if ($existingCorpusRoot) {
        $cfgObj.corpusRoot = $existingCorpusRoot
    }
    $llvmBin = Resolve-BfcLlvmTool -ToolName 'lld-link.exe' -VsPath $tc.VsPath
    if ($llvmBin) {
        $cfgObj.llvmBin = Split-Path $llvmBin -Parent
    }
    if ($DryRun) {
        Write-Output "[DryRun] WOULD_WRITE: $localConfigPath"
        Write-Output ($cfgObj | ConvertTo-Json -Depth 3)
    } else {
        $cfgObj | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath $localConfigPath -Encoding utf8
        Write-Output "WROTE_LOCAL_CONFIG=$localConfigPath"
    }
}

if ($InstallVsEnglishPack) {
    if ($hasEnPack) {
        Write-Output "VS_ENGLISH_PACK=ALREADY_INSTALLED (sccache unlocked via VSLANG=1033)"
    } elseif (-not $tc.VsPath) {
        throw '未找到 Visual Studio 2022 安装目录，无法安装英语语言包。'
    } else {
        $vsInstaller = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vs_installer.exe'
        if (-not (Test-Path -LiteralPath $vsInstaller -PathType Leaf)) {
            throw "未找到 vs_installer.exe：$vsInstaller"
        }
        $instArgs = @('modify', '--installPath', "`"$($tc.VsPath)`"", '--addProductLang', 'en-US', '--passive', '--norestart')
        if ($DryRun) {
            Write-Output ("[DryRun] WOULD_RUN: `"$vsInstaller`" " + ($instArgs -join ' '))
        } else {
            Write-Output "正在调用 Visual Studio Installer 加装英语语言包（en-US，约 50 MB）以解锁 sccache..."
            $startParams = @{
                FilePath     = $vsInstaller
                ArgumentList = $instArgs
                Wait         = $true
                PassThru     = $true
            }
            if (-not $isAdmin) {
                Write-Output "vs_installer.exe --passive 需要管理员权限，即将弹出 UAC 确认框..."
                $startParams.Verb = 'RunAs'
            }
            $p = Start-Process @startParams
            if ($p.ExitCode -ne 0 -and $p.ExitCode -ne 3010) {
                throw "vs_installer.exe 退出码异常：$($p.ExitCode)"
            }
            $hasEnPack = Test-Path -LiteralPath (Join-Path $tc.MsvcBinDir '1033\clui.dll') -PathType Leaf
            Write-Output ("VS_ENGLISH_PACK_POST_CHECK={0}" -f $hasEnPack)
        }
    }
}

if ($InstallLldLink) {
    if ($lldPath) {
        Write-Output "LLD_LINK=ALREADY_INSTALLED ($lldPath)"
    } elseif (-not $tc.VsPath) {
        throw '未找到 Visual Studio 2022 安装目录，无法安装 LLVM/lld-link 组件。'
    } else {
        $vsInstaller = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vs_installer.exe'
        if (-not (Test-Path -LiteralPath $vsInstaller -PathType Leaf)) {
            throw "未找到 vs_installer.exe：$vsInstaller"
        }
        $instArgs = @('modify', '--installPath', "`"$($tc.VsPath)`"", '--add', 'Microsoft.VisualStudio.Component.VC.Llvm.Clang', '--passive', '--norestart')
        if ($DryRun) {
            Write-Output ("[DryRun] WOULD_RUN: `"$vsInstaller`" " + ($instArgs -join ' '))
        } else {
            Write-Output "正在调用 Visual Studio Installer 安装 C++ Clang/lld-link 组件..."
            $startParams = @{
                FilePath     = $vsInstaller
                ArgumentList = $instArgs
                Wait         = $true
                PassThru     = $true
            }
            if (-not $isAdmin) {
                Write-Output "vs_installer.exe --passive 需要管理员权限，即将弹出 UAC 确认框..."
                $startParams.Verb = 'RunAs'
            }
            $p = Start-Process @startParams
            if ($p.ExitCode -ne 0 -and $p.ExitCode -ne 3010) {
                throw "vs_installer.exe 退出码异常：$($p.ExitCode)"
            }
            $lldPath = Resolve-BfcLlvmTool -ToolName 'lld-link.exe' -VsPath $tc.VsPath
            Write-Output ("LLD_LINK_POST_CHECK={0}" -f $(if ($lldPath) { $lldPath } else { 'NOT_FOUND' }))
        }
    }
}

if ($ConfigureUserEnv) {
    $resolvedCacheDir = if (-not [string]::IsNullOrWhiteSpace($SccacheDir)) {
        $SccacheDir
    } elseif (-not [string]::IsNullOrWhiteSpace($env:SCCACHE_DIR)) {
        $env:SCCACHE_DIR
    } else {
        Join-Path (Split-Path $repoRoot -Parent) '.sccache'
    }
    if ($DryRun) {
        Write-Output "[DryRun] WOULD_SET_USER_ENV: SCCACHE_DIR=$resolvedCacheDir; SCCACHE_CACHE_SIZE=$SccacheSize; VSLANG=1033"
    } else {
        New-Item -ItemType Directory -Path $resolvedCacheDir -Force | Out-Null
        [Environment]::SetEnvironmentVariable('SCCACHE_DIR', $resolvedCacheDir, 'User')
        [Environment]::SetEnvironmentVariable('SCCACHE_CACHE_SIZE', $SccacheSize, 'User')
        [Environment]::SetEnvironmentVariable('VSLANG', '1033', 'User')
        $env:SCCACHE_DIR = $resolvedCacheDir
        $env:SCCACHE_CACHE_SIZE = $SccacheSize
        $env:VSLANG = '1033'
        if ($tc.Sccache -and (Test-Path -LiteralPath $tc.Sccache -PathType Leaf)) {
            & $tc.Sccache --stop-server 2>$null | Out-Null
            & $tc.Sccache --start-server | Out-Null
        }
        Write-Output ("USER_ENV_CONFIGURED: SCCACHE_DIR={0}; SCCACHE_CACHE_SIZE={1}; VSLANG=1033" -f $resolvedCacheDir, $SccacheSize)
    }
}

if ($ConfigureDefenderExclusions) {
    $userSccacheDir = [Environment]::GetEnvironmentVariable('SCCACHE_DIR', 'User')
    $cacheDir = if (-not [string]::IsNullOrWhiteSpace($SccacheDir)) {
        $SccacheDir
    } elseif (-not [string]::IsNullOrWhiteSpace($env:SCCACHE_DIR)) {
        $env:SCCACHE_DIR
    } elseif (-not [string]::IsNullOrWhiteSpace($userSccacheDir)) {
        $userSccacheDir
    } else {
        Join-Path $env:LOCALAPPDATA 'Mozilla\sccache\cache'
    }
    $exclusions = [System.Collections.Generic.List[string]]::new()
    $exclusions.Add((Join-Path $repoRoot '_build'))
    $exclusions.Add((Join-Path $repoRoot '_install'))
    $exclusions.Add($cacheDir)
    $realSamplesDir = Join-Path $repoRoot '_real_samples'
    if (Test-Path -LiteralPath $realSamplesDir -PathType Container) {
        $exclusions.Add($realSamplesDir)
    }
    if ($existingCorpusRoot -and (Test-Path -LiteralPath $existingCorpusRoot -PathType Container)) {
        $exclusions.Add($existingCorpusRoot)
    }
    $exclusions = @($exclusions | Select-Object -Unique)

    if ($DryRun) {
        foreach ($ex in $exclusions) {
            Write-Output "[DryRun] WOULD_ADD_DEFENDER_EXCLUSION: $ex"
        }
    } else {
        if ($isAdmin) {
            foreach ($ex in $exclusions) {
                Add-MpPreference -ExclusionPath $ex
                Write-Output "DEFENDER_EXCLUDED=$ex"
            }
        } else {
            $argList = ($exclusions | ForEach-Object { "'$_'" }) -join ','
            $elevCmd = "Add-MpPreference -ExclusionPath @($argList)"
            Write-Output "需要管理员权限添加 Defender 排除目录，即将弹出 UAC 确认框..."
            $p = Start-Process -FilePath 'pwsh' -Verb RunAs -ArgumentList @('-NoProfile', '-Command', $elevCmd) -Wait -PassThru
            if ($p.ExitCode -ne 0) {
                throw "提权配置 Defender 排除目录失败，退出码 $($p.ExitCode)"
            }
            foreach ($ex in $exclusions) {
                Write-Output "DEFENDER_EXCLUDED=$ex"
            }
        }
    }
}

if (-not $hasEnPack) {
    Write-Output "TIP: 运行 `pwsh -NoProfile -File Source/tools/setup_fast_host.ps1 -InstallVsEnglishPack` 加装 VS 英语语言包后，将自动解锁 sccache 跨目录秒级缓存。"
}
if (-not $lldPath) {
    Write-Output "TIP_LLD: 运行 `pwsh -NoProfile -File Source/tools/setup_fast_host.ps1 -InstallLldLink -WriteLocalConfig` 安装 lld-link，可让 dev.ps1 链接提速 3-5x。"
}
Write-Output ("TIP_SCCACHE_ENV: 推荐配置 SCCACHE_CACHE_SIZE={0}（可用 -ConfigureUserEnv 一键写入用户环境变量）。" -f $SccacheSize)
Write-Output "RESULT=SETUP_FAST_HOST_OK"
exit 0
