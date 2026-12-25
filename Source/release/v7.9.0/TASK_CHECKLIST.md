# v7.9.0 L2 发布验收清单

- [x] Batch 1（全 11 页 UI 统一与纯 Apple 精修）：统一单行紧凑工具栏、分 Tab `SessionRulesDialog`、20px 文本可点击元信息胶囊、100% `EmptyStateOverlay`、45+ `ToggleSwitch`、3 区 `DropOverlay`、13px 标签图标 + `●` 圆点、`formatregistry` 图标单源、图像侧栏可折叠与硬编码清零
- [x] Batch 2（纯本地高频闭环）：扩展 `Shift-JIS`/`Big5`/`EUC-KR`/`ISO-8859-1`/`UTF-32 LE/BE` 编码 + 无损 `Windows-1252` 写回守卫；文件夹 Flatten 平铺对比、外部文件夹安全复制/移动与 `SHOpenWithDialog`；`ExternalChangeBanner` 窗口切回外部修改检测横幅
- [x] Batch 3（纯 Qt Widgets Apple 主页与包体极致瘦身）：4 文件 QML 主页 1:1 重写为纯 Widgets（`HomePageWidget`/`HomeSessionRail`/`HomeSessionDetailCard`/`HomeDropZone`），彻底卸载 QML/QtQuick/D3D 依赖并移出 `vc_redist.x64.exe` 与压测工具，绿色包体瘦身 ~`-65%`
- [x] Batch 4（高阶交互、Win11 一级右键与全表面 UI 巡检）：文本双栏代码缩略图 `TextMinimapWidget`、主窗口同窗左右分屏 `SplitSessionView`、`AppxManifest.xml` `MinVersion` 修复与设置页 Win11 Sparse MSIX 一级右键卡片、原生刷新率滚动同步、全可点击 UI 表面 `auditWidgetTree()` 0 违规 + 100%/150% DPI 真字体视觉审验 0 P0 / 0 P1
- [x] 独立只读对抗审查清零：独立只读子代理覆盖全分支 `main..HEAD`（4 批次 136 文件），定位 20 项发现（2 P0 + 9 P1 + 9 P2），全部修复并固化回归单测
- [x] 门禁、回滚必红与真实样本高压复验：`gate.ps1 -Mode Full -OffscreenTests`、`gate.ps1 -Mode RevertCheck`、`check_refactor_ledger.ps1 -Mode All`（21/21 清零）、`test_real_samples.ps1 -Full -CleanPath` 与 `-Large` 全绿
- [x] L2 清洁发版流水线：同步 5 处版本号为 `v7.9.0`（`20261225_201500`）、清空 `_build`/`_install` 洁净构建 + `audit_install.ps1` + Inno Setup 单文件封包 + `FormalAudit` + 干净 PATH CLI/GUI（100%/150% DPI）复验
