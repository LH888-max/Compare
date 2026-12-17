# 更新日志（Changelog）

本文件归档 **Compare 对比大师** 自 `V5.7` 至最新正式版的完整里程碑演进记录；未来路线规划见 [ITERATION_PLAN.md](ITERATION_PLAN.md)，各版性能实测数据见 [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md)。

---

## v6.5.0（2026-12-16 · 构建号 `20261216_110000` · Tag `v6.5.0`）

> 主题：**全库欠账与高危缺陷彻底清零 + 文本比较 / 三方合并 / 文件夹三大高频核心引擎与体验质变**

- **`v6.5.0-1`（全库迭代欠账与高危缺陷清零）**：
  - **表格**：底层 `captureGridCells` 与 UI 统一单一真源 `kMaxGridColumns = 512`（移除 64 列与 256 字截断）；主键/列规则 UI 统一 1-based 同时保持 `.bfcsession` 规范 0-based 兼容；网格多选 `Ctrl+C` 复制整块 TSV；非 XLSX 自动隐藏选表行；修复右侧改动单元格误染绿色。
  - **二进制**：统一普通与空隙合并绘制原语（修复默认视图首半字节 `A_` 不可见）、画布绘制 `◆ 书签`、新增 `00..0F` 列头、放宽 `HexInspectorBar` 防截断、修复 `Ctrl+Shift+P` 快捷键冲突。
  - **壳层 / 归档 / 图片 / 注册表 / 核心**：主页 `Enter`/`Space` 历史打开与深色筛选按钮修复；标签页显示当前文件名与补全右键；设置页开放系统全部等宽字体；双选右键改用命名 Windows 互斥锁；归档子树批量提取改为单次流式/单次 `tar.exe` 消除 $O(N^2)$；图片高倍缩放切最近邻像素视图 + 融合画布右键吸色；**修复 P0 级注册表补丁导出使用 96 字截断预览写盘**；修复 **P1 级 CLI 三方合并丢原编码/BOM** 与 **文本内存比对 `ignoreComments` 漏传语言**。
- **`v6.5.0-2`（文本比较视觉连贯性与编辑手感跃升）**：中心沟槽差异连接桥按视口裁剪绘制（滚出 1px 不消失）+ 点击选块；全视口所有可见修改行统一渲染高对比度字符级行内差异；实时编辑改为后台异步差量刷新根除打字全屏闪烁；补齐 `CRLF`/`LF` 换行可视化标志、可点击差异总览条与软换行视觉行高同步。
- **`v6.5.0-3`（三方文本合并引擎换血与 BC5 级可视化消解）**：将 `TextMerger` 从 64 行贪心窗口重写为 **Myers / Patience 算法**（任意跨度大块增删不失步，两方支持手工锚点）；输出窗格左侧新增左/中/右彩色来源归属条 + 沟槽点击切换采纳；三源窗格实现同步滚动、全篇差异着色、解除 1 MiB 截断、`Ctrl+F` 搜索、冲突汇总统计与“先右后左”采纳。
- **`v6.5.0-4`（文件夹“类资源管理器”核心引擎与交互跃升）**：目录行汇总子目录差异状态/文件数/总字节数并着色；左右栏中间新增 BC5 风格状态与同步方向脊柱列（`=` / `≠` / `→` / `←` / `×`）；升级为多线程并发枚举比对 + 渐进式流式显示；补齐子目录“设为基准文件夹”+ 可点击面包屑、跨侧拖拽复制/移动、`F2` 原地内联改名、右键快捷排除免全盘重扫；修复 `FolderMerge` 遇符号链接/目录联接整批报错、无过滤及 3 倍冗余读盘（单遍三方流式比较）。
- **`v6.5.0-5`（全量对抗审计 + L2 正式发布）**：独立只读审查清零 4 项 P1 与 2 项文案 P2；空树清洁构建 `507/507`、CTest `55/55`、QmlLint、`gate.ps1 -Mode Full & RevertCheck`（`300` 生产文件 `0` 豁免 `≤ 800` 行）、4 GB（`4.51s` / `907.8 MiB/s`）与 5 万小文件/侧（快速 `7.21s` / 精确 `10.76s`）基线复测、28 轮 100%/150% 物理实窗（`stderr=empty`）、Inno Setup 封包与 clean-PATH 验机全绿。

---

## v6.4.0（2026-12-14 · 构建号 `20261214_155000` · Tag `v6.4.0`）

> 主题：**插件化彻底解耦 + Beyond Compare 5 级全线交互体验重塑**

- **`v6.4.0-0` ~ `v6.4.0-1`（旧格式清零与架构插件化封口）**：废除 V1 `.bfcsession`、V1/V2 `.bfcworkspace` 与 `formatVersion == 1` 恢复日志双轨兼容；删除 `CompareWindow` 全部 `findChild` 路径回退并新增 `Shell_FindChildPath_Forbidden = 0/0` 守卫；将 `bfc_shell` 约 716 行硬编码工作流描述/校验/标题全部下沉至各业务模块 `workflowfactory` 注册表。
- **`v6.4.0-2`（Shell/主页 + 文本 + 文件夹核心交互重构）**：取消临时标签伪 `*` 与冗余关闭弹窗、切离运行中文本标签不再强杀、支持中键关标签与 `Ctrl+T`；**彻底删除 `TextEditDialog` 弹窗**，常规文件（≤ 8 MiB）默认统一进入主窗格实时编辑并默认显示“全部”视图与底部字符对齐详情；**修复文件夹右键“复制到右侧/左侧”方向接反 P0 缺陷**；补齐全部快捷键、右键菜单、规则自动重比与 `FolderMergeDialog` 拖放/跳转。
- **`v6.4.0-3`（二进制 / 表格 / 图片 / 4 类专业查看器交互齐平）**：Binary 首半字节反馈、350ms 动态重比不跳回 Diff #0 与连续替换；Table 网格 `F7`/`F8`/`Ctrl+F`/`ExtendedSelection` 与重比保持滚动；Image 180ms 防抖预览、800% 缩放与 0–100% 卷帘；4 类专业查看器统一 `Ctrl+F` 快滤与右键/列宽修复。
- **`v6.4.0-4`（L2 正式发布）**：空树构建 `497/497`、CTest `55/55`、`284` 生产文件 `0` 豁免、28 轮 100%/150% 物理实窗全绿。

---

## v6.3.1（2026-12-13 · 构建号 `20261213_180000` · Tag `v6.3.1`）

> 主题：**全库零老残留与架构彻底纯化专项**

- 删除 `taskframework.{h,cpp}` 双轨老执行器（全库统一 `AsyncTaskHost`）；`test_comparewindow_ui` 与 `test_responsivecommands` 接入 `BfcUiTestApp`；业务 UI/Shell 零散 `QSettings` 全部收口至 `settingsstore`。
- 6 个业务 UI 库内部头文件改为 `PRIVATE` + 工厂解耦，`Shell_ConcretePageTypeRefs`（`57→0`）与 `Shell_ConcretePageIncludes`（`11→0`）彻底清零。
- 拆解全部 24 个历史 `> 800` 行大文件，清空 `BFC_LEGACY_LINE_CEILINGS`（`24→0`），`286` 生产文件 100% `≤ 800` 行并完成 L2 正式发布。

---

## v6.3.0（2026-12-13 · 构建号 `20261213_160500` · Tag `v6.3.0`）

> 主题：**全能 BC5 深度超越与生产力飞跃**

- **`v6.3.0-1`（Text）**：标准 Unified Diff（`.patch`/`.diff`）导出与正反向应用向导（±50 行模糊偏移与冲突预览）、10 项不重要文本规则预设与内联差异降级、`F2`/`Shift+F2` 书签循环与手工对齐持久化。
- **`v6.3.0-2`（Folder）**：选中项/子目录 `Shift+F5` 局部增量刷新、可折叠子文件差异级联 HTML 报告、目录级多文件 `.patch` 导出、规则比较联动 JSON/XML/INI 结构化规范化与不重要正则。
- **`v6.3.0-3`（Binary + CLI）**：Hex 通配符掩码搜索（`??`）、`Alt+Left`/`Alt+Right` 偏移导航历史、`.bfcpatch` 二进制补丁导出/应用；CLI 支持 `--patch` 与 `--include-file-diffs`。
- **`v6.3.0-4`（L2 正式发布）**：空树构建 `455/455`、CTest `55/55`、性能基线复测与 26 轮 100%/150% 物理实窗全绿。

---

## v6.2.0（2026-12-11 · 构建号 `20261211_110000` · Tag `v6.2.0`）

> 主题：**基于模块化新底座的四大 BC5 护城河超越专项**

- **`v6.2.0-1`（Text 对齐实时编辑）**：落地 `TextAlignMap` 与 `TextAlignController` 实现虚拟占位行映射、斜线底纹、300ms 异步重比与编辑期筛选；拆分 `foldercomparedialog.cpp`（3516 行→7 文件）。
- **`v6.2.0-2`（Table 真双栏网格与 `.xlsx` 原位写回）**：新增保留多工作表与格式的 `.xlsx` 单元格/整行写回与默认 `TableGridView` 双栏电子表格网格；拆分 `tablecomparedialog.cpp`（2092 行）。
- **`v6.2.0-3`（Picture 专业视觉检视）**：多尺度自动像素对齐、有界 EXIF/ICC 元数据差异面板、单侧独立旋转/翻转与自动闪烁（Flicker）模式；拆分 `imagecomparedialog.cpp`（2116 行）。
- **`v6.2.0-4a / 4b`（债务清零 + 模板掩码 + 4 查看器深度升级）**：核心 `QSaveFile` 债务 `18/18` 清零；新增按工作流会话默认模板与自定义文件格式掩码；Archive 安全树形提取、PE 深度导出表与离线只读 Authenticode 证书解析、Media 内嵌封面并排对比、Windows 注册表树只读快照对比（`reg://`）。
- **`v6.2.0-5`（L2 正式发布）**：空树构建 `432/432`、CTest `52/52`、性能基线刷新与 26 轮物理实窗全绿。

---

## v6.1.1（2026-12-09 · 构建号 `20261209_144500` · Tag `v6.1.1`）

> 主题：**架构清债与机械棘轮守卫收口（Arch-1 ~ Arch-6）**

- `CompareWindow` 全面切至 `IWorkflowPage*`，拆分 `comparewindow.cpp`（5683→多域文件）与 `textcomparedialog.cpp`（6837→多域文件）。
- 全部 11 类工作流从裸 `QThread` 子类迁至 `AsyncTaskHost`，写盘统一收口至 `AtomicDocumentWriter`，用户设置收口至 `settingsstore`。
- 拆分 `bfc_io` 层与 `Source/tests/{t1_core,t2_ui,t3_shell}/`，抽离 `Source/cmake/legacy_guards.cmake` 机械守卫并完成 L2 发布。

---

## v6.1.0（2026-12-09 · 构建号 `20261209_124000` · Tag `v6.1.0`）

> 主题：**二维模块化架构与测试底座落地、全量 P1 清零及 BC5 高频差距补齐（含 `v6.0.1` 缩放热修）**

- 建立 `Source/ui/{kit,binary,text,folder,table,image,viewers,shell}/` 8 模块库（A5 + A6 双隔离）、`bfc_ui_test_support` 沙箱测试底座与 `IWorkflowPage` / `PreferencesBus` / `AsyncTaskHost` / `AtomicDocumentWriter` 四大底座；全量接通 13/13 项自定义快捷键与全局 `Ctrl+滚轮` 缩放。
- 废除共享 `binaryPage_` 拆出独立 `BinaryComparePage`（增删字节虚拟空隙对齐、选区一键复制合并、内联查找栏）；Table 原编码无截断 CSV 写回；Folder 拆出 `FolderFilterBar` 与打通 `FolderMerge ↔ TextMerge` 回传闭环；Text 落地 14 语言跨行状态机词法扫描器、独立 `TextFindBar` 与动态 `QTextBlock` 三方合并冲突区间。

---

## v6.0.0（2026-12-07 · 构建号 `20261207_152000` · Tag `v6.0.0`）

> 主题：**全库历史遗留清扫、结构化配置比对、两方直发合并与开源就绪（SemVer 统一）**

- 完成全库三路遗留审计清理，统一 SemVer 2.0 版本号；Hex 紧凑 16 列排版与全局缩放；JSON/XML/INI 结构化配置预处理比对；两方文本比较直发合并与空基准两方合并；主窗口多屏几何记忆；补齐 GPLv3 `LICENSE`、`CONTRIBUTING.md`、GitHub Actions CI 与性能基线刷新。

---

## V5.8 – V5.9（2026-12-06 ~ 2026-12-07 · Tag `v5.08` / `v5.09`）

- **V5.8（`v5.08`）**：修复 V5.7 审查定位的全部 **100 项缺陷（14 P0 + 52 P1 + 34 P2）** 与 2026 品牌文案焕新；Folder 较新/较旧、快滤、规则内容比对与逐项冲突裁决；Text 底部逐字对齐条、`Ctrl+H` 替换与编码转换；Picture 缩放平移/像素偏移/XOR/单通道；Hex 独立标签现场与 Data Inspector；资源管理器双选直比、多窗口、会话分组、命令面板（`Ctrl+K`）、差异调色盘、快捷键编辑器与 11/11 打印/CLI `--report`。
- **V5.9（`v5.09`）**：移除常驻经典菜单栏；Folder 归档原地展开、`.bfcsnap` 快照与独立 Folder Sync 卡片；Text 移动块检测、等价替换与 `.docx`/`.pdf` 纯文本提取对比；Table 可编辑电子表格视图与列映射；PE 导入/导出表与签名、Registry 相同项与 `.reg` 补丁、Archive 树形视图与 4 查看器统一快滤。

---

## V4.0 – V5.7（历史基线归档）

- 对应源码与历史记录由 Git Tag（`v5.01` ~ `v5.07`）永久留存；`V5.7` 确立了 6 层无 UI 核心架构、49/49 CTest、100%/150% 物理实窗与 4 GB / 5 万文件本机性能基线。
