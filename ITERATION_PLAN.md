# Compare 长期迭代计划

更新日期：2026-12-06 · 当前正式基线：**V5.7**（`Final_Releases/V5.07_20261206_163500`，全能本地对标里程碑已发布，汇总 V5.7 父子会话联动 + A5/A6 6 层架构与性能基线 + F2a 目录/多归档 + F3a 图像/表格/打印 PDF 总线）；下一推进阶段：**F4（桌面体验：多窗口、逐项差异调色盘、快捷键编辑器）**。

历史完整计划与原始日志已归档：[HISTORY_ITERATION_PLAN_20261129.md](Source/docs/iterations/HISTORY_ITERATION_PLAN_20261129.md)。

## 1. 产品目标与边界

- **目标**：先做到原 Beyond Compare 用户打开即可零学习完成本地比较、合并与同步；再以真实上百 GB 文件能力、更低内存、更快扫描与任务恢复实现超越。
- **范围**：聚焦本地文件、文件夹、表格、图片、归档、注册表导出、PE/版本、媒体标签、合并与同步；**不做**远程、FTP/SFTP/WebDAV、VFS、云存储和 VCS。
- **实现**：干净实现，自有代码与资源；流程门禁（L1 日常迭代 / L2 里程碑发布）以 [AGENTS.md](AGENTS.md) 为准，常规任务单回合推进，高风险架构变更先规划再执行。

## 2. 路线与当前进度

架构依据：[ARCHITECTURE_DIRECTION_20261014.md](Source/docs/ARCHITECTURE_DIRECTION_20261014.md) · 对标矩阵：[BEYOND_COMPARE_PARITY.md](Source/BEYOND_COMPARE_PARITY.md)

| 阶段 / 里程碑 | 主目标 | 门禁 | 状态 | 备注 |
| --- | --- | --- | --- | --- |
| A0–A3（V4.01） | 基线收口 + Binary/Hex Shell、任务层、有界结果 | L2 | 已发布 | `V4.01_20261015_000000` |
| A4 Text（V4.02） | Text 页面迁移 | L2 | 已发布 | `V4.02_20261129_192657` |
| A4 Folder（V5.0） | Folder 页面迁移 + 审查与反馈修复 | L2 | 已发布 | `V5.00_20261129_224114` |
| **A4-1 Table** | Table 页面迁入统一 Shell/Task/Result | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗 7/7 通过 |
| **A4-2 只读查看器** | `Picture`/`Archive`/`PE`/`Media`/`Registry` 迁入统一 Shell/Task | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗 UiTest 6/6 & WidgetTest 通过 |
| **A4-3 三方工作流** | `Text Merge`、`Folder Merge` 迁入统一 Shell/Task | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗 UiTest 7/7、MergeDialog & WidgetTest 通过 |
| **发布 V5.1** | A4 全工作流迁移收口 | **L2** | 已发布 | `V5.01_20261201_074415`（已打 Tag `v5.01`） |
| **发布 V5.2** | 2026 现代 Fluent UI（浅/深双主题 + Win32 DWM 标题栏 + `Qt6::Svg` 矢量图标 + 现代 QML 主页）+ 精简运行树 + Inno Setup 6 单文件安装包 | **L2** | 已发布 | `V5.02_20261201_171500`（已打 Tag `v5.02`；安装包 `Compare_V5.2_Setup_x64.exe` 约 48.6 MB） |
| **F1a-1 剪贴板比较** | 剪贴板直接比较（主页入口、新建菜单、左右/智能粘贴、文件+剪贴板混比、交换、另存与实时规则重比） | L1 | 已完成 (L1) | 47/47 CTest + QML lint + 100%/150% 实窗 `UiTest` 8/8 通过 |
| **F1a-2 三大对齐算法** | Standard（接近匹配）/ Myers O(ND) / Patience Diff / 不对齐 + 歪斜容差 + 绝不对齐差异行 + 规则面板/会话/CLI | L1 | 已完成 (L1) | 47/47 CTest + 100% 实窗 55/55 + 150% 实窗 8/8 通过 |
| **F1a-3 规则与不重要差异** | 行首/行中/行尾空白、换行符、注释、自定义正则、不重要差异蓝色着色与工具栏一键忽略过滤 | L1 | 已完成 (L1) | 47/47 CTest + 100% 实窗 55/55 + 150% 实窗 8/8 通过 |
| **F1a-4 三方合并手工对齐** | `Text Merge` 左侧/右侧到基准手工锚定对齐、撤销/清空与重算冲突 + 注释规则复用 | L1 | 已完成 (L1) | `test_textmerger` + 100%/150% `test_textmergedialog` + 150% `UiTest` 8/8 通过 |
| **发布 V5.3** | F1a 文本比较与合并高频能力里程碑（剪贴板比较、三大对齐算法、精细规则与不重要差异、三方合并手工对齐）+ 全简体中文安装包 | **L2** | 已发布 | `V5.03_20261201_222000`（当前基线，已打 Tag `v5.03`；全简体中文安装包 `Compare_V5.3_Setup_x64.exe` 约 48.6 MB） |
| **V5.4-1 表格彻底可用** | XLSX 合并单元格（左上角/展开双模式）+ 公式（缓存值/公式文本双模式）+ 左右独立异名工作表 + XLSX↔CSV 跨格式；HTML 多表/`rowspan`/`colspan`/多编码；CSV 引号容错；点亮表格 `仅差异`/`相同` 过滤与 HTML 差异报告 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% Windows 实窗（TableDialog/ResponsiveCommands/CompareWindow）全部通过 |
| **V5.4-2 中文编码打通** | 统一编码探测与无损回写（UTF-8 / BOM / UTF-16LE/BE / GB18030）接入文本比较/预览/编辑/合并、CSV/TSV、HTML；修复 ZIP 非 UTF-8 中文文件名（优先校验 UTF-8，否则按 GB18030/本地编码解码） | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% Windows 实窗（TextDialog/TextMergeDialog/CompareWindow）全部通过 |
| **V5.4-3 智能路由与 P1 清扫** | 右键菜单、命令行双文件、文件夹双击文件统一按 `formatregistry` 自动路由；文件夹可选包含隐藏文件与空目录；图像常规尺寸单次解码提速；修复 `.reg` 注释末尾 `\` 吞行 Bug | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% Windows 实窗（Folder/Image/Registry/CompareWindow）全部通过 |
| **发布 V5.4** | 实战可用性与历史 P0/P1 清剿里程碑（表格可用 + 中文编码 + 智能路由 + P1 性能/缺陷清扫） | **L2** | 已发布 | `V5.04_20261203_142500`（当前基线，已打 Tag `v5.04`；全简体中文安装包 `Compare_V5.4_Setup_x64.exe` 约 48.6 MB） |
| **V5.5-U1 2026 图标与视觉底座** | 全新去底板 Win11 Fluent 2 立体双面板应用图标（含 16/24/32px 精调版）+ Fluent 2 双态 SVG 图标集 + 2026 浅/深 Design Tokens（品牌湛蓝/柔天蓝 + 可选系统强调色 + 石墨炭黑）+ `Cascadia Mono` 字体栈；清零橙红 `×`、黄底箭头、亮橙选中条、`QGroupBox`、宽屏按钮拉伸、重复标题、Hex ASCII 重叠与右侧误黄 Bug | L1 | 已完成 (L1) | 47/47 CTest + QML lint + 100%/150% 实窗 UiTest 54/54 及受影响控件测试全部通过（`stderr=empty`） |
| **V5.5-U2 窗口骨架革命** | Win11 一体化标题栏（会话标签入顶栏 + Mica/Mica Alt，Win10 自动纯色降级 + 原生 Snap Layouts）+ 主菜单收为紧凑 `≡`（支持 `Alt` 唤出/设置常驻）+ 全工作流统一 2 层极简顶栏（顺带彻底清剿全部 P2 永久置灰僵尸按钮）+ 单层 26px 状态栏 + 默认启动进现代主页 | L1 | 已完成 (L1) | 47/47 CTest + QML lint + 100%/150% 实窗（默认 UiTest 54/54、U2 专项 26/26、ResponsiveCommands 与 8 个对话页套件）全部通过（`stderr=empty`） |
| **V5.5-U3-a 文本与合并视口升级** | 40px 平滑贝塞尔差异连接带（`DiffRibbon`）+ hover 轻量双向复制胶囊 + 共享多语言语法高亮器（C++/JS/Python/JSON/XML/Markdown/INI/SQL/Pascal，同步接入 `TextMergeDialog`）+ 轻盈可点击折叠分隔条 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗（`TextCompare`/`TextMerge`/`ResponsiveCommands`/`textViewport`）全部通过（`stderr=empty`） |
| **V5.5-U3-b 文件夹与表格视口升级** | `PairedResultView` 圆角状态胶囊徽标 + 文件夹矢量文件/文件夹图标 + 等宽对齐大小/时间列 + 文件夹底部日志抽屉默认收起与状态栏计数切换 | L1 | 已完成 (L1) | 9/9 受影响 CTest + 100%/150% 实窗（`Folder`/`Table`/`ResponsiveCommands`）全部通过（`stderr=empty`） |
| **V5.5-U3-c 图像与 Hex 视口升级** | 图像棋盘格透明底 + 实时卷帘滑块（Split Slider）/ 洋葱皮叠透（Onion Skin）/ 并排热力图三模式切换；Hex 8+8 字节分组参考线与 ASCII 联动选框、`DiffOverviewWidget` 圆角胶囊滑块精修 | L1 | 已完成 (L1) | 受影响 6/6 CTest + 100%/150% 实窗（`Image`/`Text`/`ResponsiveCommands`/`hexViewport`）全部通过（`stderr=empty`） |
| **V5.5-U4 主页、命令面板与设置页** | QML 主页动态强调色与 Hero 拖放区升级 + `Ctrl+K` 全局命令面板（`CmdPalette`）+ Win11 左侧导航轨五分区卡片式设置页（主题/强调色/经典菜单/默认启动页/等宽字体字号实时预览与持久化） | L1 | 已完成 (L1) | 47/47 CTest + QML lint + 100%/150% 实窗（`settingsScope`/`commandPalette`/`u2ShellSkeletonRegression`/`clipboardCompare`/`ResponsiveCommands`）全部通过（`stderr=empty`） |
| **发布 V5.5** | 2026 Win11 Fluent 2 现代旗舰版封版 | **L2** | 已发布 | `V5.05_20261205_194500`（已打 Tag `v5.05`；全简体中文安装包 `Compare_V5.5_Setup_x64.exe` 约 49.1 MB） |
| **V5.6-1 性能与拖拽丝滑化** | `apptheme` 令牌/字体/SVG 缓存化、`FolderResultModel` $O(N)$ 建树去卡顿、8 表去无界 `ResizeToContents`、`RowDifferenceOverview` 差异缓存、`HexViewWidget` 持久文件句柄、`ImageCompareDialog` 防抖去拷贝、`QSplitter` 6px 易抓热区与文本水平分栏、`FolderMergeDialog` 扫描/执行后台化 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗（Folder/Image/FolderMerge/Text/Responsive + UiTest 12/12）全部通过（`stderr=empty`） |
| **V5.6-2 P0 安全、快捷键与深色可读性** | 修复 `Ctrl+K` 冲突与顶栏搜索入口、`Ctrl+S` 优先保存活动文件、收窄 Binary 快捷键作用域、修复 `FolderMerge` 取消清空路径与脏标签保存确认、`qt_zh_CN` 加载与残余英文清零、5 视图深色背景与 3 弹窗原生边框补齐 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗（TextEdit/Registry/Archive/Executable/Media/Responsive + UiTest 7/7）全部通过（`stderr=empty`） |
| **V5.6-3 2026 主页重构与 BC 肌肉记忆** | 移除 `ModernNavigation.qml` 冗余第 3 顶栏、960px 居中平衡布局、左侧专注会话、补齐第 11 工作流、深色主按钮高对比、`CmdPalette` 透明圆角、28px 舒适行高、11 页回车重比、`Ctrl+W`/`Ctrl+Tab`/`Ctrl+R`/`Ctrl+L`、`Hex`/`PairedResultView` `Ctrl+C` 与右键菜单、干净态无缝拖放替换、切离 Binary 保现场 | L1 | 已完成 (L1) | 47/47 CTest + `QmlLint` 0 警告 + 100%/150% 实窗（`ResponsiveCommands` + `UiTest` 19/19）全部通过（`stderr=empty`） |
| **V5.6-4 内容下钻预览与安装包无缝升级** | 文件夹单侧双击打开内容、ZIP 条目临时解压下钻比较、文本就地采纳单差异块（`Ctrl+Z`/`Ctrl+S`）与窗格内 `Ctrl+F`/`Ctrl+G`、`Compare.iss` 自动检测并静默卸载旧版 + `[InstallDelete]` + `CloseApplications` + `.bfcworkspace` 关联 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗（Archive/Folder/Text/Image/Responsive + UiTest 12/12）全部通过（`stderr=empty`） |
| **发布 V5.6** | 丝滑体验、全链路安全与无缝升级里程碑封版（含旧版覆盖升级实测） | **L2** | 已发布 | `V5.06_20261206_140500`（当前基线，已打 Tag `v5.06`；全简体中文安装包 `Compare_V5.6_Setup_x64.exe` 约 49.1 MB，实测 V5.5→V5.6 自动静默卸载旧版升级与卸载全闭环 `RESULT=INSTALLER_UPGRADE_E2E_VERIFIED`） |
| **V5.7-1 父子会话绑定与子标签管理** | 文件夹双击打开建立父子会话绑定、子标签语义化文件名标题与悬停路径提示、同文件去重激活、父页刷新/关闭安全解绑 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗（`folderChildLifecycle`/`folderLifecycle` & `FolderDialog`，`stderr=empty`）全部通过 |
| **V5.7-2 子会话原地连续翻页导航** | 子会话内 `Ctrl+M` / `Ctrl+Alt+M` 原地切换父目录下一/上一差异或单侧文件（含跨类型原地换页与父行同步）、`Alt+Up` 返回父目录、脏编辑三态保护与 `Ctrl+K` 接入 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗（`UiTest` 5/5 & `Responsive`，`stderr=empty`）全部通过 |
| **V5.7-3 单侧孤立文件视觉与操作对齐** | 文件夹列表缺失侧真实留空不再重复画文件名、子会话 `Alt+Shift+R`/`Alt+Shift+L` 安全复制到对侧并前进、单侧文本斜线占位与全类型路由、文件夹右键常用入口 | L1 | 已完成 (L1) | 47/47 CTest + 100%/150% 实窗（`UiTest` 6/6、`FolderDialog`、`TextDialog`，`stderr=empty`）全部通过 |
| **发布 V5.7** | 全能本地对标里程碑封版（统一汇总 **V5.7** + **A5/A6** + **F2a** + **F3a** + 安装向导显式升级提示） | **L2** | 已发布 | `V5.07_20261206_163500`（当前基线，已打 Tag `v5.07`；全简体中文安装包 `Compare_V5.7_Setup_x64.exe` `51,709,066` 字节，211 运行文件，49/49 CTest `107.42s`，100%/150% 主窗 54/54 与响应式实窗全通过，clean-PATH CLI/100%/150% GUI 通过） |
| **A5 + A6** | CMake 6 层单向拆分与兼容层清退 + 零学习总验收 + 本机性能基线（4 GB / 5 万文件） | L1→L2 | 已随 V5.7 发布 | 6 层拆分+构建期守卫+30 非 UI PE 零越界+4 GB（1.15 GiB/s、130.1 MiB 峰值、4 ms 取消）与 5 万小文件（3,287/2,146 files/s、45 MiB 峰值、11 ms 取消）实测通过；记录见 [A5_A6_PLAN.md](Source/docs/iterations/A5_A6_PLAN.md) |
| **F2a 文件夹与多归档** | 目录树批处理、批量重命名（实时预览+冲突检测）、独立 HTML 差异报告（GUI/CLI）；多格式归档（TAR/TAR.GZ/TGZ/GZ/7z/RAR）只读比较、跨格式比对与条目下钻 | L1×3 | 已随 V5.7 发布 | 零新增外部 DLL/许可证污染，已并入 `V5.07_20261206_163500` 正式封包 |
| **F3a 表格与图片** | `Picture` 实时像素详情面板 + 忽略色/容差掩码；`Table` 单元格级差异详情 + 列显示/拖拽重排 + 快速过滤；统一打印与 PDF 导出总线（`PrintBus` + `Ctrl+P` / `Ctrl+K` 接入 5 大工作流） | L1×3 | 已随 V5.7 发布 | 49/49 CTest（`107.42s`，`test_printbus` `0.16s`）+ A5 守卫与 30 非 UI PE 零越界 + 100%/150% Windows 实窗全通过；已并入 `V5.07_20261206_163500` 正式封包 |
| **F4 桌面体验** | 多窗口、逐项差异调色盘、快捷键编辑器；Win11 顶层右键（`IExplorerCommand`） | L1×N → L2 | 规划中 | `IExplorerCommand` 需以安装器 + 受信任代码签名 / Sparse Package 为前置 |
| **Backlog（按需）** | 突破 64 MiB 文本编辑、选择级合并、`Text Patch`、`Registry` 本地 Hive、符号链接/ACL/字节级断点续传、XLSX 公式/写回、ZIP/7z 归档写回 | 按需立项 | 挂起 | 仅在真实需求明确且不拖慢主线时单独立项 |
| **超越实测** | 客户目标机真实 100 GB / 300 GB（非稀疏）串行 A/B、200% 大窗/Explorer 拖放、真人 5 秒迁移复核 | 现场实测 | 待真机数据 | V5.1/V5.2 后可与 F 并行 |

## 3. 验收与查证要点

- **查证顺序**：Beyond Compare 官方 [Gallery](https://www.scootersoftware.com/home/gallery) / [Feature List](https://www.scootersoftware.com/kb/feature_compare) / 帮助 → 已有 REA 文档（`Source/docs/research/`）→ Qt 6.8 与 Windows 官方文档 → 必要时小范围定向 REA 取证（不进入产品构建依赖）。
- **版本纪律**：每个 L1 目标验收通过后即刻 Git 提交并更新本表；每个 L2 里程碑发布后打 Git Tag，避免跨多轮堆积未提交变更。
- **界面底线**：菜单与快捷键一致、工作台不挤占正文、`760×520` 到最大化连续缩放不重叠、耗时任务实时进度可取消、100%/150% 实窗验证通过。
- **A6 零学习 8 项任务**（完成率 100%、关键命令无需口头提示、首次寻找中位时间 ≤ 5 秒）：新建/恢复文件夹比较 → 过滤展开打开差异文件 → 差异导航/复制/刷新 → 文本比较/编辑保存 → 三方文本合并 → 二进制跳转/搜索/编辑/报告 → 文件夹同步预览执行 → 工作区保存与恢复。
- **大文件与性能口径**：每个 L2 里程碑补充本机中规模基线（固定 4 GB 非稀疏文件与 5 万小文件目录，记录吞吐、峰值 Private Bytes 与取消延迟）以防架构重构退化；本机不建真实 100/300 GB 样本，不用稀疏文件或小文件外推，严格区分 `本机回归通过`、`已具备客户验证条件`、`客户真实大文件验证通过`。
