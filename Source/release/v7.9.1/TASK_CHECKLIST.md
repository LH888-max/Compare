# v7.9.1 L2 补丁发布验收清单

- [x] 全可点击 UI 表面穷举盘点与永久自动化守卫：新增 `WindowTests::exhaustiveClickableUiAudit`，覆盖 12 大工作流满载真实样本 × 全部 13 个独立弹窗 + 2 个内联弹窗 × 全部 9 个 `SessionRulesDialog` 全子页签 × `SettingsDialog` 全 6 页签 × `HelpDialog` 全 5 页签 × 菜单与运行时浮层（浅/深双主题 × 100%/150% DPI，128×2 截图）
- [x] 5 项 P0 严重缺陷根治：深色模式 `FolderMergePage` 表格行背景重刷、PE 分组标题矢量 `Chevron` 图标替代微软雅黑 Bold 缺字豆腐块、`DropOverlay` 脱离 `QSplitter` 顶层渲染、`QTabBar::tabBarClicked` 主页切回当前标签、以及通过 minidump 定位的 `TextComparePage::~TextComparePage()` 焦点离开 `editingFinished` Use-After-Free 崩溃（10/10 连续压测零崩溃）
- [x] 10 大类 P1 视觉对比度、窄栏自适应与 150% DPI 精修：`QProgressBar` WCAG AAA 配色、`ResponsiveCommandBar` 分屏窄栏折叠、`ShellStatus` 统一 `ElidedStatusLabel` 自动省略、暗色 `dangerText`/`textDisabled`/`BinaryReportDialog`/`TextRulePresetsDialog` 对比度、`AppleProxyStyle` 全仓 `[取消][主操作]` 按钮顺序统一、`HomeSessionRail` 芯片折行省略、文件夹/表格规则弹窗 150% DPI 零溢流、`SettingsDialog` 格式表列宽与快捷键页标题字重、`ImageComparePage` 侧栏切换视口居中、`ArchiveComparePage` 列距与 `ToastWidget` 位置避让
- [x] 独立视觉复检清零：3 个独立只读视觉审计子代理首轮审看 154 张截图，独立复检子代理二轮+三轮审看 58 张修复截图，最终确认 **0 P0 / 0 P1**
- [x] 门禁、回滚必红与清洁构建封包：`gate.ps1 -Mode Full -OffscreenTests`、`gate.ps1 -Mode RevertCheck`、清洁构建真实窗口 67/67 CTest、`audit_install.ps1`、`package_release.ps1`（`Stage`/`Publish`/`FormalAudit`）、干净 PATH `verify_runtime.ps1`（CLI + 100%/150% 实窗 GUI）与真实样本回归全绿
