# Compare 对比大师 — 迭代总计划（V5.7 → v6.0 → v6.1 → v6.2 → v6.3 → v6.3.1 → v6.4.0 → v6.5.0 → v6.6.0–v6.8.0）

更新日期：2026-12-16 · 产品名：**Compare 对比大师**（可执行文件、CLI 与持久化契约保持 `Compare` 兼容） · 当前基线：**v6.5.0**（`Final_Releases/v6.5.0_20261216_110000`，Tag `v6.5.0`） · 工程规则：[AGENTS.md](AGENTS.md)

## 1. 产品定位与边界

- **目标**：立足本地文件/文件夹比较、合并与同步，**先清零已发现的高危源码隐患与 2026 产品文案/体验割裂，再补齐高频日常体验与专业深度能力，最终以大文件流式性能与现代 Fluent 体验超越 Beyond Compare 5 / WinMerge / FreeFileSync**。
- **范围**：本地文件、文件夹、表格、图片、归档、注册表导出、PE/版本、媒体标签、三方合并与文件夹同步；**不做**远程、FTP/SFTP/WebDAV、VFS、云存储和 VCS。
- **底线**：保护 >100 GB 有界流式内存边界、统一现代纯净 v3 会话/工作区格式（零旧版双轨包袱）、回收站安全删除与 100% 面向用户的自然简体中文界面；所有产品代码与资源 100% 自研。

---

## 2. 第一阶段：源码 Bug 清零专项（L1×4，优先执行）

> 目标：彻底解决 V5.7 全库代码审查定位的 **100 项真实缺陷（14 个 P0 + 52 个 P1 + 34 个 P2）**，每项 P0/P1 均配防回归自动测试，筑牢商业级底座。

| 批次 | 范围 | 清零目标 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **Fix-1** | **Folder / Sync / Merge** | 修复 **4 个 P0**（驱动器根 `E://` 双斜杠绕过安全守卫、`MoveFile` 崩溃遗弃与等长跳过覆盖、手动操作/子复制缺 TOCTOU 快照、`FolderMerge` 脏输入框与隐藏文件漏检）+ **8 个 P1**（暂停/恢复/取消丢唤醒死锁、Windows 仅改大小写重命名失效、空目录瘫痪同步与空白行、`FolderMerge` 吞读错与全跳过报错、右键重命名误改旧选中行、自动重比冲掉报错、Journal 2 MiB 限与 $O(N^2)$ 重写、`logView_` GUI $O(N^2)$ 卡死）+ 同文件 4 个 P2 | L1 | 已完成 |
| **Fix-2** | **Text / TextMerge / Codec** | 修复 **4 个 P0**（中心沟槽复制截断超 240 字并插错行、默认对齐 32 位 `int` 溢出越界、`TextMergeDialog` 报错 UAF 崩溃、无尾换行拼行破坏冲突检测）+ **11 个 P1**（Mode 2→3 `removeFirst()` $O(N^2)$、合并丢编码/BOM 与 CRLF、CRLF 冲突跳转漂移、`UseBoth` 缺换行、`neverAlignDiffs` 断对齐、取消/完成竞态卡死、滚动条 `int` 溢出、`--` 误杀 C++/JS、CR-only 未分行、CSV 导出写 HTML、`TextEditDialog` EOF 丢换行）+ 同文件 9 个 P2 | L1 | 已完成 |
| **Fix-3** | **Binary / Hex / Shell / CLI / 2026 品牌与文案焕新** | 修复 **1 个 P0**（Hex 外部截断崩溃）+ **19 个 P1**（`filecomparer` 64 MiB 磁盘 I/O 放大、`BinaryReportDialog` 析构 UAF、`HexViewWidget::saveEdits` 缺外部修改检测、`CompareThread` 丢异常摘要、Binary/Search/Replace 英文错误直出、`dem::extractData` 块边界回卷、`CompareWindow` 共享 `binaryPage_` 关闭残留与幽灵定时器、`openTextOffsets` 被 `resetBinary()` 清空、`clearOpenSessions()` 漏清 `activeBinId_`、浏览/互换/拖放静默丢 Hex 编辑、`FolderMergeDialog` 漏接取消/关闭死循环、脏子会话切换锁死、`setRunning(false)` 覆写禁用格式、`openSession()` 64 标签满后覆写当前页、`Compare.iss` 非管理员跳过 HKLM 却报已卸载、`printbus` 非原子写 PDF 占用误报成功、`ModernNavigation.qml` 单向绑定断裂与失效会话显示 `undefined`、CLI XLSX Ctrl+C 时序、`taskframework` UAF/数据竞争）+ 同文件 16 个 P2 + **2026 产品焕新**：升级界面与安装包品牌名为 **Compare 对比大师**；重写 `HelpDialog` 为 3 页清爽用户向（去 V2/V3 工程自白与“未验证”废话）；清洗全界面过时菜单/提示（去掉“HTML 单表”“Qt 解码器”“工作台”“原子/流式”等开发者术语及设置页重复“手动指定：是”，同步更新快捷键参考、Archive 提示与 CLI 帮助） | L1 | 已完成 |
| **Fix-4** | **Image / Table / Archive / Media / PE / Registry** | 修复 **5 个 P0**（EXIF 90°/270° 旋转漏比与预览歪斜、短 `"ID3"` 越界读、MP4 嵌套 `udta` 栈溢出、TAR 64 位整数溢出与 base-256 截断、GB18030 `|` 切坏多字节汉字）+ **14 个 P1**（Image 打印/PDF 菜单置灰、32M–64M px 撞 128 MiB 上限与 >64M px 主线程解码、索引色 `QPainter` 失败、Registry 无界 `readLine()` 与续行 $O(N^2)$、96 字截断丢状态高亮、重复键假 diff 与无 BOM UTF-16LE、多段 GZIP 截断、`QZipReader` 缺 ZIP64/GBK 解压、ID3v2 扩展头与 `COMM` 语言码偏移乱码、PE/Media `仅显示差异` 菜单死键、后台 `QThread` 调 `QTextDocument::setHtml()`、手动输入 `.xlsx` 拒绝比较、XLSX 转 TSV `\n→\r\n` 假差异、Model 重置前先清 `QVector`）+ 同文件 5 个 P2 | L1 | 已完成 |

> 注：Fix-1 ~ Fix-4 全部通过 49+ CTest 与 100%/150% 实窗验收后，再决定立即发一版高稳定里程碑或顺接进入 V5.8。

---

## 3. 第二阶段：竞品超越迭代（V5.8 → V5.9 → V6.0）

### V5.8 — 高频痛点清零与核心交互升级（L1×6 → L2 里程碑发布）
| 批次 | 主题 | 核心交付 | 状态 |
| --- | --- | --- | --- |
| **V5.8-1** | Folder 较新/较旧、规则内容比对与同步冲突裁决 | 修复时间戳早退跳过内容比对；区分 `LeftNewer`/`RightNewer` 颜色与过滤；顶部实时文件名快滤框；夏令时 1h 忽略；Touch 改时间；基于文本规则的内容比对；同步预览支持逐项裁决（左/右/跳过）不再单冲突锁死全量同步。 | 已完成 |
| **V5.8-2** | Text 底部详情栏、主窗替换与编码转换 | 底部 `Text Details` 升级为全宽可滚动、红蓝字符高亮对齐栏；主窗 `Ctrl+H` 查找替换与正则；暴露 Undo/Redo；保存支持转换 `UTF-8 / UTF-16 / GB18030` 与 `CRLF / LF`；多行块支持单行/选区复制。 | 已完成 |
| **V5.8-3** | Picture 缩放平移与像素偏移微调 | `Ctrl+滚轮` 缩放与拖拽平移；卷帘/洋葱皮联动缩放平移；X/Y 像素偏移微调（±1px/±10px/归零）；Mismatch 强度图 / XOR 模式；R/G/B/A 单通道切换；复制图像到剪贴板。 | 已完成 |
| **V5.8-4** | Hex 独立标签现场与专业编辑 | 取消共享 `binaryPage_`，每标签独立实例与现场；多字节拖选/`Shift+方向键`、粘贴、ASCII 栏编辑；底部 Data Inspector 数值解码；同长度原位覆写快路径。 | 已完成 |
| **V5.8-5** | 右键双选直比、多窗口与会话分组 | 资源管理器选中 2 个文件/目录直接对比（保留两步法）；`Ctrl+N` 新建独立窗口与标签拖出新窗口；主页会话文件夹分组；全局命令面板（`Ctrl+Shift+P` / `Ctrl+K`）。 | 已完成 |
| **V5.8-6** | 调色盘、快捷键编辑器与打印/CLI 全覆盖 | 设置页新增逐项差异调色盘与快捷键编辑器（冲突检测+重置）；`PrintBus` 补齐剩余 6 类工作流达 11/11 全覆盖；CLI 统一支持 `--report *.html`。 | 已完成 |

### V5.9 — 专业深度超越（L1×4 → L2）
- **V5.9-1**（已完成，`79edf1f`）：移除常驻经典菜单栏与空菜单项；Folder 归档原地展开（`.zip`/`.tar`/`.7z`/`.rar`）、带 CRC32 的 `.bfcsnap` 目录快照、独立 Folder Sync 主页卡片（支持覆盖前版本化备份）。
- **V5.9-2**（已完成，`61022a8`）：Text 移动代码块检测、等价替换规则、`.docx`/`.pdf` 只读纯文本提取对比、`FolderMergeDialog` 冲突行双击直达三方 `TextMergeDialog`。
- **V5.9-3**（已完成，`113d103`）：Table 真正可编辑电子表格视图（列级跨名映射、每列独立类型/容差、单元格编辑与 CSV 写回）。
- **V5.9-4**（已完成，`03955d9`）：PE 导入/导出表与数字签名、Registry 相同项与 `.reg` 补丁导出、Archive 树形视图与加密包提示、4 个只读查看器统一快滤框。
- **V5.9 L2 发布收官**（已完成，`V5.09_20261207_132000`，Tag `v5.09`）：清洁全量构建 353/353 → 49/49 CTest / QmlLint / 依赖审计 / 100%&150% 实窗 → 打包发布 `V5.09` → 打 Tag `v5.09` → 分支整理并推送所有提交与 Tag 至远程仓库。

### v6.0.0 — 全库历史遗留清扫、旗舰体验打磨与开源就绪（SemVer 统一，L1×5 → L2，已完成发布）
- **v6.0.0-0（已完成，`0109b3b`）**：全库三路遗留审计与清理（12 个 `QThread` 析构守卫、TAR/注册表/共享打开/PDF 临时文件修复、死代码与英文报错清除）、SemVer 2.0 统一、Hex 紧凑 16 列排版与全局 `Ctrl+滚轮` 缩放、设置页自定义快捷键与差异调色盘真正接通生效。
- **v6.0.0-1（已完成，`e4fce08`）**：JSON / XML / INI 结构化配置预处理比对（含自动识别与畸形文件安全回退中文提示）。
- **v6.0.0-2（已完成，`7bd8c88`）**：两方文本比较直发合并输出、空基准两方合并引擎与源窗格选区级局部采纳。
- **v6.0.0-3（已完成，`da72f38`）**：主窗口几何记忆与多屏校验、文本比较接入差异调色盘、补齐 GPLv3 `LICENSE`、`CONTRIBUTING.md`、`.github/workflows/ci.yml` 与 `THIRD_PARTY_NOTICES.md` 更新。
- **v6.0.0-4（已完成，`v6.0.0_20261207_152000`，Tag `v6.0.0`）**：本机 4 GB 非稀疏流式（`6.56s` / `624.6 MiB/s` / `258.4 MiB` 峰值）与 5 万文件/侧目录树（快速 `5.14s` / `9,738 files/s`，精确 `11.54s` / `4,334 files/s`）刷新 [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md)，完成全量 L2 验证封包、打 Tag `v6.0.0` 并推送双远程仓库。

### 架构与测试顶层升级目标（V3 定型版）

> 详见 [AGENTS.md](AGENTS.md)：
> 1. **软件架构（二维矩阵 + 五大底座）**：保留 `Source/src/` 纵向 5 层无 UI 核心库（A5 守卫），将全部界面源码物理迁入 `Source/ui/{kit,binary,text,folder,table,image,viewers,shell}/` 并拆分为 8 个独立 CMake 目标，通过 **头文件物理隔离 + CMake A6 横向链接守卫** 根治乱耦合与巨型文件；同步落地 `AsyncTaskHost`、`AtomicDocumentWriter`、`IWorkflowPage`、`PreferencesBus` 四大代码底座，彻底消除共享 `binaryPage_` 并发串台与散落手写高危逻辑。
> 2. **测试架构（四层金字塔 + 真实环境沙箱 `bfc_ui_test_support`）**：所有 UI 测试统一接入 `BfcUiTestApp`（自动隔离 `QSettings` 临时 INI 沙箱、挂载真实全局 QSS 与应用字体、运行 11 页面通用 `verifyWorkflowPageContract` 合规断言），拆分 6234 行的 `test_comparewindow.cpp` 巨石测试，并修复 GitHub Actions Windows CI 与 `verify_runtime.ps1` 硬编码路径断层。

### v6.1.0 — 二维架构与测试底座落地、全量 P1 清零及 BC5 高频差距补齐（L1×4 → L2，含 v6.0.1 热修）

| 批次 | 模块归属 | 核心架构落地、P1 修复与 BC5 差距补齐 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.0.1 热修** | `bfc_ui_kit` + 全工作流 | 移除全局 `QWidget` QSS 字号锁死（交回 `QApplication::setFont()`），修复 `Ctrl+滚轮` 与设置页等宽字号失效；全 11 类工作流接入联动缩放并补齐真实 QSS 回归单测（`489ba31`，随 `v6.1.0` 统一封包推送）。 | L1 | 已完成 |
| **v6.1.0-1** | **软件与测试底座重构**<br/>`Source/ui/*` / `bfc_ui_kit` / `bfc_shell` / `bfc_ui_test_support` | 1. **物理目录与 CMake 二维拆库**：通过 `git mv` 将 UI 文件迁入 `Source/ui/{kit,binary,text,folder,table,image,viewers,shell}/`，建立 8 个 UI 静态库与 A5+A6 头文件/链接双向守卫；<br/>2. **测试底座与 CI 修复**：建立 `bfc_ui_test_support`（`QSettings` 沙箱隔离 + 真实 QSS/字体挂载 + `verifyWorkflowPageContract` 通用套件），改造现有模块 UI 单测接入底座；修复 `verify_runtime.ps1` 硬编码 `C:\Qt` 与 `.github/workflows/ci.yml` `offscreen` CTest 兼容；<br/>3. **统一底座与全局 P1 清零**：落地 `IWorkflowPage`、`PreferencesBus`、`AsyncTaskHost` 与 `AtomicDocumentWriter`；修复切主题调色盘串台、等宽字体不热刷、多窗口不广播，**全量接通 13/13 项快捷键**；统一补齐 `Image`/`Table`/`Folder`/`Text` 漏存的 `sessionState()` 与运行态禁用，修复 `Image` 偏移画布裁切、`formatregistry` 路由误判（`.html` 误进表格、异后缀文本误落二进制），清零全库（含 `commandline.cpp`）内部术语。 | L1（全量） | 已完成 |
| **v6.1.0-2** | **二进制模块独立与 BC5 升级**<br/>`bfc_ui_binary` | 1. **废除共享 `binaryPage_` 并发隐患**：从 `comparewindow.cpp`（8811 行）完整剥离独立 `BinaryComparePage` + `HexSearchBar` + `HexInspectorBar`（每标签独立实例与独立比对/搜索线程，消除多二进制标签并发串台，根治 `closeEvent` 漏检后台二进制标签修改，宿主缩减 3244 行）；<br/>2. **对标 BC5 Hex 核心升级**：支持**增删字节虚拟空隙对齐渲染**与**对侧内存未保存修改实时联动**（取消 `paintEvent` 每帧开磁盘文件）；新增**选区/差异块一键左↔右复制合并**与**内联查找栏**（取代双弹窗）；修复 `Up`/`Down` 光标导航、关闭上限后的磁盘空读 I/O，持久化 Hex 字号/列宽/ASCII 偏好，补齐独立 T2 单测 `test_binarycomparepage`。 | L1（`binary` + `shell`） | 已完成 |
| **v6.1.0-3** | **目录与表格安全及 BC5 补齐**<br/>`bfc_ui_folder` / `bfc_ui_table` | 1. **Table 数据安全清零（P1）**：接入 `AtomicDocumentWriter` 原编码（UTF-8/GBK/GB18030/UTF-16）CSV 单元格写回，读取原始完整字段与映射后真实物理列（根治 96 字截断写回、错列与 GBK 乱码），修复列数不等时表头对齐失效；<br/>2. **Folder / Sync / Merge 闭环**：原子收口 `entries_`/Model 更新（修复单文件 `ReadError` 脱节）；修复 Sync 下拉框回调自析构 UAF、硬编码 `2000ms` 容差与空目录跳过；拆出独立 `FolderFilterBar`（支持 `node_modules`/`.git` 目录段匹配与枚举剪枝、内置忽略预设、过滤历史持久化）；目录快照与 FolderMerge 扫描/复制全部改走 `AsyncTaskHost` 后台可取消任务；归档/快照虚拟路径双击自动解压临时只读文件直开比对；开放规则比较子项与“选较新/选孤立”；通过 `bfc_shell` 强类型协议打通 **Folder Merge ↔ Text Merge 完整回传闭环**（带 `outputPath`、`Merged` 状态、非空目录确认、多选批量裁决与筛选栏）。 | L1（`folder` + `table`） | 已完成 |
| **v6.1.0-4** | **文本与三方合并对标 BC5 升级**<br/>`bfc_ui_text` | 1. **词法下沉与查找组件抽离**：在 `bfc_algorithms` 建立统一跨行状态机词法扫描器（同时驱动语法高亮与语言感知“忽略注释”，修复 `Plain` 误落 `Pascal` 分支、补齐跨行块注释及 YAML/Shell/PS1/CMake），抽离独立 `TextFindBar` 为 `textcomparedialog.cpp` 减负；<br/>2. **Text Compare 精细体验**：修复查找右侧失焦与视图行号误报，补齐双侧/整词/匹配计数、**同行多处字符差异跳转**与 **JSON/XML/INI 结构化状态标识及一键规范化导出**；<br/>3. **Text Merge 对标 BC5 重塑**：以动态 `QTextBlock` 区间标记替代静态字节偏移（手改不再破坏剩余冲突导航），`QTextCursor` 局部替换保留完整 `Ctrl+Z` 撤销栈，绑定 `outputPath` 一键 `Ctrl+S`，三源窗格补齐行号与随冲突跳转联动滚动。 | L1（`text`） | 已完成 |
| **v6.1.0-5** | **宿主测试拆分、CI 绿灯与 L2 正式发版**<br/>全模块 L2 | 将 `test_comparewindow` 按专题拆分为模块化文件并新增独立 `test_shell_e2e` 套件（跨工作流 `FolderMerge ↔ TextMerge` 全链路、后台多标签未保存关闭拦截、13/13 快捷键真实触发与多窗口广播、11 类页面契约）；执行清洁全量构建（`399/399`）、完整 CTest（`51/51`，含 A5/A6 双向守卫）、QmlLint、依赖审计（211 文件）、100%/150% 实窗回归（主窗各 `55/55` + 8 模块 16 轮，全部 `stderr=empty`）、Inno Setup 封包（`v6.1.0_20261209_124000`，零 ZIP）与 clean-PATH 验机；补齐 `README.md` 精简英文摘要与 `Source/release/v6.1.0/` 发行说明，打 Tag `v6.1.0` 并推送 GitHub + Gitee 双远端。 | L2 | 已完成 |

### v6.1.1 — 架构清债与底座彻底收口（基于 `v6.1.0` 全库架构审查报告，先清零遗留旧路径与守卫再入 v6.2.0）

| 批次 | 整改项 | 清零目标与机械守卫 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **Arch-1** | **P0-1 Shell 全面契约化** | `CompareWindow` 全面切到 `IWorkflowPage*`（缓存 `OpenSession::contract`），删除 `*CancelButton` 扫描、字符串 `static_cast`、平行接口 `TextPageContract` 与重复的 Text 会话序列化（单源化 `textLeftInputOrigin`/`textRightInputOrigin`）；新增 Shell 源码 CMake 守卫与全 12 工作流 **Shell 保存→加载** 逐字段往返 T3 测试。 | L1（底座全量） | 已完成 |
| **Arch-2** | **P0-2 异步任务底座迁移（viewers / image / table / merge）** | 将 `Archive`/`Executable`/`Media`/`Registry`/`Image`/`Table`/`TextMerge` 从裸 `QThread` 子类全部迁到 `AsyncTaskHost` 并删除 7 个旧线程类（14 文件，顺带清除错层 `tablecomparethread`）。 | L1（模块） | 已完成 |
| **Arch-3** | **P1 原子落盘统一与写盘守卫** | 合并 `textedit::TextDocumentSnapshot` 到 `atomicwriter::FileSnapshot`；补齐 `textmerge::saveMergedText` 外部修改校验；`hexviewwidget`/`printbus` 与 4 份报告/会话写盘收口到 `atomicwriter`；`TableCompareDialog::writeDetailCell` 移出 GUI 主线程；CMake 增加 `QSaveFile` 白名单与已迁模块 `QThread` 守卫。 | L1（底座全量） | 已完成 |
| **Arch-4** | **P1 `CompareWindow` 拆分减负** | 按职责拆分 `comparewindow.cpp`（5683→1130 行）为 `comparewindow` / `comparewindow_tabs` / `comparewindow_home` / `comparewindow_navigation` / `comparewindow_sessions` + `comparewindow_internal.h`。 | L1（底座全量） | 已完成 |
| **Arch-5** | **P0-2/P1 `Folder`/`Text`/`Binary` 迁移 `AsyncTaskHost` + `TextCompareDialog` 拆分** | 将 `Folder`/`Text`/`Binary` 全部迁到 `AsyncTaskHost`，删除剩余 6 个旧线程类并上全库 CMake 守卫禁止 `Source/ui/**` 与 `Source/src/**`（除 `asynctaskhost.cpp`）出现裸 `QThread`；拆分 `TextCompareDialog`（6837 行）为多域文件。 | L1（模块） | 已完成 |
| **Arch-6** | **P2 分层纠偏、机械棘轮守卫、CI 修复与 L2 收口** | 公共文件路由下沉 `bfc_application`（CLI `--auto-compare` 与 GUI 共用）、拆分 `bfc_io` 层、Windows 控制台取消下沉 `consolecancel`、UI 用户设置收口 `settingsstore`、抽离 `Source/cmake/legacy_guards.cmake`（A5 Qt 白名单 + 核心层头文件单向可见性 + 9/9 棘轮守卫）、测试目录物理重组为 `Source/tests/{t1_core,t2_ui,t3_shell}/`、修复 CI `ilammy/msvc-dev-cmd@v1` 与 `qmllint`、更新 `AGENTS.md` 并完成 `v6.1.1` 全量 L2 发布。 | L2 | 已完成 |

### v6.2.0 — 基于模块化新底座的四大 BC5 护城河超越专项（已完成正式发布）
- **`v6.2.0-1`（已合并 `main@376fa70`）**：
  - **`bfc_algorithms` + `bfc_ui_text` — Text Compare 对齐态原生实时编辑**：落地 `TextAlignMap` 与 `TextAlignController`，实现虚拟对齐占位行文档映射、持久化斜线底纹、300ms `AsyncTaskHost` 异步重比不夺光标、编辑期筛选视图、就地差异块采纳与完整 `Ctrl+Z`/`Ctrl+Y`、查找替换跳过占位行、GB18030+CRLF 无损保存及 T1/T2/T3 主入口 E2E；
  - **`bfc_ui_folder` — 拆分 `foldercomparedialog.cpp`**：从 `3516` 行拆分为 7 个内聚文件（主文件 `586` 行，全部 `<= 669` 行），移出 `BFC_LEGACY_LINE_CEILINGS` 纳入默认 `<= 800` 行守卫（legacy 上限 `28 → 27`）；
  - **核心 `QSaveFile` 债务部分迁移 `2/18`**：`filereplacer.cpp`、`textreport.cpp` 迁移至 `atomicwriter::writeStream`，`Src_Direct_QSaveFile_Files` 棘轮收紧至 `16/16`（剩余 16 项见 `Source/cmake/inventory/qsavefile_core_debt.json` 与各自 `delete_in` 批次）；
  - **`bfc_ui_binary` 顺带竞态根治**：修复 `BinaryComparePage::updateLabels()` 运行态提前写入 `progressBar_->maximum()` 导致 `binaryAutoCompare` 竞态及界面闪现“比较中 100%”问题（运行态上限收口 `999`，仅完成态置 `1000`）。
- **`v6.2.0-2`（已合并 `main@1db9d57`）**：
  - **`bfc_algorithms` / `bfc_io` — `.xlsx` 原位写回与多单元格写盘**：在 `xlsx_table_adapter` 新增保留多工作表与单元格格式的 `readCellFromXlsx` / `readRowFromXlsx` / `writeCellToXlsx` / `writeCellsToXlsx`（`QXlsx::Document` + `QBuffer` + `atomicwriter::writeBytes` 及外部修改快照防篡改）与 `sheetDimensionOrigin`；抽离 `Source/src/tableedit.cpp`（244 行）支持多单元格 GB18030/UTF-16/UTF-8 BOM 与 CRLF/LF 原编码写回，`tablecomparer.cpp` 填充有界 `gridCellsA/B`（最多 64 列）并收紧行数上限 `1719 → 1582`；
  - **`bfc_ui_table` + `bfc_shell` — Table Compare 真双栏电子表格网格与拆分 `tablecomparedialog.cpp`**：默认切至 `TableGridView` + `TableGridModel`（双栏垂直/水平滚动与列宽/选区联动、最多 64 列展示与 `[忽略]` / 跨名列头标识、双击内联编辑且写盘前不改内存态、单元格与整行 `L↔R` 异步写回 CSV/TSV/XLSX 与非阻塞错误横幅），保留一键切换至经典 11 列摘要视图并在 `.bfcsession`/`.bfcworkspace` 持久化 `tableViewMode`；将 `tablecomparedialog.cpp`（`2092` 行）拆分为 `tablecomparedialog.{h,cpp}`（`760` 行）、`_ops.cpp`（`693` 行）、`_edit.cpp`（`786` 行）、`tableresultmodel.{h,cpp}`、`tablegridmodel.{h,cpp}`、`tablegridview.{h,cpp}`（单文件均 `<= 800` 行，移出 `BFC_LEGACY_LINE_CEILINGS`，legacy 上限 `27 → 26`）；补齐 T1/T2/T3 主入口 E2E 测试；
  - **核心 `QSaveFile` 债务部分迁移 `6/18`**：本批迁移 `htmltableparser.cpp`、`tablecomparer.cpp`、`tablereport.cpp`、`xlsx_table_adapter.cpp` 共 4 笔至 `atomicwriter`，`Src_Direct_QSaveFile_Files` 棘轮收紧至 `12/12`（剩余 12 项见 `Source/cmake/inventory/qsavefile_core_debt.json` 及各自 `delete_in` 批次）。
- **`v6.2.0-3`（已合并 `main@9afe894`）**：
  - **`bfc_algorithms` — 多尺度自动像素对齐与有界 EXIF/ICC 元数据解析**：新增 `Source/src/imagealign.{h,cpp}` 实现 RGB 归一化互相关 + 平均绝对差的多尺度金字塔自动对齐 `autoAlignOffset` / `autoAlignFiles`（防退化偏移、支持取消）；新增 `Source/src/imagemetadata.{h,cpp}` 实现有界 JPEG/PNG/TIFF EXIF 与 ICC 描述标签解析（含畸形与环路样本边界防护）；`imagecomparer` 新增单侧独立旋转（`0/90/180/270°`）与水平/垂直翻转参与真实像素差异计算；
  - **`bfc_ui_image` + `bfc_shell` — Picture Compare 专业视觉检视与拆分 `imagecomparedialog.cpp`**：抽离 `ImageBlendCanvas`（支持卷帘/洋葱皮/自动闪烁 3 模式）、`ImageFlickerController`（150–2000ms 可调间隔、暂停/单步切换）、`ImageMetadataPanel`（并排差异高亮 EXIF/DPI/色深/色彩空间面板），将 `imagecomparedialog.cpp`（`2116` 行）拆分为主文件（`770` 行）、`_ops.cpp`（`749` 行）、`_view.cpp`（`641` 行），单文件均 `<= 800` 行（移出 `BFC_LEGACY_LINE_CEILINGS`，legacy 上限 `26 → 25`）；预览解码与元数据提取下沉后台 `AsyncTaskHost`（零 GUI 同步读盘），并顺带修复 `restoreState` 传反 `setZoom` 参数的问题；在 `comparewindow_sessions.cpp` 登记并校验 7 项图像会话字段，补齐 T1/T2/T3 主入口 E2E 测试；
  - **核心 `QSaveFile` 债务部分迁移 `7/18`**：本批迁移 `imagecomparer.cpp` 差异图导出至 `atomicwriter::writeStream`，`Src_Direct_QSaveFile_Files` 棘轮收紧至 `11/11`（剩余 11 项见 `Source/cmake/inventory/qsavefile_core_debt.json`，均标注 `delete_in=v6.2.0-4`）。
- **`v6.2.0-4a`（已合并 `main@faff2f4`）**：
  - **核心 `QSaveFile` 债务 `18/18` 清零**：本批将最后 11 处核心写盘（`archivecomparer`、`binaryreport`、`commandline`、`executablereport`、`foldercomparer`、`foldercopy`、`folderoperation`、`folderreport`、`mediareport`、`registrycomparer`、`registryreport`）全部迁入 `atomicwriter`，`Src_Direct_QSaveFile_Files` 棘轮收紧至 `0/0` 且清空 `BFC_QSAVEFILE_SRC_DEBT_TABLE`；
  - **`bfc_ui_kit` + `bfc_shell` — 会话默认模板（`SessionDefaults`）与自定义文件格式掩码**：新增 `sessiondefaults.{h,cpp}` 与 `comparewindow_defaults.cpp`，支持按工作流将当前对比规则保存为新建默认模板（自动剔除路径/书签/临时目录等瞬态字段）、新建标签自动套用且初始洁净，并在会话菜单、命令面板及设置页提供单行/全部恢复默认管理；扩展 `formatregistry` 支持持久化自定义通配符掩码并同步驱动 GUI 智能路由、`fileDialogFilter` 与 CLI `--auto-compare`，设置页「格式与归档规则」表支持内联编辑与一键恢复默认；
  - **Shell 具体页面引用清债**：消除 `Source/cmake/inventory/shell_concrete_refs.json` 中全部 2 项 `deferred` 条目（`comparewindow.h` `5→0`、`comparewindow_sessions.cpp` `3→0`），`Shell_ConcretePageTypeRefs` 棘轮收紧 `66 → 57`（剩余 57 处均属 `comparewindow_tabs.cpp`/`comparewindow_navigation.cpp` 两处 `orchestration` 编排文件，见 `shell_concrete_refs.json`）；补齐 T1（`test_formatregistry`）、CLI（`test_commandline`）与 T3 主入口（`test_shell_e2e::sessionDefaultsAndCustomMasksE2e`）端到端测试。
- **`v6.2.0-4b`（已合并 `main@b999e84`）**：
  - **`bfc_algorithms` + `bfc_ui_viewers` — Archive 安全树形提取**：新增 `Source/src/archiveextract.{h,cpp}` 实现路径穿越/绝对路径/非法字符拦截（`sanitizeRelativeArchivePath`）与有界子树/条目提取（单文件与累计解压体积防炸弹、跳过加密条目、取消与进度回调、`atomicwriter` 原子落盘）；新增 `Source/ui/viewers/archivecomparedialog_extract.cpp` 提供列表与树形右键菜单及「提取左侧… / 提取右侧…」异步提取，`archivecomparedialog.cpp` 收紧 `1073 → 953` 行；
  - **`bfc_algorithms` — PE 深度导出表与只读 Authenticode 证书解析**：新增 `Source/src/peauthenticode.{h,cpp}` 纯只读 `CryptQueryObject` / `CertFindCertificateInStore`（零网络吊销查询）解析签名者主题、完整 DN、颁发者、序列号、SHA-1 指纹、有效期 UTC 与摘要算法；`executablecomparer.cpp` 补齐导出模块名、序号基址、带 `(#ordinal)` 与 `-> forwarder` 转发目标的导出符号及全量导出表 `SHA-256` 摘要；
  - **`bfc_algorithms` + `bfc_ui_viewers` — Media 内嵌封面提取与并排可视化对比**：新增 `Source/src/mediacover.{h,cpp}` 有界只读解析 MP3 `ID3v2 APIC/PIC`、FLAC `METADATA_BLOCK_PICTURE`、MP4 `covr` 封面字节、尺寸/格式与 `SHA-256`；新增 `MediaCoverPanel` 接入 `MediaCompareDialog`，后台工作线程解码 96×96 缩略图并自动展开并排封面及一致性徽标；
  - **`bfc_infrastructure` + `bfc_ui_viewers` — 实机 Windows 注册表树严格只读快照对比**：新增 `Source/src/regsnapshot.{h,cpp}`（仅 `KEY_READ` 显式栈遍历 `HKCU/HKLM/HKCR/HKU/HKCC`，支持深度/键数/值数/单值上限、单键无权限容错跳过与取消，经 `atomicwriter` 输出 UTF-16LE BOM `.reg` 快照，绝不写实机注册表）；新增 `registrycomparedialog_live.cpp` 提供「本机键…」只读选择器与 `reg://` 会话往返及 `.reg` 补丁导出，`registrycomparedialog.cpp` 缩减至 `769 ≤ 800` 行移出 `BFC_LEGACY_LINE_CEILINGS`（历史上限条目 `25 → 24`）；补齐 T1/T2/T3 主入口 `ShellE2ETests::viewersDeepEnhancementsE2e` 测试。
- **`v6.2.0-5`（已完成，`v6.2.0_20261211_110000`，Tag `v6.2.0`）**：完成空树清洁构建（`432/432`）、`gate.ps1 -Mode Full`（`52/52` CTest、QmlLint、`10/10` 守卫自检、`13/13` 棘轮/下限、SHA-256 完整性）、26 轮 100%/150% 物理实窗回归（主窗各 `55/55` + 全部 12 模块 `24/24`，全部 `stderr=empty`）、本机 4 GB（`4.17s` / `981.8 MiB/s` / 峰值 `258.4 MiB` / 取消 `21ms`）与 5 万小文件/侧（快速 `4.56s` / `10,973.2 files/s`，精确 `11.17s` / `4,475.1 files/s`）性能基线刷新、`audit_install.ps1` 系统依赖补齐与零违规审计、`package_release.ps1` 正式封包（零 ZIP）及 clean-PATH CLI/GUI 验机、更新 `LATEST.txt` 与两份 README 并推送 `main` 与 Tag `v6.2.0` 至 GitHub/Gitee 双远端。

### v6.3.0 — 全能 BC5 深度超越与生产力飞跃（L1×3 → L2，已完成正式发布）

| 批次 | 模块归属 | 核心交付目标 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.3.0-1** | `bfc_algorithms` + `bfc_ui_text` + `bfc_shell` | 1. **Unified Diff (`.patch`/`.diff`) 全链路引擎与向导**：新增 `textpatch.{h,cpp}`（标准 Unified Diff 生成、可配上下文行数、`---/+++/@@` 多文件补丁解析、正向/反向应用、±50 行模糊偏移定位与冲突检测、原编码与换行符 `AtomicDocumentWriter` 原子写盘）与 `TextPatchDialog`（导出/应用补丁双模式、逐 Hunk 命中状态预览、应用后自动刷新）；<br/>2. **不重要文本规则预设与内联差异降级**：新增 `textrulepresets.{h,cpp}` 与 `TextRulePresetsDialog`（10 项工程高频正则预设勾选组合与实时命中预览），字符级内联差异高亮跳过完全命中不重要规则的片段；<br/>3. **Text 书签循环与手工对齐持久化**：新增 `F2` / `Shift+F2` 上下书签循环跳转，补齐 `textManualAlignments` 会话与工作区存取往返及 T1/T2/T3 主入口 E2E 回归。 | L1（`text` + `shell`） | 已完成 |
| **v6.3.0-2** | `bfc_algorithms` + `bfc_ui_folder` + `bfc_shell` | 1. **Folder 选中项/子目录局部增量刷新**：支持对选中文件或子目录后台重比并原地更新树表状态，免全量重扫；<br/>2. **Folder 级联 HTML 报告与多文件 Unified Patch 导出**：支持导出含可折叠子文件文本差异的自包含级联 HTML 报告（带体积与二进制边界保护）及目录级多文件 `.patch`；<br/>3. **Folder 规则比较增强**：联动结构化配置规范化（JSON/XML/INI）与不重要文本正则至文件夹内容规则比较。 | L1（`folder` + `shell`） | 已完成 |
| **v6.3.0-3** | `bfc_algorithms` + `bfc_application` + `bfc_ui_binary` | 1. **Hex 掩码搜索（通配符 `??`）与偏移导航历史**：接通 `maskedpattern.h` 至 `HexSearchBar` 后台流式搜索，新增 `Alt+Left`/`Alt+Right` 偏移跳转历史与二进制差异补丁导出/应用；<br/>2. **CLI 生产力增强**：支持 `--patch <file.patch>`（文本/文件夹 Unified Diff 输出）与 `--include-file-diffs`（文件夹级联 HTML 报告）。 | L1（`binary` + `cli`） | 已完成 |
| **v6.3.0-4** | 全模块 L2 收官 | 完成空树清洁构建（`455/455`，`172.18s`）、`gate.ps1 -Mode Full -OffscreenTests`（`55/55` CTest、QmlLint、`10/10` 守卫自检、`13/13` 棘轮/下限、`230` 生产文件行数上限、`legacy_guards.cmake`/`gate.ps1` SHA-256 完整不变）、26 轮 100%/150% 物理实窗回归（主窗各 `55/55` + 全部 12 模块 `24/24`，全部 `stderr=empty`）、本机 4 GB（`4.83s` / `847.3 MiB/s` / 峰值 `258.4 MiB` / 取消 `27ms`）与 5 万小文件/侧（快速 `5.01s` / `9,973.1 files/s`，精确 `12.12s` / `4,125.5 files/s` / 取消 `8ms`）性能基线复测、`audit_install.ps1` 零违规审计（`211` 文件 / `25` 直接依赖 / `19` app-local）、`package_release.ps1` 正式封包（零 ZIP）与 clean-PATH CLI/GUI 验机、更新 `LATEST.txt` 与两份 README 并推送 `main` 与 Tag `v6.3.0` 至 GitHub/Gitee 双远端。 | L2 | 已完成 |

### v6.3.1 — 全库零老残留与架构彻底纯化专项（维护者授权同步收紧守卫，L1×5 → L2）

> 盘点范围（5 处老残留清零）：① 移除 `taskframework.{h,cpp}` 双轨老执行器；② `test_comparewindow_ui` 迁入 `BfcUiTestApp` 测试沙箱底座；③ 业务 UI/Shell 零散 `QSettings` 全部收口至 `bfc_ui_kit/settingsstore`；④ 6 个业务 UI 库改 `PRIVATE` 内部头 + 工厂解耦，将 `Shell_ConcretePageTypeRefs`（`57→0`）与 `Shell_ConcretePageIncludes`（`11→0`）彻底清零；⑤ 拆解剩余全部 `24` 个 `>800` 行历史大文件，清空 `BFC_LEGACY_LINE_CEILINGS` 并抬高测试断言下限。

| 批次 | 清账范围 | 机械守卫收紧目标 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.3.1-1** | **三大底座纯化**<br/>`bfc_execution` / `bfc_ui_kit` / `t3_shell` | 删除 `taskframework.{h,cpp}`（统一 `AsyncTaskHost`）；`test_comparewindow_ui` 与 `test_responsivecommands` 接入 `BfcUiTestApp`；业务 UI/Shell 全部 `QSettings` 收口至 `settingsstore`；新增 3 条零额度守卫并同步 CI SHA-256。 | L1（底座全量） | 已完成 |
| **v6.3.1-2** | **Shell 与业务 UI 模块工厂解耦**<br/>`bfc_ui_kit` / `bfc_ui_*` / `bfc_shell` | 6 个业务 UI 库仅暴露工厂头（内部头改为 `PRIVATE`），跨工作流导航收敛进 `IWorkflowPage`，`Shell_ConcretePageTypeRefs` `57→0`、`Shell_ConcretePageIncludes` `11→0`。 | L1（底座全量） | 已完成 |
| **v6.3.1-3** | **无 UI 核心层 8 个大文件拆解**<br/>`Source/src/` | 拆解 `textcomparer` / `commandline` / `archivecomparer` / `tablecomparer` / `textlexer` / `mediacomparer` / `folderoperation` / `foldercomparer` 全部 `≤800` 行（豁免表 `24→16`）。 | L1（核心全量） | 已完成 |
| **v6.3.1-4** | **Binary + Text UI 9 个大文件拆解**<br/>`bfc_ui_binary` / `bfc_ui_text` | 拆解 `binarycomparepage` / `hexviewwidget` / `binarycomparepage_ops` / `textmergedialog` / `textcomparedialog` / `_internal.h` / `_edit` / `_task` / `texteditdialog` 全部 `≤800` 行（豁免表 `16→7`）。 | L1（`binary`+`text`） | 已完成 |
| **v6.3.1-5** | **最后 7 个大文件拆解与豁免表清零**<br/>`bfc_ui_kit` / `bfc_shell` / `bfc_ui_folder` / `bfc_ui_viewers` | 拆解 `apptheme` / `workflowux` / `comparewindow` / `_sessions` / `_navigation` / `archivecomparedialog` / `foldermergedialog` 全部 `≤800` 行，清空 `BFC_LEGACY_LINE_CEILINGS`（`7→0`）并抬高测试断言下限。 | L1（底座全量） | 已完成 |
| **v6.3.1-6** | **L2 清洁构建与正式发布** | 空树全量构建（`498/498`，`151.73s`，`HEADER_DEPENDENCIES_READY`）、全量 CTest（`55/55`）/ QmlLint / 依赖审计（`211` 文件 / `25` 直接依赖 / `19` app-local）/ `gate.ps1 -Mode Full -OffscreenTests`（`286` 生产文件 `0` 豁免、13/13 守卫自检、16/16 棘轮/下限全绿）/ 26 轮 100%&150% 物理实窗（`stderr=empty`）、Inno Setup 封包、clean-PATH 验机、更新文档与 Tag `v6.3.1` 并同步双远端。 | L2 | 已完成 |

### v6.4.0 — 插件化彻底解耦与 Beyond Compare 5 级全线交互体验重塑（零旧用户包袱，L1×4 → L2）

> 定位：基于全库代码级交互与架构双审查，彻底清零最后的历史兼容包袱与壳层工作流硬编码，并系统修复全部 11 类工作流与主壳中影响日常顺手度的 P0/P1 交互断点，使操作手感全面对齐并超越 Beyond Compare 5。

| 批次 | 模块归属 | 核心交付目标与审查闭环 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.4.0-0** | **旧格式清零与 Shell 路径回退移除**<br/>`bfc_io` / `bfc_ui_*` / `bfc_shell` | 废除 V1 二进制 `CompareSession`（`legacyBinaryState`）与 V1/V2 `.bfcworkspace` 双轨兼容；为全部 7 个两方页面补齐 `IWorkflowPage::openWorkflowPair()` 并删除 `CompareWindow` 全部 4 处 `findChild` 路径回退，新增 `Shell_FindChildPath_Forbidden = 0/0` 守卫并同步 CI SHA-256；清理过时提示与测试命名（`test_asynctaskhost`）。 | L1（底座全量） | 已完成 |
| **v6.4.0-1** | **架构插件化彻底封口**<br/>`bfc_ui_kit` / `bfc_ui_*` / `bfc_shell` / `bfc_io` | 1. **下沉 `bfc_shell` 约 716 行工作流字段/校验/标题硬编码**：将 `comparewindow_internal.h`、`comparewindow_workspace.cpp` 与 `comparewindow_tabs.cpp` 中各工作流定义下沉至各业务模块 `workflowfactory` 自描述工作流描述器，实现新工作流与新选项对 `bfc_shell` 零侵入；<br/>2. **清除最后旧日志兼容**：删除 `folderoperation.cpp` 中 `formatVersion == 1` 恢复日志兼容分支，仅保留 v2；<br/>3. 同步更新 T1/T2/T3 测试。 | L1（底座全量） | 已完成 |
| **v6.4.0-2** | **核心高频交互重塑（Shell/主页 + 文本 + 文件夹）**<br/>`bfc_shell` / `bfc_ui_text` / `bfc_ui_folder` | 1. **Shell 与主页**：取消临时比较标签的伪未保存 `*` 与关闭弹窗；切换标签不再强杀后台运行中的文本比较；支持中键关标签、`Ctrl+T` 新标签、`Esc` 取消手动对齐；理顺 `Ctrl+S`；主页“最近使用”覆盖全部工作流、区分“打开（自动比较）”与“编辑（仅加载）”、单文件拖放智能路由、去重主页重复卡片；<br/>2. **文本比较与合并（对齐 BC5）**：常规文件（≤8 MiB）默认统一为单一主窗格实时编辑模式（超大文件自动降级只读流式保护），**彻底删除老 `TextEditDialog` 弹窗**；默认“全部”视图并默认显示底部双行逐字对比条；修复切换语法高亮/深浅主题误清实时差异与路径下拉重入竞争；补齐文本比较与合并右键菜单、1:1 水平滚动、查找带入选中词与路径历史持久化；`TextMergeDialog` 补齐拖放/浏览自动合并、允许空基准两方回车与冲突快捷采纳；<br/>3. **文件夹比较与合并（修复 P0 反向 Bug + 补全操作）**：**修复右键菜单“复制到右侧/左侧”方向接反 Bug**（配真实右键回归与 `RevertCheck` 回滚必红验证）；分离文件夹单击选中与折叠/展开；右键菜单保留多选并补齐移动/删除/排除/全部展开折叠与归档虚拟路径以文本打开；补全快捷键与规则自动重比；`FolderMergeDialog` 补齐三侧拖放自动分析、右键菜单、`F7`/`F8` 冲突跳越与状态着色。 | L1（底座全量） | 已完成 |
| **v6.4.0-3** | **数据与专业视图交互齐平**<br/>`bfc_ui_binary` / `bfc_ui_table` / `bfc_ui_image` / `bfc_ui_viewers` | 1. **二进制比较**：首 nibble 输入实时反馈、350ms 动态重比不把视野拉回 Diff #0、多字节选区右键复制/删除与撤销重做、取消冗余保存确认弹窗、交换自动重比与连续替换；<br/>2. **表格比较**：网格视图补齐 `F7`/`F8`、`Ctrl+F`、`ExtendedSelection`、列上限提升至 512、重比保持原行与滚动位置、选项与交换自动重比；<br/>3. **图像比较**：容差/Alpha/忽略色 180ms 防抖实时重比、800% 缩放上限、卷帘 0%–100% 完整拖动、非适配态缩放保持视口中心、交换自动重比；<br/>4. **4 类专业查看器**：修复压缩包双右键菜单与旧文案、补齐树形双击与时间戳自动重比；修复注册表 7 列宽度错位与空筛选提示；同步可执行/媒体差异过滤按钮并全线接入 `Ctrl+F` 快捷过滤。 | L1（各业务模块） | 已完成 |
| **v6.4.0-4** | **L2 清洁构建、实窗验收与正式发布** | 空树全量构建（`497/497`，`156.25s`，`HEADER_DEPENDENCIES_READY`）、全量 CTest（`55/55`）/ QmlLint / 依赖审计（`211` 文件 / `25` 直接依赖 / `19` app-local）/ `gate.ps1 -Mode Full -OffscreenTests` & `RevertCheck` 全绿（`284` 生产文件 `0` 豁免、14/14 守卫自检、17/17 棘轮/下限全绿）/ 28 轮 100%&150% 物理实窗（主窗各 `55/55` + 13 模块 `26/26`，全部 `stderr=empty`）、Inno Setup 封包（`Compare_v6.4.0_Setup_x64.exe`，`52,126,692` 字节，零 ZIP）、clean-PATH CLI/GUI 验机、更新文档、打 Tag `v6.4.0` 并推送双远端。 | L2 | 已完成 |

### v6.5.0 — 欠账彻底清零与三大高频场景体验质变（L1×4 → L2，已完成正式发布）

> 执行铁律：严格遵循“单一真源 → 行为闭环与边界对抗 → 抽象承载力前置评估 → 建造与独立只读对抗审查分离”四条工程准则，100% 自研，每批收官前执行独立对抗穿刺审查。

| 批次 | 主题与模块归属 | 核心交付（全走单一真源 + 边界反例与回滚必红测试） | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.5.0-1** | **全库迭代欠账与高危缺陷清零 & 局部体验修齐**<br/>`bfc_algorithms` / `bfc_infrastructure` / `bfc_ui_*` / `bfc_shell` | ① **表格**：底层 `captureGridCells` 与 UI 统一单一真源 `kMaxGridColumns = 512`（移除 64 列硬限与 256 字截断）、主键/列规则统一 1-based、网格多选 `Ctrl+C` 复制整块 TSV 选区、非 XLSX 自动隐藏选表行、修复 `TableGridModel`/详情面板右侧改动单元格误染绿色；<br/>② **二进制**：普通/空隙合并统一绘制原语（修复默认视图首半字节 `A_` 不可见）、画布绘制 `◆ 书签` 且绑定光标选中字节、加 `00..0F` 列头、放宽 `HexInspectorBar` 防截断、修复 `Ctrl+Shift+P` 报告快捷键冲突与中英/内部术语残留；<br/>③ **Shell / 主页 / 右键 / 归档 / 图片 / 注册表 / 核心高危**：主页 `Enter`/`Space` 真正打开历史会话并修深色筛选按钮；标签页显示当前文件名并补全右键（关闭其他/右侧/复制路径）；设置页开放系统全部等宽字体；文件夹右键“排除此目录”改精准相对路径；双选右键改用命名 Windows 互斥锁消除跨进程竞态；归档子树批量提取改为单次流式/单次 `tar.exe` 消除 `O(N^2)`；图片高倍缩放切最近邻像素视图 + 融合画布右键吸色；修复 **[P0] Registry 补丁导出使用 96 字截断预览写盘**及撞色/Archive 旧文案；修复 **[P1] CLI 三方合并丢原编码/BOM** 与 **文本内存比对 `ignoreComments` 漏传语言**。 | L1（底座全量） | 已完成 |
| **v6.5.0-2** | **文本比较视觉连贯性与编辑手感跃升**<br/>`bfc_algorithms` / `bfc_ui_text` | ① 中心沟槽差异连接桥按视口裁剪绘制（滚出 1px 也不消失）+ 点击选块 + 去掉重复复制箭头；<br/>② 全视口所有可见修改行统一渲染高对比度行内差异（不再只算当前 1 行）；<br/>③ 实时编辑改为后台异步差量刷新，**彻底根除打字全屏闪烁**；<br/>④ 补齐 `CRLF`/`LF` 换行可视化标志、可点击直跳的差异总览条、软换行视觉行高同步（折行不乱对齐），改善超大文件分窗只读浏览体验。 | L1（`text`） | 已完成 |
| **v6.5.0-3** | **三方文本合并引擎换血 + BC5 级可视化消解**<br/>`bfc_algorithms` / `bfc_ui_text` | ① **替换核心引擎**：将 `TextMerger` 从 64 行贪心窗口重写为 **Myers/Patience 算法**（任意跨度增删不失步，两方合并支持手工锚点）；<br/>② 输出窗格左侧补齐**左/中/右彩色来源归属条 + 沟槽点击切换采纳**；<br/>③ 上方左/基准/右三源窗格实现同步滚动 + 全篇差异着色 + 解除 1 MiB 截断 + 补齐 `Ctrl+F` 搜索、冲突汇总统计与“先右后左”采纳。 | L1（`text`） | 已完成 |
| **v6.5.0-4** | **文件夹“类资源管理器”核心引擎与交互跃升**<br/>`bfc_algorithms` / `bfc_ui_folder` | ① **升级目录树核心**：目录行汇总子目录差异状态/文件数/总大小并着色；左右栏中间增加 **BC5 风格状态与同步方向箭头脊柱列（`=` / `≠` / `→` / `←` / `×`）**；<br/>② 改为**多线程并发枚举与比对 + 渐进式流式显示**（边扫边显）；<br/>③ 补齐子目录“设为基准文件夹”+ 顶部可点击面包屑、跨侧拖拽复制/移动、`F2` 原地内联改名、右键快捷排除免全盘重扫；<br/>④ 同步修复 `FolderMerge` 遇符号链接整批报错、无过滤及 3 倍冗余读盘。 | L1（`folder`） | 已完成 |
| **v6.5.0-5** | **全量对抗审计 + L2 正式发布**<br/>全模块 L2 | 独立只读对抗审查清零 4 项 P1（`TextMergeDialog` 失败重合并编码保护、`TableCompareDialog` 0-based `.bfcsession` 无损兼容、`FolderCrossSideDragFilter` `QPointer` 防护、尾部斜杠目录规则匹配）及 2 项文案 P2；空树全量构建（`507/507`，`HEADER_DEPENDENCIES_READY`）、全量 CTest（`55/55`，预设 `208.41s` / offscreen `122.79s`）、QmlLint（`3.38s`）、依赖审计（`211` 文件 / `25` 直接依赖 / `19` app-local）、`gate.ps1 -Mode Full & RevertCheck` 全绿（`300` 生产文件 `0` 豁免、14/14 守卫自检、17/17 棘轮/下限全绿）、4 GB（`4.51s` / `907.8 MiB/s`）与 5 万小文件/侧（快速 `7.21s`、精确 `10.76s`）性能基线复测、28 轮 100%/150% 物理实窗（`stderr=empty`）、Inno Setup 封包（`Compare_v6.5.0_Setup_x64.exe`，`52,220,045` 字节，零 ZIP）、clean-PATH CLI/GUI 验机、更新文档、打 Tag `v6.5.0` 并推送双远端。 | L2 | 已完成 |

### v6.6.0 — 高密度 Fluent 2.0 视觉与丝滑手感专项（L1×3 → L2，规划中）

> 核心红线：**Content-First（内容优先）**——屏幕面积 85%–90% 留给对比内容本身，所有页面主内容区可视面积**只增不减**，绝不膨胀顶栏/边框或堆砌大留白卡片；全部视觉、滚动与反馈能力沉淀在 `bfc_ui_kit` / `bfc_shell` 单一真源，11 类工作流一次建设、全线受益。

| 批次 | 主题与模块归属 | 核心交付（零新增占地 / 省空间 + 丝滑手感） | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.6.0-1** | **材质、滚动与反馈底座**<br/>`bfc_ui_kit` / `bfc_shell` | ① **真 Win11 Mica Alt 极薄顶栏与无缝标签带**：去掉顶层实色遮挡，保持单行紧凑高度；<br/>② **Win11 现代细滚动条与去套娃边框**：滚动条平时 6px 轻盈收敛、悬停平滑展宽至 10px，去掉多余嵌套边框把像素还给内容区；<br/>③ **60/120Hz 自适应惯性平滑滚动**：文本/目录树/表格/十六进制接入平滑滚轮插值与 `F7`/`F8` 130ms 缓动跳转（设置页提供开关可切回瞬跳）；<br/>④ **非阻塞可撤销 Toast + 拖放发光遮罩**：右下角 2.5s 轻量 Toast 减少打断，外部文件拖入悬停时左右栏浮现半透明落点提示（平时 0 占用）；<br/>⑤ **标签栏后台微状态**：运行中标签标题旁显示旋转微进度环，悬停 Tooltip 显示完整左右路径与差异数。 | L1（底座全量） | 待开始 |
| **v6.6.0-2** | **零占位浮层与高密度组件**<br/>`bfc_ui_kit` / 全 11 页 | ① **VS Code 式右上角悬浮查找/替换栏**：`Ctrl+F`/`Ctrl+H` 浮在内容区右上角（140ms 滑入淡出），不再顶推正文布局；<br/>② **22px 极薄分段过滤胶囊（Segmented Control）**：`全部 / 差异 / 相同`、图片视图模式、表格 `网格 / 摘要` 合并为带滑动选中底块的一体化分段条，比散装按钮更省宽度；<br/>③ **全 11 页统一紧凑路径历史下拉 + `Ctrl+V` 粘贴路径直比**：浏览/历史/交换内嵌单行（高度 ≤ 26px）；<br/>④ 高级选项/预览抽屉 140ms 平滑展开收起 + 目录树细粒度 16px 线性文件类型微图标。 | L1（全模块） | 待开始 |
| **v6.6.0-3** | **差异快览、超级命令面板与 L2 发版**<br/>`bfc_ui_text` / `bfc_ui_binary` / `bfc_ui_folder` / `bfc_shell` | ① **差异总览条悬停快览气泡（Diff Minimap Peek）**：鼠标悬停文本/二进制总览色条差异点直接预览该处差异内容；<br/>② **`Ctrl+K` 超级命令面板**：支持模糊直搜已打开标签、最近会话/文件及主题/规则快速切换；<br/>③ 文件夹右键快捷排除等高频操作接入 Toast 一键撤销闭环；<br/>④ 独立只读对抗审查 + 空树清洁构建、全量 CTest、`gate.ps1 -Mode Full & RevertCheck`、28 轮 100%/150% 物理实窗验收、Inno Setup 封包、clean-PATH 验机与双远端发布。 | L2 | 待开始 |

### v6.7.0 — 四大专业算法护城河补齐（规划中）
1. **二进制重对齐引擎升级**：取消 8 次/4 次永久熔断，支持邻近修改重同步，并升级 `.bfcpatch` 为支持插入/删除的差量补丁；
2. **表格专业能力补满**：支持 Excel 多工作表整簿对比与 `.xlsm`/`.ods`、千分位/货币/百分比/多格式日期容差（同步生效于排序主键）、表头右键快捷设主键/排序/忽略/列类型、`.xlsx` 写回保留日期类型；
3. **文本语法规则与文档解析增强**：BC5 风格语法元素级“重要/不重要”可视化规则编辑器、词级行内 Diff + Myers 折半续算、JSONC 与 64 位整数保真、PDF ToUnicode CMap 中文提取与 DOCX 页眉/页脚/表格保留；
4. **文件夹真双向同步引擎**：引入同步状态库（根治一侧删文件“复活”及双侧同改静默覆盖）+ 重命名/移动识别 + `.gitignore` 级过滤语法。

### v6.8.0 — Windows 系统深度融入与自动化（规划中）
1. **Windows 10/11 原生现代右键扩展（`IExplorerCommand`）**：直出 Win11 顶层右键菜单、动态显示 `与 <已选文件名> 比较`、支持三方合并与文件夹背景入口、零冷启动竞态；
2. **`@script.txt` 批处理自动化脚本引擎 & 全能 CLI**：脚本变量、条件过滤、自动同步、细粒度退出码、XML/JUnit/SARIF/JSON 报告与 `--folder-sync` / `--folder-merge`；
3. **可写 ZIP 归档**与 `bfc_shell` 剩余细节收口。

---

## 4. 版本发布 Git 分支与远程同步规范

> 每次 L2 新版本正式发布（含本次 V5.9 及后续所有版本）必须执行以下 Git 收官动作：
1. **分支核查与合并**：执行 `git branch -a` 检查所有本地开发/特性分支；若存在已完成验收的特性分支，统一合入 `main`（无冲突且通过门禁），并清理已合并的临时本地/远端分支，保持主干单一清晰。
2. **发版提交与打标**：提交版本号、Release 说明、`LATEST.txt`、`ITERATION_PLAN.md`、`README.md` 更新，并创建带附注或标准版本 Tag（如 `v5.09`）。
3. **全量推送远程**：执行 `git push origin main --follow-tags`（当前 `origin` 已同时指向 Gitee 与 GitHub 双远端），将所有累积提交（含历史未推送提交）与版本 Tag 同步到远程仓库。
4. **远端一致性核对**：核对 `git status`、`git branch -vv` 与远端 Tag 状态；若因网络/鉴权受阻则立即在汇报中明确提示原因，绝不静默跳过。

---

## 5. 历史发布基线归档
- **V4.01 – V5.6**：全部历史归档包保留在 `Final_Releases/`，对应源码记录已由 Git Tag（`v5.01` ~ `v5.07`）永久留存。
- **V5.7 (`V5.07_20261206_163500`)**：Tag `v5.07`；CMake 6 层单向架构、49/49 CTest、100%/150% 实窗、4 GB (`1.15 GiB/s`) 与 5 万文件 (`15.22s`) 性能基线见 [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md)。
