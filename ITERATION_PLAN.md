# Compare 对比大师 — 迭代总计划（V5.7 → V5.8 → V5.9 → V6.0）

更新日期：2026-12-07 · 产品名：**Compare 对比大师**（可执行文件、CLI 与持久化契约保持 `Compare` 兼容） · 当前基线：**V5.9**（`Final_Releases/V5.09_20261207_132000`，Tag `v5.09`） · 工程规则：[AGENTS.md](AGENTS.md)

## 1. 产品定位与边界

- **目标**：立足本地文件/文件夹比较、合并与同步，**先清零已发现的高危源码隐患与 2026 产品文案/体验割裂，再补齐高频日常体验与专业深度能力，最终以大文件流式性能与现代 Fluent 体验超越 Beyond Compare 5 / WinMerge / FreeFileSync**。
- **范围**：本地文件、文件夹、表格、图片、归档、注册表导出、PE/版本、媒体标签、三方合并与文件夹同步；**不做**远程、FTP/SFTP/WebDAV、VFS、云存储和 VCS。
- **底线**：保护 >100 GB 有界流式内存边界、`.bfcworkspace` / `.bfcsession` 向后兼容、回收站安全删除与 100% 面向用户的自然简体中文界面；所有产品代码与资源 100% 自研。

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

### v6.0.0 — 全库历史遗留清扫、旗舰体验打磨与开源就绪（SemVer 统一，L1×5 → L2）
- **v6.0.0-0（全库历史遗留审计与清理 + SemVer 统一）**：
  - 全面排查早期遗留的界面/交互/文案/死代码/脚本问题，该删则删、该修则修（含窗口标题“工作台”等残留内部术语清扫）。
  - 全项目版本号规则统一升级为标准三段式语义化版本 **SemVer 2.0**（`v6.0.0` / `6.0.0`，界面、发布目录、安装包、Git Tag 四处一致，取消次版本补零）。
  - 修复二进制 Hex 视图虚胖间距（改为 Beyond Compare 风格紧凑 16 列 + ASCII 一眼看全排版），并为 Hex / 文本比较 / 文本合并视图补齐 `Ctrl+滚轮`（及 `Ctrl+`/`Ctrl-`/`Ctrl+0`）左右联动字号缩放。
- **v6.0.0-1（结构化配置预处理比对）**：文本比较新增 JSON / XML / INI 结构化格式化预处理（JSON 键排序与标准缩进、XML 属性排序与节点规范化、INI 节/键规范化），一键消除格式噪音假差异。
- **v6.0.0-2（Text Merge 两方输出与选区合并）**：支持两方文本比较直接发起合并输出独立文件，并在合并视图中支持选区/细粒度局部采纳与自由编辑。
- **v6.0.0-3（自用顺手度打磨与开源社区就绪）**：跳过依赖商业代码签名的 Win11 Sparse Package 顶层右键菜单（保留现有免签经典右键菜单）；打磨高频自用体验（记忆窗口几何/分栏比例/最近路径等），并补齐开源发布基础设施（`LICENSE`、`CONTRIBUTING.md`、`THIRD_PARTY_NOTICES.md`、GitHub Actions CI 构建与测试流水线）。
- **v6.0.0-4（旗舰大数据基准实测与 v6.0.0 L2 发布）**：本机真实大数据基准实测（100 GB 级流式 + 5 万/10 万文件目录树）刷新 [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md)，执行全量 L2 验证封包、打 Tag `v6.0.0` 并推送双远程仓库。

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
