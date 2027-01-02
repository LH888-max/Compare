#Requires -Version 7.0

[CmdletBinding()]
param(
    [string]$RuntimeDir,
    [string]$InstallerExe,
    [switch]$KeepTemp
)

$ErrorActionPreference = 'Stop'

$sourceDir = Split-Path $PSScriptRoot -Parent
$versionFile = Join-Path $sourceDir 'VERSION.txt'
$versionText = Get-Content -LiteralPath $versionFile -Raw -Encoding utf8
if ($versionText -notmatch '(?m)^Software-Version: (v\d+\.\d+\.\d+)\r?$') {
    throw 'VERSION.txt 版本号无效。'
}
$versionLabel = $Matches[1]

$prodAppIdRaw = '{7E8E6F2B-3F5D-4F10-A8C4-6B3E5E9F1D52}'
$uninstallRoot = 'Software\Microsoft\Windows\CurrentVersion\Uninstall'
$prodKeyHkcu = Join-Path 'HKCU:' (Join-Path $uninstallRoot "${prodAppIdRaw}_is1")
$prodKeyHklm = Join-Path 'HKLM:' (Join-Path $uninstallRoot "${prodAppIdRaw}_is1")

function Get-InstallRecord([string]$RegPath) {
    if (-not (Test-Path -LiteralPath $RegPath)) {
        return [pscustomobject]@{ Exists = $false; InstallLocation = ''; DisplayVersion = '' }
    }
    $props = Get-ItemProperty -LiteralPath $RegPath -ErrorAction SilentlyContinue
    return [pscustomobject]@{
        Exists = $true
        InstallLocation = [string]$props.InstallLocation
        DisplayVersion = [string]$props.DisplayVersion
    }
}

$prodHkcuBefore = Get-InstallRecord $prodKeyHkcu
$prodHklmBefore = Get-InstallRecord $prodKeyHklm

$useSandbox = $false
if ([string]::IsNullOrWhiteSpace($InstallerExe)) {
    if ([string]::IsNullOrWhiteSpace($RuntimeDir)) {
        $workDir = Split-Path $sourceDir -Parent
        $RuntimeDir = Join-Path $workDir '_install\v3-msvc2022-release'
    }
    if (-not (Test-Path -LiteralPath (Join-Path $RuntimeDir 'Compare.exe') -PathType Leaf)) {
        throw "未找到可用于构建沙盒安装包的运行时目录（缺少 Compare.exe）：$RuntimeDir"
    }
    $useSandbox = $true
} else {
    if (-not (Test-Path -LiteralPath $InstallerExe -PathType Leaf)) {
        throw "指定的安装包不存在：$InstallerExe"
    }
    if ($prodHkcuBefore.Exists -or $prodHklmBefore.Exists) {
        throw "安全保护拦截：本机已存在正式安装的 Compare（HKCU=$($prodHkcuBefore.InstallLocation) / HKLM=$($prodHklmBefore.InstallLocation)），禁止直接运行正式安装包覆盖。请改用 -RuntimeDir 执行隔离沙盒 AppId 的 E2E 校验。"
    }
}

$runId = [Guid]::NewGuid().ToString('N').Substring(0, 8)
$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("bfc_installer_e2e_" + $runId)
$installDir = Join-Path $tempRoot 'installed_app'
$logFresh = Join-Path $tempRoot '01_fresh_install.log'
$logUpgrade = Join-Path $tempRoot '02_upgrade_install.log'
$logUninstall = Join-Path $tempRoot '03_uninstall.log'

$e2eAppIdRaw = if ($useSandbox) { "{BFC-E2E-$runId-4F10-A8C4-6B3E5E9F1D52}" } else { $prodAppIdRaw }
$e2eUninstReg = Join-Path 'HKCU:' (Join-Path $uninstallRoot "${e2eAppIdRaw}_is1")

function Wait-ProcessExit([string]$FilePath, [string[]]$ArgumentList, [int]$TimeoutMs = 180000) {
    $proc = Start-Process -FilePath $FilePath -ArgumentList $ArgumentList -PassThru -WindowStyle Hidden
    if (-not $proc.WaitForExit($TimeoutMs)) {
        try { $proc.Kill($true) } catch {}
        throw "进程执行超时（${TimeoutMs}ms）：$FilePath $($ArgumentList -join ' ')"
    }
    return $proc.ExitCode
}

function Assert-InstalledVersion([string]$DirPath) {
    foreach ($req in @('Compare.exe', 'Compare.com', 'CompareShellExt.dll', 'LICENSE', 'VERSION.txt')) {
        $p = Join-Path $DirPath $req
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) {
            throw "安装目录缺少必要文件：$p"
        }
    }
    $uninsFiles = @(Get-ChildItem -LiteralPath $DirPath -Filter 'unins*.exe' -File -ErrorAction SilentlyContinue)
    if ($uninsFiles.Count -ne 1) {
        throw "安装目录卸载器数量异常（期望 1 个，实际 $($uninsFiles.Count) 个）：$DirPath"
    }
    if (Test-Path -LiteralPath (Join-Path $DirPath 'portable.flag')) {
        throw "安装目录不应包含便携标记 portable.flag：$DirPath"
    }
    $cli = Join-Path $DirPath 'Compare.com'
    $verOut = @(& $cli --version 2>&1 | ForEach-Object { $_.ToString() })
    if ($LASTEXITCODE -ne 0) {
        throw "安装后的 Compare.com --version 退出码异常：$LASTEXITCODE（输出：$($verOut -join ' ')）"
    }
    $joined = $verOut -join "`n"
    if ($joined -notmatch [regex]::Escape($versionLabel)) {
        throw "安装后的 Compare.com --version 输出未包含版本号 ${versionLabel}：$joined"
    }
}

New-Item -ItemType Directory -Path $tempRoot -Force | Out-Null
try {
    $targetInstaller = $InstallerExe
    if ($useSandbox) {
        $buildOut = Join-Path $tempRoot 'installer_out'
        & (Join-Path $PSScriptRoot 'build_installer.ps1') `
            -RuntimeDir $RuntimeDir `
            -OutputDir $buildOut `
            -AppIdOverride $e2eAppIdRaw `
            -E2ESandbox | Out-Null
        if ($LASTEXITCODE -ne 0) {
            throw "构建沙盒 E2E 安装包失败（exit=$LASTEXITCODE）"
        }
        $targetInstaller = (Get-ChildItem -LiteralPath $buildOut -Filter 'Compare_*_Setup_x64.exe' -File | Select-Object -First 1).FullName
        if (-not $targetInstaller) {
            throw "未在 $buildOut 找到生成的沙盒安装包"
        }
    }

    # Phase 1: Silent Fresh Install
    $installArgs = @(
        '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/NOICONS',
        '/TASKS=""', "/DIR=`"$installDir`"", "/LOG=`"$logFresh`""
    )
    $ec1 = Wait-ProcessExit -FilePath $targetInstaller -ArgumentList $installArgs
    if ($ec1 -ne 0) {
        throw "Phase 1 静默全新安装失败（exit=$ec1；日志：$logFresh）"
    }
    Assert-InstalledVersion $installDir
    $reg1 = Get-InstallRecord $e2eUninstReg
    if (-not $reg1.Exists) {
        throw "Phase 1 卸载注册表项未创建：$e2eUninstReg"
    }

    # Phase 2: Silent Overwrite Upgrade (verify stale DLL cleanup via [InstallDelete] + single registry entry)
    $staleProbe = Join-Path $installDir 'stale_upgrade_probe.dll'
    Set-Content -LiteralPath $staleProbe -Value 'stale' -Encoding ascii
    $upgradeArgs = @(
        '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/NOICONS',
        '/TASKS=""', "/DIR=`"$installDir`"", "/LOG=`"$logUpgrade`""
    )
    $ec2 = Wait-ProcessExit -FilePath $targetInstaller -ArgumentList $upgradeArgs
    if ($ec2 -ne 0) {
        throw "Phase 2 静默覆盖升级失败（exit=$ec2；日志：$logUpgrade）"
    }
    Assert-InstalledVersion $installDir
    if (Test-Path -LiteralPath $staleProbe) {
        throw "Phase 2 覆盖升级未清理旧残留 DLL：$staleProbe"
    }
    $reg2 = Get-InstallRecord $e2eUninstReg
    if (-not $reg2.Exists) {
        throw "Phase 2 升级后卸载注册表项丢失：$e2eUninstReg"
    }

    # Phase 3: Silent Clean Uninstall
    $uninstaller = (Get-ChildItem -LiteralPath $installDir -Filter 'unins*.exe' -File | Select-Object -First 1).FullName
    if (-not $uninstaller) {
        throw "Phase 3 找不到卸载程序：$installDir"
    }
    $uninstArgs = @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=`"$logUninstall`"")
    $ec3 = Wait-ProcessExit -FilePath $uninstaller -ArgumentList $uninstArgs
    if ($ec3 -ne 0) {
        throw "Phase 3 静默卸载失败（exit=$ec3；日志：$logUninstall）"
    }
    # Inno unins000 spawns a temp copy to delete itself; wait briefly until unins*.exe disappears
    $deadline = [DateTime]::UtcNow.AddSeconds(15)
    while ((@(Get-ChildItem -LiteralPath $installDir -Filter 'unins*.exe' -File -ErrorAction SilentlyContinue).Count -gt 0) -and [DateTime]::UtcNow -lt $deadline) {
        Start-Sleep -Milliseconds 100
    }
    foreach ($removed in @('Compare.exe', 'Compare.com', 'CompareShellExt.dll')) {
        if (Test-Path -LiteralPath (Join-Path $installDir $removed)) {
            throw "Phase 3 卸载后仍残留程序文件：$removed"
        }
    }
    $leftoverUnins = @(Get-ChildItem -LiteralPath $installDir -Filter 'unins*.*' -File -ErrorAction SilentlyContinue)
    if ($leftoverUnins.Count -gt 0) {
        throw "Phase 3 卸载后仍残留卸载程序文件：$($leftoverUnins[0].Name)"
    }
    $reg3 = Get-InstallRecord $e2eUninstReg
    if ($reg3.Exists) {
        throw "Phase 3 卸载后仍残留卸载注册表项：$e2eUninstReg"
    }

    # Phase 4: Verify formal production installation (if any) was 100% untouched
    $prodHkcuAfter = Get-InstallRecord $prodKeyHkcu
    $prodHklmAfter = Get-InstallRecord $prodKeyHklm
    if ($prodHkcuAfter.Exists -ne $prodHkcuBefore.Exists -or $prodHkcuAfter.InstallLocation -ne $prodHkcuBefore.InstallLocation `
        -or $prodHklmAfter.Exists -ne $prodHklmBefore.Exists -or $prodHklmAfter.InstallLocation -ne $prodHklmBefore.InstallLocation) {
        throw '安全审计失败：本机正式安装目录注册表项在 E2E 测试期间发生变化！'
    }

    $modeLabel = if ($useSandbox) { 'sandbox' } else { 'production' }
    Write-Output ("RESULT=INSTALLER_E2E_PASS; mode={0}; version={1}; fresh=OK; upgrade=OK; uninstall=OK; formalInstallUntouched=True" -f $modeLabel, $versionLabel)
} finally {
    if ($useSandbox -and (Test-Path -LiteralPath $e2eUninstReg)) {
        $uninstStr = (Get-ItemProperty -LiteralPath $e2eUninstReg -ErrorAction SilentlyContinue).UninstallString
        if ($uninstStr) {
            $uExe = $uninstStr.Trim('"')
            if (Test-Path -LiteralPath $uExe -PathType Leaf) {
                try { $null = Wait-ProcessExit -FilePath $uExe -ArgumentList @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART') -TimeoutMs 60000 } catch {}
            }
        }
        if (Test-Path -LiteralPath $e2eUninstReg) {
            Remove-Item -LiteralPath $e2eUninstReg -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
    if (-not $KeepTemp -and (Test-Path -LiteralPath $tempRoot)) {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
}
exit 0
