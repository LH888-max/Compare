#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Action,

    [string]$ExecutablePath,

    [string]$ShellExtensionDllPath,

    [ValidateSet('ClassicCom', 'SparseMsix')]
    [string]$Mode = 'ClassicCom',

    [string]$SparseManifestPath,

    [string]$ClassesSubKey = 'Software\Classes'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:CompareShellExtClsid = '{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}'
$script:CompareShellExtDescription = 'Compare 对比大师 现代右键扩展'
$script:CompareSparsePackageName = 'LiHao.Compare.ShellExtension'

function Get-ExistingFilePath {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$ExpectedExtension,
        [Parameter(Mandatory = $true)][string]$Label
    )

    if ([string]::IsNullOrWhiteSpace($Path)) {
        throw "安装或审计资源管理器集成时必须提供 $Label 路径。"
    }
    $item = Get-Item -LiteralPath $Path -ErrorAction Stop
    if ($item.PSIsContainer -or
        $item.PSProvider.Name -ne 'FileSystem' -or
        [IO.Path]::GetExtension($item.Name) -ine $ExpectedExtension) {
        throw "$Label 路径必须指向现有的 $ExpectedExtension 文件。"
    }
    return $item.FullName
}

function Resolve-ShellExtensionDllPath {
    param(
        [string]$ExplicitDllPath,
        [string]$FullExecutablePath
    )

    if (-not [string]::IsNullOrWhiteSpace($ExplicitDllPath)) {
        return Get-ExistingFilePath -Path $ExplicitDllPath -ExpectedExtension '.dll' -Label 'CompareShellExt.dll'
    }
    $exeDir = Split-Path -Parent $FullExecutablePath
    $siblingDll = Join-Path $exeDir 'CompareShellExt.dll'
    return Get-ExistingFilePath -Path $siblingDll -ExpectedExtension '.dll' -Label 'CompareShellExt.dll'
}

function Resolve-SparseManifestPath {
    param(
        [string]$ExplicitManifestPath,
        [string]$FullExecutablePath
    )

    if (-not [string]::IsNullOrWhiteSpace($ExplicitManifestPath)) {
        return Get-ExistingFilePath -Path $ExplicitManifestPath -ExpectedExtension '.xml' -Label 'AppxManifest.xml'
    }
    $exeDir = Split-Path -Parent $FullExecutablePath
    $candidates = @(
        (Join-Path $exeDir 'shell_ext\AppxManifest.xml'),
        (Join-Path (Split-Path -Parent $exeDir) 'shell_ext\AppxManifest.xml')
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            return (Get-Item -LiteralPath $candidate).FullName
        }
    }
    throw '启用 SparseMsix 模式需要 shell_ext\AppxManifest.xml 清单文件。'
}

function Get-ModernHandlerKeys {
    return @(
        '*\shell\Compare.ModernMenu',
        'Directory\shell\Compare.ModernMenu',
        'Directory\Background\shell\Compare.ModernMenu'
    )
}

function Get-LegacyVerbKeys {
    return @(
        '*\shell\Compare.CompareSelected',
        '*\shell\Compare.SelectLeft',
        '*\shell\Compare.CompareToLeft',
        'Directory\shell\Compare.CompareSelected',
        'Directory\shell\Compare.SelectLeft',
        'Directory\shell\Compare.CompareToLeft'
    )
}

function Assert-RegistryValue {
    param(
        [Parameter(Mandatory = $true)]
        [Microsoft.Win32.RegistryKey]$Key,
        [Parameter(Mandatory = $true)]
        [AllowEmptyString()]
        [string]$Name,
        [Parameter(Mandatory = $true)]
        [string]$Expected,
        [Parameter(Mandatory = $true)]
        [string]$Description
    )

    $actual = $Key.GetValue(
        $Name,
        $null,
        [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames)
    if ($null -eq $actual -or [string]$actual -cne $Expected) {
        throw "资源管理器集成审计失败：$Description 不正确（期望：$Expected，实际：$actual）。"
    }
}

if ($Action -notin @('Install', 'Audit', 'Uninstall')) {
    throw '操作无效：Action 只能是 Install、Audit 或 Uninstall。'
}

$normalizedClassesSubKey = $ClassesSubKey.Trim([char]'\')
if ([string]::IsNullOrWhiteSpace($normalizedClassesSubKey) -or
    -not $normalizedClassesSubKey.StartsWith(
        'Software\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'ClassesSubKey 必须是当前用户 HKEY_CURRENT_USER\Software 下的注册表子键。'
}

$fullExecutablePath = $null
$fullDllPath = $null
$fullManifestPath = $null
if ($Action -in @('Install', 'Audit')) {
    $fullExecutablePath = Get-ExistingFilePath -Path $ExecutablePath -ExpectedExtension '.exe' -Label 'Compare.exe'
    $fullDllPath = Resolve-ShellExtensionDllPath -ExplicitDllPath $ShellExtensionDllPath -FullExecutablePath $fullExecutablePath
    if ($Mode -eq 'SparseMsix') {
        $fullManifestPath = Resolve-SparseManifestPath -ExplicitManifestPath $SparseManifestPath -FullExecutablePath $fullExecutablePath
    }
}

$clsidRelKey = "CLSID\$script:CompareShellExtClsid"
$inprocRelKey = "$clsidRelKey\InprocServer32"
$modernHandlerKeys = Get-ModernHandlerKeys
$legacyVerbKeys = Get-LegacyVerbKeys
$classesRoot = $null

try {
    if ($Action -eq 'Install') {
        $classesRoot = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey(
            $normalizedClassesSubKey, $true)
        if ($null -eq $classesRoot) {
            throw '无法打开当前用户 Classes 注册表项进行写入。'
        }

        # Clean up legacy static verbs to prevent duplicate menu entries after upgrade
        foreach ($legacyKey in $legacyVerbKeys) {
            $classesRoot.DeleteSubKeyTree($legacyKey, $false)
        }

        # Register COM InprocServer32 for CompareShellExt.dll
        $clsidKey = $null
        $inprocKey = $null
        try {
            $clsidKey = $classesRoot.CreateSubKey($clsidRelKey, $true)
            if ($null -eq $clsidKey) {
                throw '无法创建右键扩展 COM CLSID 注册表项。'
            }
            $clsidKey.SetValue('', $script:CompareShellExtDescription, [Microsoft.Win32.RegistryValueKind]::String)

            $inprocKey = $classesRoot.CreateSubKey($inprocRelKey, $true)
            if ($null -eq $inprocKey) {
                throw '无法创建右键扩展 InprocServer32 注册表项。'
            }
            $inprocKey.SetValue('', $fullDllPath, [Microsoft.Win32.RegistryValueKind]::String)
            $inprocKey.SetValue('ThreadingModel', 'Apartment', [Microsoft.Win32.RegistryValueKind]::String)
        }
        finally {
            if ($null -ne $inprocKey) { $inprocKey.Dispose() }
            if ($null -ne $clsidKey) { $clsidKey.Dispose() }
        }

        # Register ExplorerCommandHandler verbs (*, Directory, Directory\Background)
        foreach ($handlerKeyPath in $modernHandlerKeys) {
            $handlerKey = $null
            try {
                $handlerKey = $classesRoot.CreateSubKey($handlerKeyPath, $true)
                if ($null -eq $handlerKey) {
                    throw "无法创建资源管理器扩展入口：$handlerKeyPath。"
                }
                $handlerKey.SetValue('ExplorerCommandHandler', $script:CompareShellExtClsid, [Microsoft.Win32.RegistryValueKind]::String)
                $handlerKey.SetValue('MultiSelectModel', 'Player', [Microsoft.Win32.RegistryValueKind]::String)
            }
            finally {
                if ($null -ne $handlerKey) { $handlerKey.Dispose() }
            }
        }

        if ($Mode -eq 'SparseMsix') {
            $externalLocation = Split-Path -Parent $fullExecutablePath
            try {
                Add-AppxPackage -Register $fullManifestPath -ExternalLocation $externalLocation -ErrorAction Stop
            }
            catch {
                throw "Sparse MSIX（Windows 11 顶层右键菜单）注册失败：$($_.Exception.Message)。请确认已在系统设置中开启【开发者模式】，或改用默认 ClassicCom 模式。"
            }
            Write-Output '资源管理器集成安装完成（已启用原生 COM + Windows 11 顶层 Sparse MSIX 菜单）。'
            return
        }

        Write-Output '资源管理器集成安装完成（原生 IExplorerCommand COM 扩展）。'
        return
    }

    $classesRoot = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey(
        $normalizedClassesSubKey, $Action -eq 'Uninstall')
    if ($Action -eq 'Uninstall') {
        if ($null -ne $classesRoot) {
            foreach ($handlerKeyPath in $modernHandlerKeys) {
                $classesRoot.DeleteSubKeyTree($handlerKeyPath, $false)
            }
            foreach ($legacyKey in $legacyVerbKeys) {
                $classesRoot.DeleteSubKeyTree($legacyKey, $false)
            }
            $classesRoot.DeleteSubKeyTree($clsidRelKey, $false)
        }

        # Clean up persisted Explorer "Select Left" path so no stale state remains
        try {
            $expKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Software\LiHao\Compare\explorer', $true)
            if ($null -ne $expKey) {
                try { $expKey.DeleteValue('selectedLeftPath', $false) } finally { $expKey.Dispose() }
            }
        }
        catch {
            # Ignore if key does not exist
        }

        if ($Mode -eq 'SparseMsix') {
            $existingPkg = Get-AppxPackage -Name $script:CompareSparsePackageName -ErrorAction SilentlyContinue
            if ($null -ne $existingPkg) {
                $existingPkg | Remove-AppxPackage -ErrorAction Stop
            }
        }

        # Check HKLM scope when uninstalling default Software\Classes (machine-wide installer)
        $hklmLeftover = $false
        $hklmCleaned = $false
        if ($normalizedClassesSubKey -ieq 'Software\Classes') {
            $hklmProbe = $null
            try {
                $hklmProbe = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey("Software\Classes\$clsidRelKey", $false)
                if ($null -eq $hklmProbe) {
                    $hklmProbe = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey('Software\Classes\*\shell\Compare.ModernMenu', $false)
                }
                if ($null -ne $hklmProbe) {
                    $hklmLeftover = $true
                }
            }
            finally {
                if ($null -ne $hklmProbe) { $hklmProbe.Dispose() }
            }
            if ($hklmLeftover) {
                $isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
                    [Security.Principal.WindowsBuiltInRole]::Administrator)
                if ($isAdmin) {
                    $hklmClasses = $null
                    try {
                        $hklmClasses = [Microsoft.Win32.Registry]::LocalMachine.OpenSubKey('Software\Classes', $true)
                        if ($null -ne $hklmClasses) {
                            foreach ($handlerKeyPath in $modernHandlerKeys) {
                                $hklmClasses.DeleteSubKeyTree($handlerKeyPath, $false)
                            }
                            foreach ($legacyKey in $legacyVerbKeys) {
                                $hklmClasses.DeleteSubKeyTree($legacyKey, $false)
                            }
                            $hklmClasses.DeleteSubKeyTree($clsidRelKey, $false)
                            $hklmCleaned = $true
                            $hklmLeftover = $false
                        }
                    }
                    finally {
                        if ($null -ne $hklmClasses) { $hklmClasses.Dispose() }
                    }
                }
            }
        }

        if ($hklmLeftover) {
            Write-Output '已卸载当前用户（HKCU）右键菜单，但检测到系统级（所有用户 / HKLM）右键菜单仍存在；请以管理员身份运行 Compare 再卸载，或通过系统“应用和功能”卸载程序。'
        }
        elseif ($hklmCleaned) {
            Write-Output '资源管理器集成卸载完成（已同步清理当前用户与系统级右键菜单）；未删除其他软件的菜单项。'
        }
        else {
            Write-Output '资源管理器集成卸载完成；未删除其他软件的菜单项。'
        }
        return
    }

    # Audit
    if ($null -eq $classesRoot) {
        throw '资源管理器集成审计失败：当前用户 Classes 注册表项不存在。'
    }

    $clsidKey = $null
    $inprocKey = $null
    try {
        $clsidKey = $classesRoot.OpenSubKey($clsidRelKey, $false)
        if ($null -eq $clsidKey) {
            throw "资源管理器集成审计失败：缺少 $clsidRelKey。"
        }
        Assert-RegistryValue -Key $clsidKey -Name '' -Expected $script:CompareShellExtDescription -Description 'COM 扩展描述'

        $inprocKey = $classesRoot.OpenSubKey($inprocRelKey, $false)
        if ($null -eq $inprocKey) {
            throw "资源管理器集成审计失败：缺少 $inprocRelKey。"
        }
        Assert-RegistryValue -Key $inprocKey -Name '' -Expected $fullDllPath -Description 'CompareShellExt.dll 路径'
        Assert-RegistryValue -Key $inprocKey -Name 'ThreadingModel' -Expected 'Apartment' -Description 'COM 线程模型'
    }
    finally {
        if ($null -ne $inprocKey) { $inprocKey.Dispose() }
        if ($null -ne $clsidKey) { $clsidKey.Dispose() }
    }

    foreach ($handlerKeyPath in $modernHandlerKeys) {
        $handlerKey = $null
        try {
            $handlerKey = $classesRoot.OpenSubKey($handlerKeyPath, $false)
            if ($null -eq $handlerKey) {
                throw "资源管理器集成审计失败：缺少 $handlerKeyPath。"
            }
            Assert-RegistryValue -Key $handlerKey -Name 'ExplorerCommandHandler' -Expected $script:CompareShellExtClsid -Description "$handlerKeyPath 处理程序 CLSID"
            Assert-RegistryValue -Key $handlerKey -Name 'MultiSelectModel' -Expected 'Player' -Description "$handlerKeyPath 多选模型"
        }
        finally {
            if ($null -ne $handlerKey) { $handlerKey.Dispose() }
        }
    }

    foreach ($legacyKey in $legacyVerbKeys) {
        $staleKey = $classesRoot.OpenSubKey($legacyKey, $false)
        if ($null -ne $staleKey) {
            $staleKey.Dispose()
            throw "资源管理器集成审计失败：存在未清理的旧版静态菜单项 $legacyKey。"
        }
    }

    if ($Mode -eq 'SparseMsix') {
        $pkg = Get-AppxPackage -Name $script:CompareSparsePackageName -ErrorAction SilentlyContinue
        if ($null -eq $pkg) {
            throw '资源管理器集成审计失败：未找到已注册的 Sparse MSIX 扩展包。'
        }
    }

    Write-Output '资源管理器集成审计通过。'
}
finally {
    if ($null -ne $classesRoot) {
        $classesRoot.Dispose()
    }
}
