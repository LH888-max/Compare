#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Action,

    [string]$ExecutablePath,

    [string]$ClassesSubKey = 'Software\Classes'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Get-ExecutableFullPath {
    param([Parameter(Mandatory = $true)][string]$Path)

    if ([string]::IsNullOrWhiteSpace($Path)) {
        throw '安装或审计资源管理器集成时必须提供 Compare.exe 路径。'
    }
    $item = Get-Item -LiteralPath $Path -ErrorAction Stop
    if ($item.PSIsContainer -or
        $item.PSProvider.Name -ne 'FileSystem' -or
        [IO.Path]::GetExtension($item.Name) -ine '.exe') {
        throw 'Compare 可执行文件路径必须指向现有的 .exe 文件。'
    }
    return $item.FullName
}

function Get-VerbDefinitions {
    param([string]$FullExecutablePath)

    return @(
        [pscustomobject]@{
            RelativeKey = '*\shell\Compare.CompareSelected'
            DisplayName = 'Compare 对比大师：直接比较所选'
            Command = '"{0}" --shell-compare-selected "%1"' -f $FullExecutablePath
            Icon = '"{0}",0' -f $FullExecutablePath
            MultiSelectModel = 'Player'
        }
        [pscustomobject]@{
            RelativeKey = '*\shell\Compare.SelectLeft'
            DisplayName = 'Compare：选择为左侧'
            Command = '"{0}" --shell-select-left "%1"' -f $FullExecutablePath
            Icon = '"{0}",0' -f $FullExecutablePath
            MultiSelectModel = $null
        }
        [pscustomobject]@{
            RelativeKey = '*\shell\Compare.CompareToLeft'
            DisplayName = 'Compare：与已选左侧比较'
            Command = '"{0}" --shell-compare-to "%1"' -f $FullExecutablePath
            Icon = '"{0}",0' -f $FullExecutablePath
            MultiSelectModel = $null
        }
        [pscustomobject]@{
            RelativeKey = 'Directory\shell\Compare.CompareSelected'
            DisplayName = 'Compare 对比大师：直接比较所选'
            Command = '"{0}" --shell-compare-selected "%1"' -f $FullExecutablePath
            Icon = '"{0}",0' -f $FullExecutablePath
            MultiSelectModel = 'Player'
        }
        [pscustomobject]@{
            RelativeKey = 'Directory\shell\Compare.SelectLeft'
            DisplayName = 'Compare：选择为左侧'
            Command = '"{0}" --shell-select-left "%1"' -f $FullExecutablePath
            Icon = '"{0}",0' -f $FullExecutablePath
            MultiSelectModel = $null
        }
        [pscustomobject]@{
            RelativeKey = 'Directory\shell\Compare.CompareToLeft'
            DisplayName = 'Compare：与已选左侧比较'
            Command = '"{0}" --shell-compare-to "%1"' -f $FullExecutablePath
            Icon = '"{0}",0' -f $FullExecutablePath
            MultiSelectModel = $null
        }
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
        throw "资源管理器集成审计失败：$Description 不正确。"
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
if ($Action -in @('Install', 'Audit')) {
    $fullExecutablePath = Get-ExecutableFullPath -Path $ExecutablePath
}
$definitions = Get-VerbDefinitions -FullExecutablePath $fullExecutablePath
$classesRoot = $null

try {
    if ($Action -eq 'Install') {
        $classesRoot = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey(
            $normalizedClassesSubKey, $true)
        if ($null -eq $classesRoot) {
            throw '无法打开当前用户 Classes 注册表项进行写入。'
        }
        foreach ($definition in $definitions) {
            $verbKey = $null
            $commandKey = $null
            try {
                $verbKey = $classesRoot.CreateSubKey($definition.RelativeKey, $true)
                if ($null -eq $verbKey) {
                    throw "无法创建资源管理器命令：$($definition.DisplayName)。"
                }
                $verbKey.SetValue('', $definition.DisplayName,
                                  [Microsoft.Win32.RegistryValueKind]::String)
                $verbKey.SetValue('Icon', $definition.Icon,
                                  [Microsoft.Win32.RegistryValueKind]::String)
                $multiModel = if ($definition.MultiSelectModel) { $definition.MultiSelectModel } else { 'Single' }
                $verbKey.SetValue('MultiSelectModel', $multiModel,
                                  [Microsoft.Win32.RegistryValueKind]::String)
                $commandKey = $verbKey.CreateSubKey('command', $true)
                if ($null -eq $commandKey) {
                    throw "无法创建资源管理器命令行：$($definition.DisplayName)。"
                }
                $commandKey.SetValue('', $definition.Command,
                                     [Microsoft.Win32.RegistryValueKind]::String)
            }
            finally {
                if ($null -ne $commandKey) {
                    $commandKey.Dispose()
                }
                if ($null -ne $verbKey) {
                    $verbKey.Dispose()
                }
            }
        }
        Write-Output '资源管理器集成安装完成。'
        return
    }

    $classesRoot = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey(
        $normalizedClassesSubKey, $Action -eq 'Uninstall')
    if ($Action -eq 'Uninstall') {
        if ($null -ne $classesRoot) {
            foreach ($definition in $definitions) {
                $classesRoot.DeleteSubKeyTree($definition.RelativeKey, $false)
            }
        }
        Write-Output '资源管理器集成卸载完成；未删除其他软件的菜单项。'
        return
    }

    if ($null -eq $classesRoot) {
        throw '资源管理器集成审计失败：当前用户 Classes 注册表项不存在。'
    }
    foreach ($definition in $definitions) {
        $verbKey = $null
        $commandKey = $null
        try {
            $verbKey = $classesRoot.OpenSubKey($definition.RelativeKey, $false)
            if ($null -eq $verbKey) {
                throw "资源管理器集成审计失败：缺少 $($definition.RelativeKey)。"
            }
            Assert-RegistryValue -Key $verbKey -Name '' -Expected $definition.DisplayName -Description '显示名称'
            Assert-RegistryValue -Key $verbKey -Name 'Icon' -Expected $definition.Icon -Description '图标路径'
            $expectedMultiModel = if ($definition.MultiSelectModel) { $definition.MultiSelectModel } else { 'Single' }
            Assert-RegistryValue -Key $verbKey -Name 'MultiSelectModel' -Expected $expectedMultiModel -Description '多选模型'
            $commandKey = $verbKey.OpenSubKey('command', $false)
            if ($null -eq $commandKey) {
                throw "资源管理器集成审计失败：缺少 $($definition.RelativeKey)\command。"
            }
            Assert-RegistryValue -Key $commandKey -Name '' -Expected $definition.Command -Description '启动命令行'
        }
        finally {
            if ($null -ne $commandKey) {
                $commandKey.Dispose()
            }
            if ($null -ne $verbKey) {
                $verbKey.Dispose()
            }
        }
    }
    Write-Output '资源管理器集成审计通过。'
}
finally {
    if ($null -ne $classesRoot) {
        $classesRoot.Dispose()
    }
}
