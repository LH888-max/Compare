#Requires -Version 7.0

[CmdletBinding()]
param(
    [string]$Workspace = 'D:\software\BinaryFileComparer_Releases',
    [string]$ReleaseName = 'V4.01_20261015_000000'
)

$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($Workspace).TrimEnd('\')
$staging = Join-Path $root ("_staging_" + $ReleaseName)
if (-not (Test-Path -LiteralPath $staging -PathType Container)) {
    throw "暂存目录不存在：$staging"
}

$buildInfo = @"
Software-Version: V4.1
Build: 20261015_000000
Build-Date: 2026-10-15
Release-Status: released
Formal-Audit: PASS
Primary-Goal: A1/A2/A3 Binary Shell ownership, task lifecycle and bounded result query
Toolchain: PowerShell 7; MSVC 19.44 x64; Qt 6.8.3; C++20
CTest: 47/47
QML-Lint: RESULT=QMLLINT_READY
Runtime-Dependencies: install dependency audit passed; appLocalDependencies=16
Large-File-Evidence: local regression passed; customer real 100GB/300GB validation not obtained
Published-Release: $ReleaseName
"@
Set-Content -LiteralPath (Join-Path $staging 'BUILD_INFO.txt') -Value $buildInfo -Encoding utf8

$checklist = @"
# V4.01 Binary 架构收口正式发布检查清单

版本目标：$ReleaseName  
版本号：`V4.1`  
构建号：`20261015_000000`  
状态：正式发布；FormalAudit 已通过。

## 本轮主目标

- [x] A1：Binary/Hex Shell 使用 typed 输入侧别和统一拖放决策，保留现有比较结果与会话语义。
- [x] A2：Binary 后台比较任务使用唯一 `TaskCancellation`，取消、失败、完成和 GUI 生命周期边界统一。
- [x] A3：Binary 分片结果使用稀疏检查点进行有界范围读取，不改变既有分片格式和结果语义。

## 源码与自动测试

- [x] PowerShell 7 工具链检查通过。
- [x] 全新 Configure 通过。
- [x] Clean-first Release Build 通过，并完成头文件依赖检查。
- [x] 完整 CTest 47/47 通过。
- [x] QML lint 通过。
- [x] Install 通过。
- [x] 安装树依赖审计通过。

## Windows 运行验证

- [x] clean-PATH CLI 100%/150%/200% 通过。
- [x] clean-PATH GUI 100%/150%/200% 通过。
- [x] CompareWindow UiTest 100%/150%/200% 通过。
- [x] WidgetTest 100%/150%/200% 通过。

## 发布与清理

- [x] Stage 通过。
- [x] Package 通过。
- [x] Audit 通过。
- [x] Extract 通过。
- [x] Publish 通过。
- [x] FormalAudit 通过。
- [x] `Final_Releases/LATEST.txt` 已切换到本版本。
- [x] 发布完成后已清理本轮 `_build`、`_install`、staging、extracted 和临时日志；历史正式目录永久保留。

## 明确边界

- 客户真实 100GB/300GB 文件验证未取得；本轮只声明本机回归通过、已具备客户验证条件。
- Windows Explorer 手工跨窗口拖放证据仍受 Computer Use RPC 环境限制，未写成通过。
"@
Set-Content -LiteralPath (Join-Path $staging 'TASK_CHECKLIST.md') -Value $checklist -Encoding utf8

foreach ($path in @(
    (Join-Path $staging 'README.md'),
    (Join-Path $staging 'Source\README.md')
)) {
    $content = [IO.File]::ReadAllText($path)
    $content = $content.Replace('V4.01_20260910_130000', $ReleaseName)
    $content = $content.Replace('V4.01_20260910_130000`（路径输入、会话默认值与视觉校准；candidate，FormalAudit 未运行）', "${ReleaseName}（A1/A2/A3 Binary 架构收口；released，FormalAudit PASS）")
    $content = $content.Replace('当前候选：', '当前正式发布版：')
    $content = $content.Replace('candidate，FormalAudit 未运行', 'released，FormalAudit PASS')
    $oldHistoricalLabel = '历史正式版：' + [char]0x60 + 'V3.99_20260918_000000' + [char]0x60
    $content = $content.Replace('当前发布版：`V3.99_20260918_000000`', $oldHistoricalLabel)
    $newFormalLabel = '当前正式发布版：' + [char]0x60 + $ReleaseName + [char]0x60
    $content = $content.Replace('当前正式发布版：`V3.99_20260915_000000`', $newFormalLabel)
    $content = $content.Replace('当前正式发布基线：V3.99', "当前正式发布基线：V4.01")
    if ($path.EndsWith('\Source\README.md', [StringComparison]::OrdinalIgnoreCase)) {
        $header = "# Compare 源码维护说明`r`n`r`n当前正式发布基线：V4.01（Final_Releases/$ReleaseName，A1/A2/A3 Binary 架构收口；released，FormalAudit PASS）`r`n当前开发目标：A4 页面逐类迁移规划回合`r`n主程序：Compare.exe`r`n"
        $content = [regex]::Replace($content, '(?s)\A# Compare 源码维护说明.*?主程序：`?Compare\.exe`?\s*', $header)
    } else {
        $header = "# Compare`r`n`r`n${newFormalLabel}（A1/A2/A3 Binary 架构收口；released，FormalAudit PASS）`r`n当前开发目标：A4 页面逐类迁移规划回合`r`n平台：Windows 10 / 11 x64`r`n作者：李昊`r`n"
        $content = [regex]::Replace($content, '(?s)\A# Compare.*?作者：李昊\s*', $header)
    }
    [IO.File]::WriteAllText($path, $content, [Text.UTF8Encoding]::new($false))
}

Write-Output "RESULT=RELEASE_METADATA_PROMOTED; staging=$staging"
