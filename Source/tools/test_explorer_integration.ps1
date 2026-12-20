#Requires -Version 7.0

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ManagerScript,

    [Parameter(Mandatory = $true)]
    [string]$TestExecutable,

    [string]$ShellExtensionDll
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Assert-True {
    param(
        [Parameter(Mandatory = $true)]
        [bool]$Condition,
        [Parameter(Mandatory = $true)]
        [string]$Message
    )

    if (-not $Condition) {
        throw "资源管理器集成测试失败：$Message"
    }
}

$managerFullPath = (Get-Item -LiteralPath $ManagerScript -ErrorAction Stop).FullName
$executableFullPath = (Get-Item -LiteralPath $TestExecutable -ErrorAction Stop).FullName
if ([string]::IsNullOrWhiteSpace($ShellExtensionDll)) {
    $ShellExtensionDll = Join-Path (Split-Path -Parent $executableFullPath) 'CompareShellExt.dll'
}
$dllFullPath = (Get-Item -LiteralPath $ShellExtensionDll -ErrorAction Stop).FullName

$testId = [Guid]::NewGuid().ToString('N')
$testBaseSubKey = "Software\LiHao\Compare\ExplorerIntegrationTests\$testId"
$classesSubKey = "$testBaseSubKey\Classes"
$temporaryRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$testDirectory = Join-Path $temporaryRoot "CompareExplorerIntegration-$testId"
$testDirectory = [IO.Path]::GetFullPath($testDirectory)
if (-not $testDirectory.StartsWith($temporaryRoot, [StringComparison]::OrdinalIgnoreCase) -or
    [IO.Path]::GetFileName($testDirectory) -notlike 'CompareExplorerIntegration-*') {
    throw '资源管理器集成测试拒绝使用未验证的临时目录。'
}

$testRootKey = $null
try {
    $null = New-Item -ItemType Directory -Path $testDirectory
    $upgradedDir = Join-Path $testDirectory '新版 Compare 目录'
    $null = New-Item -ItemType Directory -Path $upgradedDir
    $upgradedExecutable = Join-Path $upgradedDir 'Compare.exe'
    $upgradedDll = Join-Path $upgradedDir 'CompareShellExt.dll'
    Copy-Item -LiteralPath $executableFullPath -Destination $upgradedExecutable
    Copy-Item -LiteralPath $dllFullPath -Destination $upgradedDll
    $upgradedExecutable = (Get-Item -LiteralPath $upgradedExecutable).FullName
    $upgradedDll = (Get-Item -LiteralPath $upgradedDll).FullName

    $testRootKey = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey(
        $classesSubKey, $true)
    if ($null -eq $testRootKey) {
        throw '资源管理器集成测试无法创建隔离的当前用户注册表项。'
    }
    $testRootKey.SetValue('Sentinel', '必须保留',
                          [Microsoft.Win32.RegistryValueKind]::String)
    # Seed a legacy static verb to verify automatic cleanup on modern install
    $legacyKey = $testRootKey.CreateSubKey('*\shell\Compare.SelectLeft\command', $true)
    $legacyKey.SetValue('', '"old.exe" --shell-select-left "%1"', [Microsoft.Win32.RegistryValueKind]::String)
    $legacyKey.Dispose()
    $testRootKey.Dispose()
    $testRootKey = $null

    & $managerFullPath -Action Install -ExecutablePath $executableFullPath -ShellExtensionDllPath $dllFullPath -ClassesSubKey $classesSubKey | Out-Null
    & $managerFullPath -Action Audit -ExecutablePath $executableFullPath -ShellExtensionDllPath $dllFullPath -ClassesSubKey $classesSubKey | Out-Null

    # Idempotent reinstall
    & $managerFullPath -Action Install -ExecutablePath $executableFullPath -ShellExtensionDllPath $dllFullPath -ClassesSubKey $classesSubKey | Out-Null
    & $managerFullPath -Action Audit -ExecutablePath $executableFullPath -ShellExtensionDllPath $dllFullPath -ClassesSubKey $classesSubKey | Out-Null

    # Upgrade to directory with spaces and Chinese characters (auto-discovers sibling CompareShellExt.dll)
    & $managerFullPath -Action Install -ExecutablePath $upgradedExecutable -ClassesSubKey $classesSubKey | Out-Null
    & $managerFullPath -Action Audit -ExecutablePath $upgradedExecutable -ClassesSubKey $classesSubKey | Out-Null

    $testRootKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey(
        $classesSubKey, $false)
    Assert-True -Condition ($null -ne $testRootKey) -Message '升级后测试 Classes 项应存在。'
    Assert-True -Condition ($testRootKey.GetValue('Sentinel') -ceq '必须保留') -Message '安装和升级不得修改其他值。'

    $inprocKey = $testRootKey.OpenSubKey(
        'CLSID\{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}\InprocServer32', $false)
    Assert-True -Condition ($null -ne $inprocKey) -Message 'COM InprocServer32 项应存在。'
    Assert-True -Condition ($inprocKey.GetValue('') -ceq $upgradedDll) -Message '升级必须覆盖为新的 CompareShellExt.dll 路径。'
    $inprocKey.Dispose()

    $staleLegacy = $testRootKey.OpenSubKey('*\shell\Compare.SelectLeft', $false)
    Assert-True -Condition ($null -eq $staleLegacy) -Message '安装现代扩展后必须自动清理旧静态菜单项。'

    $bgHandler = $testRootKey.OpenSubKey('Directory\Background\shell\Compare.ModernMenu', $false)
    Assert-True -Condition ($null -ne $bgHandler) -Message '文件夹背景右键入口应存在。'
    Assert-True -Condition ($bgHandler.GetValue('ExplorerCommandHandler') -ceq '{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}') -Message '文件夹背景右键入口 CLSID 不正确。'
    $bgHandler.Dispose()

    $testRootKey.Dispose()
    $testRootKey = $null

    & $managerFullPath -Action Uninstall -ClassesSubKey $classesSubKey | Out-Null

    $testRootKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey(
        $classesSubKey, $false)
    Assert-True -Condition ($null -ne $testRootKey) -Message '卸载不得删除 Classes 父项。'
    Assert-True -Condition ($testRootKey.GetValue('Sentinel') -ceq '必须保留') -Message '卸载必须保留其他软件数据。'
    foreach ($relativeKey in @(
        '*\shell\Compare.ModernMenu',
        'Directory\shell\Compare.ModernMenu',
        'Directory\Background\shell\Compare.ModernMenu',
        'CLSID\{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}')) {
        $removedKey = $testRootKey.OpenSubKey($relativeKey, $false)
        Assert-True -Condition ($null -eq $removedKey) -Message "卸载后仍存在 $relativeKey。"
        if ($null -ne $removedKey) {
            $removedKey.Dispose()
        }
    }
    $testRootKey.Dispose()
    $testRootKey = $null

    Write-Output '资源管理器现代 COM 扩展 PowerShell 7 测试通过：安装、旧项清理、重复安装、升级、审计、卸载与隔离保留均正确。'
}
finally {
    if ($null -ne $testRootKey) {
        $testRootKey.Dispose()
    }
    if ($testBaseSubKey.StartsWith(
            'Software\LiHao\Compare\ExplorerIntegrationTests\',
            [StringComparison]::OrdinalIgnoreCase)) {
        [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKeyTree(
            $testBaseSubKey, $false)
    }
    if (Test-Path -LiteralPath $testDirectory) {
        Remove-Item -LiteralPath $testDirectory -Recurse -Force
    }
}
