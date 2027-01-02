#Requires -Version 7.0
<#
.SYNOPSIS
    Single-source zero-hardcode toolchain environment resolver for Compare (Qt 6.8..6.x, VS2022, MSVC, LLVM, CMake, Ninja, Inno Setup, sccache).
    Resolution order: explicit parameter -> environment variables -> Source/tools/.toolchain.local.json -> dynamic discovery.
#>

$script:ToolchainLocalConfigPath = Join-Path $PSScriptRoot '.toolchain.local.json'
$script:CachedLocalConfig = $null
$script:LocalConfigLoaded = $false

function Get-BfcLocalToolchainConfig {
    if (-not $script:LocalConfigLoaded) {
        $script:LocalConfigLoaded = $true
        if (Test-Path -LiteralPath $script:ToolchainLocalConfigPath -PathType Leaf) {
            try {
                $script:CachedLocalConfig = Get-Content -LiteralPath $script:ToolchainLocalConfigPath -Raw -Encoding utf8 | ConvertFrom-Json
            } catch {
                Write-Warning "Failed to parse local toolchain config $($script:ToolchainLocalConfigPath): $($_.Exception.Message)"
                $script:CachedLocalConfig = $null
            }
        }
    }
    return $script:CachedLocalConfig
}

function Get-BfcFixedDriveRoots {
    $roots = [System.Collections.Generic.List[string]]::new()
    try {
        foreach ($drv in [System.IO.DriveInfo]::GetDrives()) {
            if ($drv.DriveType -eq [System.IO.DriveType]::Fixed -and $drv.IsReady) {
                $roots.Add($drv.RootDirectory.FullName)
            }
        }
    } catch {
        # Fallback if DriveInfo enumeration is restricted
        if ($env:SystemDrive) { $roots.Add("$($env:SystemDrive)\") }
    }
    return @($roots)
}

function Get-BfcQtBaseDirs {
    $bases = [System.Collections.Generic.List[string]]::new()
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_QT_BASE)) {
        $bases.Add($env:BFC_QT_BASE.Trim())
    }
    if (-not [string]::IsNullOrWhiteSpace($env:USERPROFILE)) {
        $userQt = Join-Path $env:USERPROFILE 'Qt'
        if (Test-Path -LiteralPath $userQt -PathType Container) { $bases.Add($userQt) }
    }
    foreach ($root in (Get-BfcFixedDriveRoots)) {
        $cand = Join-Path $root 'Qt'
        if (Test-Path -LiteralPath $cand -PathType Container) {
            $bases.Add($cand)
        }
    }
    return @($bases | Select-Object -Unique)
}

function Test-BfcQtPrefixVersion {
    param([string]$Prefix)
    if ([string]::IsNullOrWhiteSpace($Prefix)) { return $false }
    $cmakeCfg = Join-Path $Prefix 'lib\cmake\Qt6\Qt6Config.cmake'
    $qtCore = Join-Path $Prefix 'bin\Qt6Core.dll'
    if (-not (Test-Path -LiteralPath $cmakeCfg -PathType Leaf) -and
        -not (Test-Path -LiteralPath $qtCore -PathType Leaf)) {
        return $false
    }
    $qmake = Join-Path $Prefix 'bin\qmake.exe'
    if (Test-Path -LiteralPath $qmake -PathType Leaf) {
        try {
            $verText = (& $qmake -query QT_VERSION 2>$null | Select-Object -First 1)
            if ($verText -match '^\d+\.\d+\.\d+$') {
                $ver = [version]$verText
                return ($ver -ge [version]'6.8.0' -and $ver -lt [version]'7.0.0')
            }
        } catch {
            return $false
        }
    }
    return $true
}

function Normalize-BfcQtPrefixCandidate {
    param([string]$PathValue)
    if ([string]::IsNullOrWhiteSpace($PathValue)) { return $null }
    $p = $PathValue.Trim().Trim('"')
    if (Test-Path -LiteralPath (Join-Path $p 'lib\cmake\Qt6\Qt6Config.cmake') -PathType Leaf) {
        return (Resolve-Path -LiteralPath $p).Path
    }
    if (Test-Path -LiteralPath (Join-Path $p 'Qt6Config.cmake') -PathType Leaf) {
        $root = Join-Path $p '..\..\..'
        if (Test-Path -LiteralPath $root -PathType Container) {
            return (Resolve-Path -LiteralPath $root).Path
        }
    }
    if (Test-Path -LiteralPath (Join-Path $p 'bin\Qt6Core.dll') -PathType Leaf) {
        return (Resolve-Path -LiteralPath $p).Path
    }
    if (Test-Path -LiteralPath (Join-Path $p 'Qt6Core.dll') -PathType Leaf) {
        $parent = Split-Path $p -Parent
        if (Test-Path -LiteralPath (Join-Path $parent 'lib\cmake\Qt6\Qt6Config.cmake') -PathType Leaf) {
            return (Resolve-Path -LiteralPath $parent).Path
        }
    }
    return $null
}

function Resolve-BfcQtPrefix {
    param(
        [string]$Requested = '',
        [switch]$RequireCmakeConfig
    )

    $candidates = [System.Collections.Generic.List[string]]::new()
    if (-not [string]::IsNullOrWhiteSpace($Requested)) { $candidates.Add($Requested) }
    foreach ($envVal in @($env:BFC_QT_PREFIX, $env:QT_ROOT_DIR, $env:Qt6_DIR)) {
        if (-not [string]::IsNullOrWhiteSpace($envVal)) { $candidates.Add($envVal) }
    }
    if (-not [string]::IsNullOrWhiteSpace($env:CMAKE_PREFIX_PATH)) {
        foreach ($entry in ($env:CMAKE_PREFIX_PATH -split ';')) {
            if (-not [string]::IsNullOrWhiteSpace($entry)) { $candidates.Add($entry) }
        }
    }
    $localCfg = Get-BfcLocalToolchainConfig
    if ($localCfg -and $localCfg.PSObject.Properties['qtPrefix'] -and -not [string]::IsNullOrWhiteSpace($localCfg.qtPrefix)) {
        $candidates.Add($localCfg.qtPrefix)
    }

    foreach ($tool in @('qtpaths6.exe', 'qmake6.exe', 'qmake.exe', 'windeployqt.exe')) {
        $cmd = Get-Command $tool -ErrorAction SilentlyContinue
        if ($cmd -and -not [string]::IsNullOrWhiteSpace($cmd.Source)) {
            $candidates.Add((Split-Path (Split-Path $cmd.Source -Parent) -Parent))
        }
    }

    foreach ($base in (Get-BfcQtBaseDirs)) {
        $verDirs = @(Get-ChildItem -LiteralPath $base -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^6\.([89]|[1-9]\d+)\.\d+$' } |
            Sort-Object { [version]$_.Name } -Descending)
        foreach ($vd in $verDirs) {
            foreach ($kit in @('msvc2022_64', 'msvc2019_64')) {
                $kitDir = Join-Path $vd.FullName $kit
                if (Test-Path -LiteralPath $kitDir -PathType Container) {
                    $candidates.Add($kitDir)
                }
            }
        }
    }

    $seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($raw in $candidates) {
        $norm = Normalize-BfcQtPrefixCandidate $raw
        if (-not $norm -or -not $seen.Add($norm)) { continue }
        if ($RequireCmakeConfig -and -not (Test-Path -LiteralPath (Join-Path $norm 'lib\cmake\Qt6\Qt6Config.cmake') -PathType Leaf)) {
            continue
        }
        if (Test-BfcQtPrefixVersion $norm) {
            return $norm
        }
    }
    return $null
}

function Resolve-BfcQtBin {
    param([string]$Requested = '')
    if (-not [string]::IsNullOrWhiteSpace($Requested)) {
        if (Test-Path -LiteralPath (Join-Path $Requested 'Qt6Core.dll') -PathType Leaf) {
            return (Resolve-Path -LiteralPath $Requested).Path
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_QT_BIN) -and
        (Test-Path -LiteralPath (Join-Path $env:BFC_QT_BIN 'Qt6Core.dll') -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $env:BFC_QT_BIN).Path
    }
    $prefix = Resolve-BfcQtPrefix -Requested $Requested
    if ($prefix) {
        $binDir = Join-Path $prefix 'bin'
        if (Test-Path -LiteralPath (Join-Path $binDir 'Qt6Core.dll') -PathType Leaf) {
            return $binDir
        }
    }
    return $null
}

function Resolve-BfcQtTool {
    param(
        [Parameter(Mandatory = $true)]
        [string]$ToolName,
        [string]$QtPrefix = ''
    )
    $qtBin = Resolve-BfcQtBin -Requested $QtPrefix
    if ($qtBin) {
        $cand = Join-Path $qtBin $ToolName
        if (Test-Path -LiteralPath $cand -PathType Leaf) {
            return $cand
        }
    }
    $cmd = Get-Command $ToolName -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    return $null
}

function Resolve-BfcVsInstallation {
    param([string]$Requested = '')

    if (-not [string]::IsNullOrWhiteSpace($Requested) -and (Test-Path -LiteralPath $Requested -PathType Container)) {
        return (Resolve-Path -LiteralPath $Requested).Path
    }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_VS_PATH) -and (Test-Path -LiteralPath $env:BFC_VS_PATH -PathType Container)) {
        return (Resolve-Path -LiteralPath $env:BFC_VS_PATH).Path
    }
    $localCfg = Get-BfcLocalToolchainConfig
    if ($localCfg -and $localCfg.PSObject.Properties['vsPath'] -and
        -not [string]::IsNullOrWhiteSpace($localCfg.vsPath) -and
        (Test-Path -LiteralPath $localCfg.vsPath -PathType Container)) {
        return (Resolve-Path -LiteralPath $localCfg.vsPath).Path
    }

    $pf86 = ${env:ProgramFiles(x86)}
    if ([string]::IsNullOrWhiteSpace($pf86)) { $pf86 = $env:ProgramFiles }
    $vswhere = Join-Path $pf86 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $vsPath = (& $vswhere -latest -version '[17.0,18.0)' -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null | Select-Object -First 1)
        if (-not [string]::IsNullOrWhiteSpace($vsPath) -and (Test-Path -LiteralPath $vsPath -PathType Container)) {
            return $vsPath.Trim()
        }
        $vsAny = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null | Select-Object -First 1)
        if (-not [string]::IsNullOrWhiteSpace($vsAny) -and (Test-Path -LiteralPath $vsAny -PathType Container)) {
            return $vsAny.Trim()
        }
    }
    return $null
}

function Resolve-BfcMsvcBinDir {
    param([string]$VsPath = '')
    $vs = if (-not [string]::IsNullOrWhiteSpace($VsPath)) { $VsPath } else { Resolve-BfcVsInstallation }
    if (-not $vs) { return $null }
    $msvcBase = Join-Path $vs 'VC\Tools\MSVC'
    if (-not (Test-Path -LiteralPath $msvcBase -PathType Container)) { return $null }
    $dir = Get-ChildItem -LiteralPath $msvcBase -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending |
        ForEach-Object { Join-Path $_.FullName 'bin\Hostx64\x64' } |
        Where-Object { Test-Path -LiteralPath (Join-Path $_ 'cl.exe') -PathType Leaf } |
        Select-Object -First 1
    return $dir
}

function Resolve-BfcVcvars64 {
    param([string]$VsPath = '')
    $vs = if (-not [string]::IsNullOrWhiteSpace($VsPath)) { $VsPath } else { Resolve-BfcVsInstallation }
    if (-not $vs) { return $null }
    $cand = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    if (Test-Path -LiteralPath $cand -PathType Leaf) { return $cand }
    return $null
}

function Resolve-BfcVsDevCmd {
    param([string]$VsPath = '')
    $vs = if (-not [string]::IsNullOrWhiteSpace($VsPath)) { $VsPath } else { Resolve-BfcVsInstallation }
    if (-not $vs) { return $null }
    $cand = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
    if (Test-Path -LiteralPath $cand -PathType Leaf) { return $cand }
    return $null
}

function Resolve-BfcLlvmTool {
    param(
        [Parameter(Mandatory = $true)]
        [string]$ToolName,
        [string]$VsPath = ''
    )
    $localCfg = Get-BfcLocalToolchainConfig
    if ($localCfg -and $localCfg.PSObject.Properties['llvmBin'] -and -not [string]::IsNullOrWhiteSpace($localCfg.llvmBin)) {
        $cand = Join-Path $localCfg.llvmBin $ToolName
        if (Test-Path -LiteralPath $cand -PathType Leaf) { return $cand }
    }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_LLVM_BIN)) {
        $cand = Join-Path $env:BFC_LLVM_BIN $ToolName
        if (Test-Path -LiteralPath $cand -PathType Leaf) { return $cand }
    }
    $cmd = Get-Command $ToolName -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $vs = if (-not [string]::IsNullOrWhiteSpace($VsPath)) { $VsPath } else { Resolve-BfcVsInstallation }
    if ($vs) {
        $vsLlvm = Join-Path $vs "VC\Tools\Llvm\x64\bin\$ToolName"
        if (Test-Path -LiteralPath $vsLlvm -PathType Leaf) { return $vsLlvm }
    }
    if (-not [string]::IsNullOrWhiteSpace($env:ProgramFiles)) {
        $sysLlvm = Join-Path $env:ProgramFiles "LLVM\bin\$ToolName"
        if (Test-Path -LiteralPath $sysLlvm -PathType Leaf) { return $sysLlvm }
    }
    return $null
}

function Resolve-BfcCmake {
    param([string]$Requested = '', [string]$VsPath = '')
    if (-not [string]::IsNullOrWhiteSpace($Requested) -and (Test-Path -LiteralPath $Requested -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $Requested).Path
    }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_CMAKE) -and (Test-Path -LiteralPath $env:BFC_CMAKE -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $env:BFC_CMAKE).Path
    }
    $localCfg = Get-BfcLocalToolchainConfig
    if ($localCfg -and $localCfg.PSObject.Properties['cmake'] -and
        -not [string]::IsNullOrWhiteSpace($localCfg.cmake) -and
        (Test-Path -LiteralPath $localCfg.cmake -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $localCfg.cmake).Path
    }
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $vs = if (-not [string]::IsNullOrWhiteSpace($VsPath)) { $VsPath } else { Resolve-BfcVsInstallation }
    if ($vs) {
        $vsCmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
        if (Test-Path -LiteralPath $vsCmake -PathType Leaf) { return $vsCmake }
    }
    foreach ($pf in @($env:ProgramFiles, ${env:ProgramFiles(x86)})) {
        if (-not [string]::IsNullOrWhiteSpace($pf)) {
            $cand = Join-Path $pf 'CMake\bin\cmake.exe'
            if (Test-Path -LiteralPath $cand -PathType Leaf) { return $cand }
        }
    }
    foreach ($base in (Get-BfcQtBaseDirs)) {
        $qtCmake = Join-Path $base 'Tools\CMake_64\bin\cmake.exe'
        if (Test-Path -LiteralPath $qtCmake -PathType Leaf) { return $qtCmake }
    }
    return $null
}

function Resolve-BfcNinja {
    param([string]$Requested = '', [string]$VsPath = '')
    if (-not [string]::IsNullOrWhiteSpace($Requested) -and (Test-Path -LiteralPath $Requested -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $Requested).Path
    }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_NINJA) -and (Test-Path -LiteralPath $env:BFC_NINJA -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $env:BFC_NINJA).Path
    }
    $localCfg = Get-BfcLocalToolchainConfig
    if ($localCfg -and $localCfg.PSObject.Properties['ninja'] -and
        -not [string]::IsNullOrWhiteSpace($localCfg.ninja) -and
        (Test-Path -LiteralPath $localCfg.ninja -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $localCfg.ninja).Path
    }
    $cmd = Get-Command ninja.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $vs = if (-not [string]::IsNullOrWhiteSpace($VsPath)) { $VsPath } else { Resolve-BfcVsInstallation }
    if ($vs) {
        $vsNinja = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
        if (Test-Path -LiteralPath $vsNinja -PathType Leaf) { return $vsNinja }
    }
    foreach ($base in (Get-BfcQtBaseDirs)) {
        $qtNinja = Join-Path $base 'Tools\Ninja\ninja.exe'
        if (Test-Path -LiteralPath $qtNinja -PathType Leaf) { return $qtNinja }
    }
    if (-not [string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
        $wingetNinja = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Links\ninja.exe'
        if (Test-Path -LiteralPath $wingetNinja -PathType Leaf) { return $wingetNinja }
    }
    return $null
}

function Resolve-BfcIscc {
    param([string]$Requested = '')
    if (-not [string]::IsNullOrWhiteSpace($Requested) -and (Test-Path -LiteralPath $Requested -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $Requested).Path
    }
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_ISCC) -and (Test-Path -LiteralPath $env:BFC_ISCC -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $env:BFC_ISCC).Path
    }
    $localCfg = Get-BfcLocalToolchainConfig
    if ($localCfg -and $localCfg.PSObject.Properties['iscc'] -and
        -not [string]::IsNullOrWhiteSpace($localCfg.iscc) -and
        (Test-Path -LiteralPath $localCfg.iscc -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $localCfg.iscc).Path
    }
    $cmd = Get-Command 'ISCC.exe' -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $candidates = [System.Collections.Generic.List[string]]::new()
    if (-not [string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
        $candidates.Add((Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'))
    }
    foreach ($pf in @(${env:ProgramFiles(x86)}, $env:ProgramFiles)) {
        if (-not [string]::IsNullOrWhiteSpace($pf)) {
            $candidates.Add((Join-Path $pf 'Inno Setup 6\ISCC.exe'))
        }
    }
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c -PathType Leaf) { return $c }
    }
    return $null
}

function Resolve-BfcSccache {
    if (-not [string]::IsNullOrWhiteSpace($env:BFC_SCCACHE) -and (Test-Path -LiteralPath $env:BFC_SCCACHE -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $env:BFC_SCCACHE).Path
    }
    $localCfg = Get-BfcLocalToolchainConfig
    if ($localCfg -and $localCfg.PSObject.Properties['sccache'] -and
        -not [string]::IsNullOrWhiteSpace($localCfg.sccache) -and
        (Test-Path -LiteralPath $localCfg.sccache -PathType Leaf)) {
        return (Resolve-Path -LiteralPath $localCfg.sccache).Path
    }
    $cmd = Get-Command sccache.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    if (-not [string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
        $link = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Links\sccache.exe'
        if (Test-Path -LiteralPath $link -PathType Leaf) { return $link }
        $pkgRoot = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
        if (Test-Path -LiteralPath $pkgRoot -PathType Container) {
            $found = Get-ChildItem -LiteralPath $pkgRoot -Recurse -Filter 'sccache.exe' -File -ErrorAction SilentlyContinue |
                Select-Object -First 1
            if ($found) { return $found.FullName }
        }
    }
    return $null
}

function Get-BfcToolchainEnv {
    param(
        [string]$QtPrefix = '',
        [string]$VsPath = ''
    )
    $vs = Resolve-BfcVsInstallation -Requested $VsPath
    $qt = Resolve-BfcQtPrefix -Requested $QtPrefix -RequireCmakeConfig
    $cmake = Resolve-BfcCmake -VsPath $vs
    $ninja = Resolve-BfcNinja -VsPath $vs
    $msvcBin = Resolve-BfcMsvcBinDir -VsPath $vs
    $sccache = Resolve-BfcSccache

    return [pscustomobject]@{
        VsPath      = $vs
        Vcvars64    = Resolve-BfcVcvars64 -VsPath $vs
        VsDevCmd    = Resolve-BfcVsDevCmd -VsPath $vs
        MsvcBinDir  = $msvcBin
        QtPrefix    = $qt
        QtBinDir    = if ($qt) { Join-Path $qt 'bin' } else { $null }
        Cmake       = $cmake
        CmakeBinDir = if ($cmake) { Split-Path $cmake -Parent } else { $null }
        Ninja       = $ninja
        NinjaBinDir = if ($ninja) { Split-Path $ninja -Parent } else { $null }
        Sccache     = $sccache
        Iscc        = Resolve-BfcIscc
    }
}

function Sync-BfcUserSccacheEnv {
    if ([string]::IsNullOrWhiteSpace($env:SCCACHE_DIR)) {
        $uDir = [System.Environment]::GetEnvironmentVariable('SCCACHE_DIR', 'User')
        if (-not [string]::IsNullOrWhiteSpace($uDir)) { $env:SCCACHE_DIR = $uDir }
    }
    if ([string]::IsNullOrWhiteSpace($env:SCCACHE_CACHE_SIZE)) {
        $uSize = [System.Environment]::GetEnvironmentVariable('SCCACHE_CACHE_SIZE', 'User')
        if (-not [string]::IsNullOrWhiteSpace($uSize)) { $env:SCCACHE_CACHE_SIZE = $uSize }
    }
}

function Import-BfcMsvcEnv {
    param(
        [string]$VsPath = '',
        [switch]$ForceRefresh
    )
    Sync-BfcUserSccacheEnv
    if (-not $ForceRefresh -and -not [string]::IsNullOrWhiteSpace($env:VSCMD_VER) -and
        -not [string]::IsNullOrWhiteSpace($env:INCLUDE) -and -not [string]::IsNullOrWhiteSpace($env:LIB)) {
        $env:VSLANG = '1033'
        return $true
    }
    $vs = if (-not [string]::IsNullOrWhiteSpace($VsPath)) { $VsPath } else { Resolve-BfcVsInstallation }
    if (-not $vs) { return $false }
    $vcvars = Resolve-BfcVcvars64 -VsPath $vs
    if (-not $vcvars) { return $false }
    $msvcBin = Resolve-BfcMsvcBinDir -VsPath $vs
    $vcvarsStamp = (Get-Item -LiteralPath $vcvars).LastWriteTimeUtc.Ticks
    $cacheKey = "$vs|$msvcBin|$vcvarsStamp"

    $cacheDir = if (-not [string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
        Join-Path $env:LOCALAPPDATA 'CompareDev'
    } else {
        [System.IO.Path]::GetTempPath()
    }
    $cachePath = Join-Path $cacheDir 'vcvars64_env_cache.json'
    $origPsModulePath = $env:PSModulePath

    if (-not $ForceRefresh -and (Test-Path -LiteralPath $cachePath -PathType Leaf)) {
        try {
            $cached = Get-Content -LiteralPath $cachePath -Raw -Encoding utf8 | ConvertFrom-Json
            if ($cached -and $cached.key -eq $cacheKey -and $cached.vars -and
                $msvcBin -and (Test-Path -LiteralPath (Join-Path $msvcBin 'cl.exe') -PathType Leaf)) {
                foreach ($prop in $cached.vars.PSObject.Properties) {
                    if ($prop.Name -ieq 'PSModulePath') { continue }
                    if ($prop.Name -ieq 'Path') {
                        $existingParts = @($env:PATH -split ';' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
                        $cachedParts = @([string]$prop.Value -split ';' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
                        $merged = [System.Collections.Generic.List[string]]::new()
                        $seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
                        foreach ($p in ($cachedParts + $existingParts)) {
                            if ($seen.Add($p)) { $merged.Add($p) }
                        }
                        $env:PATH = $merged -join ';'
                    } else {
                        Set-Item -LiteralPath ("Env:" + $prop.Name) -Value ([string]$prop.Value)
                    }
                }
                $env:PSModulePath = $origPsModulePath
                $env:VSLANG = '1033'
                return $true
            }
        } catch {
            # Cache corrupted; rebuild below
        }
    }

    $before = [System.Collections.Generic.Dictionary[string, string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($entry in [System.Environment]::GetEnvironmentVariables().GetEnumerator()) {
        $before[[string]$entry.Key] = [string]$entry.Value
    }

    $cmd = "`"$vcvars`" >nul && set"
    $lines = & $env:ComSpec /d /s /c $cmd
    if ($LASTEXITCODE -ne 0) {
        throw "vcvars64.bat failed with exit code $LASTEXITCODE"
    }

    $delta = [ordered]@{}
    foreach ($line in $lines) {
        $sep = $line.IndexOf('=')
        if ($sep -le 0) { continue }
        $name = $line.Substring(0, $sep)
        $val = $line.Substring($sep + 1)
        if ($name -ieq 'PSModulePath') { continue }
        if ($name -ieq 'Path') {
            if ($val -notmatch '\\VC\\Tools\\MSVC\\') { continue }
            $origSet = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
            if ($before.ContainsKey('Path')) {
                foreach ($p in ($before['Path'] -split ';')) {
                    if (-not [string]::IsNullOrWhiteSpace($p)) { [void]$origSet.Add($p) }
                }
            }
            $addedPath = @($val -split ';' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) -and -not $origSet.Contains($_) })
            $delta['Path'] = $addedPath -join ';'
            $env:PATH = $val
            continue
        }
        if (-not $before.ContainsKey($name) -or $before[$name] -cne $val) {
            $delta[$name] = $val
            Set-Item -LiteralPath ("Env:" + $name) -Value $val
        }
    }
    $env:PSModulePath = $origPsModulePath
    $env:VSLANG = '1033'

    try {
        New-Item -ItemType Directory -Path $cacheDir -Force | Out-Null
        ([ordered]@{ key = $cacheKey; vars = $delta } | ConvertTo-Json -Depth 4) |
            Set-Content -LiteralPath $cachePath -Encoding utf8
    } catch {
        # Best-effort cache write
    }
    return $true
}

Export-ModuleMember -Function @(
    'Get-BfcLocalToolchainConfig',
    'Get-BfcFixedDriveRoots',
    'Get-BfcQtBaseDirs',
    'Resolve-BfcQtPrefix',
    'Resolve-BfcQtBin',
    'Resolve-BfcQtTool',
    'Resolve-BfcVsInstallation',
    'Resolve-BfcMsvcBinDir',
    'Resolve-BfcVcvars64',
    'Resolve-BfcVsDevCmd',
    'Resolve-BfcLlvmTool',
    'Resolve-BfcCmake',
    'Resolve-BfcNinja',
    'Resolve-BfcIscc',
    'Resolve-BfcSccache',
    'Get-BfcToolchainEnv',
    'Import-BfcMsvcEnv'
)
