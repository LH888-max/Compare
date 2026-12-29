# Compare 对比大师

> **English Overview**: **Compare** is an open-source (GPLv3), native Windows 10/11 x64 pure Qt Widgets local file, folder, text, binary/hex, table, image, archive, PE, media, and registry comparison, 3-way merge, and sync application built with C++20 and Qt 6.8 (zero QML/QtQuick/D3D runtime dependencies, ~44 MiB portable runtime). Key capabilities include >100 GB bounded streaming binary diff, unified virtual-gap hex editing with bookmarks & column headers, wildcard masked hex search, 64-bit offset history & streaming `.bfcpatch` patches; single-mode live aligned text editing with dual-pane code minimap, clickable metadata chips, flicker-free async refresh, viewport-clipped diff bridges, full-viewport inline diffs, 14-language multiline syntax/comment-aware diff, Unified Diff `.patch` export/apply, 10 built-in unimportant-text rule presets, extended encodings (UTF-8/16/32, GB18030, Shift-JIS, Big5, EUC-KR, ISO-8859-1, lossless Windows-1252), persisted manual alignments, Unsorted line alignment, and read-only `.docx`/`.pptx`/`.odt`/`.rtf`/multi-column PDF text extraction; Myers/Patience 3-way & 2-way text merge with colored source-origin gutters, synchronized source search & `Ctrl+Z` undo; native Win32 `FindFirstFileExW` parallel folder compare with 500k-file scan cache (50k files/side in 0.32s), Flatten (ignore folder structure), Copy/Move to External Folder, Win32 Open With, PE version / NTFS attribute / symlink & hardlink diff, size/date/attribute advanced filters, directory-row aggregation, BC5-style status/sync spine, Set-as-Base breadcrumbs, cross-side drag-and-drop, inline `F2` rename, archive expansion, `.bfcsnap` snapshots, incremental subset refresh, cascade HTML & multi-file `.patch` reports, plus single-pass 3-way folder merge; 512-column dual-pane spreadsheet table diff with read-only `.xls` (static `libxls`), unimportant columns & minor-diff filtering, keyless unsorted row alignment, multi-cell TSV copy, lossless CSV/TSV & in-place multi-sheet `.xlsx` writeback; multi-scale auto-align / EXIF & ICC / flicker / per-side transform / per-channel R/G/B/A & perceptual (CIE76) tolerance image diff; pure `libarchive` + Windows CNG encrypted ZIP (ZipCrypto / WinZip AES-128/256) decryption & safe subtree extraction, PE exports & offline Authenticode inspection, media embedded cover-art diff, read-only live Windows registry snapshot diff; and a pure Apple light/dark UI with tabbed `SessionRulesDialog`, side-by-side Split View, external change reload banner, Win11 Sparse MSIX top-level context menu settings, native display refresh-rate smooth scrolling, global `Ctrl+Wheel` zoom, and 13 customizable shortcuts. Local workflows only (no remote/FTP/cloud/VCS).

Compare 对比大师是 Windows 10/11 x64 上的纯本地文件比较、合并和同步工具。

当前正式版本为 **v8.0.1**（**全局质量清零、全工作流对标 Beyond Compare 5 与丝滑体验封顶版**：Batch 1–4 全量交付 + 独立对抗审查复审 GO 0 P0 / 0 P1；外部转换器安全传参 + `.bfcconfig` 导入隔离 + 流式防 ZIP 炸弹 + GPLv3 `LICENSE` + MSVC `GUARD_CF+CETCOMPAT` 零路径泄露；全局 `QComboBox`/`SegmentedGroup`/列宽/切主题卡顿根治；9 个 `SessionRulesDialog` 去引擎参数 + 文本可视化规则表 + 仿 BC5 离线 `F1` 帮助中心 + 19/19 永久热路径机审；75/75 离屏 + 72/72 实窗 CTest + 2,197 畸形 + 68 工作流 + 21 GB 级大样本 + 52/52 DPI 实窗全绿），构建号为 `20261228_224800`（本地打包目录 `Final_Releases/v8.0.1_20261228_224800/` · 单文件安装包 `Compare_v8.0.1_Setup_x64.exe`）。[完整更新日志](CHANGELOG.md)

Compare 面向本地文件和文件夹工作流，提供双栏比较、差异导航、合并、同步、会话保存和工作区恢复。它参考公开的常用比较工作流，使用自己的代码和资源；不承诺兼容其他产品的专有格式、脚本或退出码。

## 主要功能

| 工作流 | 状态 | 当前范围 |
| --- | --- | --- |
| Binary / Hex | 增强支持 | 64 位偏移、有界流式读取（本机 4 GB 非稀疏实测 `4.51s` / `907.8 MiB/s`、恒定 `258.4 MiB` 峰值内存、取消 `24ms`）、每标签独立实例与独立比对/搜索线程、**64 位流式 `.bfcpatch` 二进制补丁导出与正反向应用**（SHA-256 前后校验与尾部截断/扩展）、**`Alt+Left`/`Alt+Right` 偏移导航历史**、增删字节虚拟空隙对齐与对侧内存未保存修改实时联动（统一绘制原语、首半字节 `A_` 实时反馈、`00..0F` 列头与画布 `◆ 书签`）、选区/差异块左↔右一键复制合并（支持 `Ctrl+Z` 撤销）、内联查找替换栏 `HexSearchBar`（含 `DE ?? A? ?F` 通配符掩码搜索）、底部数值解码栏 `HexInspectorBar`、HTML/JSON/CSV/PDF 报告与打印预览。 |
| Text | 增强支持 | **双栏可选代码缩略图（Minimap）**、**20px 可点击元信息胶囊（时间 · 大小 · 语言 · 编码 · LF/CRLF）**、**视口裁剪贝塞尔差异连接桥与全视口高对比度字符级差异**、**后台异步差量刷新对齐态实时编辑**、Unified Diff (`.patch`/`.diff`) 导出与正反向应用、10 项工程不重要规则预设、`F2`/`Shift+F2` 书签循环与手工对齐持久化、**乱序对齐（`Unsorted`）**、独立胶囊查找栏 `TextFindBar`、14 语言跨行词法高亮与注释忽略、JSON/YAML/TOML/XML/INI 结构化预处理、剪贴板比较、**扩展编码（UTF-8/16/32、GB18030、Shift-JIS、Big5、EUC-KR、ISO-8859-1、无损 Windows-1252）与原编码安全写盘**、移动块检测 2.0、等价替换规则、**`.docx`/`.pptx`/`.odt`/`.rtf`/复杂多栏与表格 PDF 坐标重排只读提取比较**以及 HTML/CSV/PDF 报告与打印预览。 |
| Text Merge | 增强支持 | **Myers / Patience 三方与两方合并引擎**（含块内智能消解 `zdiff3` + 非重叠词元合并）、**输出窗格左/中/右/智能合并彩色来源归属条与沟槽点击切换采纳**、三源窗格同步滚动/全篇差异着色/`Ctrl+F` 搜索/冲突汇总统计、动态 `QTextCursor` 冲突区间、完整保留 `Ctrl+Z` 撤销栈、选区级局部采纳与无损保存。 |
| Folder | 增强支持 | **原生 Win32 `FindFirstFileExW` 多线程并发枚举 + 50 万级内存扫描缓存**（本机 5 万文件/侧实测快速 **`0.317s` / `157,744 files/s`**、峰值内存 `25.9 MiB`；精确内容 `5.85s` / `8,555 files/s`、取消 `4ms`）、**忽略目录结构（Flatten 平铺视图）**、**安全复制/移动到外部文件夹（保留结构/平铺导出）**、**Win32 外部程序打开（Open With）**、**PE 文件版本 / NTFS 属性（R/H/S/A）/ 软链接与目录联接目标及硬链接比对**、**高级过滤器（文件大小范围 / 修改日期范围 / NTFS 属性包含排除）**、目录行汇总与 BC5 中央状态/同步脊柱列、子目录“设为基准文件夹”与面包屑导航、跨侧拖拽、`F2` 内联改名、右键快捷排除、`Shift+F5` 局部增量刷新、级联 HTML 与目录级 `.patch` 报告、规则与结构化比较、独立 `FolderFilterBar`、归档原地展开、`.bfcsnap` 快照、批处理重命名与回收站安全删除。 |
| Folder Sync / Merge | 增强支持 | 独立文件夹同步主页卡片（逐项冲突裁决、自定义时间容差、空目录同步、覆盖前版本化备份）；三方文件夹合并全后台可取消扫描/复制、**单遍三方流式读盘、包含/排除与隐藏文件过滤、符号链接/目录联接安全跳过与汇总提示**、多选批量裁决与筛选栏、双击冲突行自动打开并启动 `TextMergePage` 且按 `Ctrl+S` 后自动回传“已手动合并”状态；仅覆盖本地普通文件夹。 |
| Table | 增强支持 | **默认双栏电子表格网格视图 `TableGridView`（512 列单一真源、零截断、多选 `Ctrl+C` 复制 TSV、1-based 列规则 UI）**、**旧版 Excel `.xls`（BIFF5/BIFF8，静态 `libxls`）多工作表只读比较**、**不重要列次要差异（Minor）标记与一键隐藏次要差异**、**无键乱序行内容对齐**、双击内联编辑、单元格与整行 `L↔R` 异步写回、CSV/TSV 原编码写回、`.xlsx` 保留多工作表与样式原位写回、多表 HTML/ODS/JSONL/SQLite 只读比较、列级跨名映射与每列独立类型/容差、底部单元格差异详情、表头重排、快滤、排序及 HTML/CSV/PDF 报告。 |
| Picture | 增强支持 | **多尺度自动像素对齐**、**并排 EXIF / ICC 元数据差异面板**、**单侧独立旋转（0°/90°/180°/270°）与水平/垂直翻转真实像素比对**、**自动闪烁（Flicker）对比模式**、**单通道独立差异比对（R/G/B/A/RGBA）与人眼感知色差容差（CIE76 / Redmean）**、并排原图/差异热力图、卷帘滑块（Split Slider）、洋葱皮叠透（Onion Skin）、Mismatch 强度图 / XOR、`Ctrl+滚轮` 缩放与拖拽平移、X/Y 偏移微调、透明 PNG 棋盘格底纹、实时 RGBA 差值详情、忽略指定色与右键吸管拾色、差异区域导航与 PNG/PDF 导出。 |
| Archive | 可写增强支持 | **纯 `libarchive` 单轨 ZIP / ZIP64 / TAR / TAR.GZ / TGZ / GZ / 7z / RAR** 多格式树形比较与跨格式比对、**加密 ZIP（ZipCrypto / WinZip AES-128 / AES-256，基于 Windows CNG）会话级内存密码解密比对与安全提取**（CLI `--archive-password` 零回显，加密 7z/RAR 返回中文解压指引）、**原子可写 ZIP 与 TAR/TAR.GZ 归档引擎**（跨包复制/删除/添加本地文件、防 ZipSlip 与加密包写保护）及安全条目/子树后台提取。 |
| PE / Version | 元数据增强 | EXE/DLL 的 PE 头、版本资源、导入表、**深度导出表**（模块名、序号基址、序号/转发目标与全表 SHA-256 摘要）与**离线只读 Authenticode 签名证书详情**（主体、颁发者、序列号、指纹与有效期 UTC，零网络查询，支持快滤与仅看差异）。 |
| Media | 标签与封面 | MP3、FLAC、MP4、OGG、Opus 等媒体标签字段比较，支持 **ID3v2 / FLAC / MP4 内嵌封面提取与后台解码并排缩略图差异对比**（支持快滤与仅看差异）。 |
| Registry | 文件与只读快照 | `.reg` 导出文件比较、**Windows 本机注册表树严格只读快照对比**（仅 `KEY_READ` 权限、「本机键…」选择器与 `reg://` 会话往返）、相同项显示、快滤与 `.reg` 补丁导出；绝不修改实机注册表。 |

所有工作流统一实现 `IWorkflowPage` 契约，共用标签页、**同窗左右分屏（Split View）**、多窗口（`Ctrl+N` / 拖出标签）、**窗口切回外部修改检测横幅**、Apple 分 Tab `SessionRulesDialog`、**按工作流会话默认模板**、**自定义文件格式通配符掩码**（同步驱动 GUI 路由与 CLI `--auto-compare`）、偏好与快捷键总线（`PreferencesBus`）、原生刷新率平滑滚动、全局 `Ctrl+滚轮` 等宽缩放、会话/工作区保存、三区拖放输入、11/11 打印预览与中文状态提示。

## 快速开始

1. **推荐安装方式**：直接运行正式版本目录中的全简体中文单文件安装程序 **`Compare_v8.0.1_Setup_x64.exe`**。安装与卸载向导全部界面均为简体中文；检测到本机已安装旧版/同版时会在向导界面**显式提示版本号与旧目录**，提供“先自动卸载旧版再升级安装（保留个人会话与工作区）”或“仅卸载旧版并退出”选择，目标目录已有绿色版时亦会显式弹窗确认；默认按当前用户安装（无需管理员权限，不弹 UAC，也可切换为所有用户安装），支持桌面快捷方式、首装可选勾选 Windows 资源管理器右键比较菜单（含双选直比与两步法）与 `.bfcsession` / `.bfcworkspace` 双击关联，并支持一键干净卸载。
2. **绿色便携方式**：也可复制正式版本目录中的整个 `Compare/` 文件夹（纯 Qt Widgets 零 QML/D3D 依赖、体积约 `45 MiB`、无需解压、零外部系统工具依赖）到目标电脑，直接启动 `Compare.exe`；不要只复制单个 EXE。
3. 启动后默认进入纯 Qt Widgets Apple 现代主页，按 **`Ctrl+K`** 可随时呼出全局命令面板，按 **`F1`** 可打开仿 BC5 非模态离线帮助中心（按当前工作流直达章节），按 **`Ctrl+P`** 可对当前比较结果直接打印预览或导出 PDF；全 11 类工作流均支持 `Ctrl+滚轮` / `Ctrl+`/`Ctrl-`/`Ctrl+0` 联动缩放，并在设置页提供深浅主题独立差异调色盘、**13 项自定义快捷键** 以及 **资源管理器 / Windows 11 顶层右键菜单** 一键配置。
4. 比较完成后，可以使用差异导航、过滤、复制/采用、合并或报告功能；需要再次使用时保存会话或工作区。

文件和文件夹也可以通过 Windows 资源管理器中的 Compare 菜单双选直比，或先选择左侧再与已选左侧比较；在设置 → 工具集成中可一键注册经典 COM 菜单或 Windows 11 顶层一级右键菜单（Sparse MSIX）。

## 文件操作安全

- 删除操作会先请求确认，并只尝试将文件移入回收站，不会静默永久删除。
- 移动、复制、删除和重命名前会检查源对象、目标路径和并发替换情况；所有文本/合并/CSV/补丁落盘统一经由 `AtomicDocumentWriter` 校验外部修改快照、保留原编码并原子提交。
- 符号链接、快捷方式语义、目录联接、越界目标、相同或相互嵌套的左右根目录会被拒绝并显示中文原因。
- 三方 Merge 和 Sync 先生成预览，确认后写入独立输出或执行计划；失败时保留恢复记录。

## 已知限制

- 当前产品范围是本地工作流；远程、FTP、SFTP、VFS、云存储和版本控制不在本版本范围内。
- Binary 使用 64 位偏移和有界流式读取，不把整个大文件装入内存。实际速度、内存和取消延迟取决于目标机器和输入数据。
- Text 实时编辑总量上限为 64 MiB（较小内容支持停止输入后自动重比）；超过 64 MiB 的超大文本自动切换至 `QGlyphRun` 恒定低内存分页虚拟双栏视图（支持 64 位分页浏览、差异/行内高亮、地图跳转、流式查找、选区复制，以及基于 `PagedTextPatch` 的逐差异块左↔右轻量采纳、256 步撤销/重做与后台流式原子写盘）。三方合并支持 JSON/YAML（含多文档 `---`）/XML/TOML/INI 树级结构化语义合并与 `git mergetool` 集成；超高分辨率图像（`>64 MP`，如 `324 MP`）走 WIC 滑窗分条流式比对并原生支持翻转与 180° 旋转。
- HTML 表格支持多表、`rowspan`/`colspan` 与自动编码识别，输入上限为 64 MiB，仅只读比较不支持写回。
- XLSX/XLS 电子表格导入限制为 64 MiB 包和每个工作表 1,000,000 个单元格；支持合并单元格双模式、公式缓存值/公式文本双模式及 `.xlsx` 保留多工作表与既有格式的单元格/整行原位写回；旧版 `.xls`（BIFF5/BIFF8）经静态编入的 `libxls` 提供多工作表只读对比（不支持 `.xls` 写回、加密 `.xls` 或实时公式重算）。
- 归档比较基于纯 `libarchive` 单轨支持 ZIP/ZIP64、TAR/TAR.GZ/TGZ/GZ、7z 与 RAR 树形比对与安全提取；**支持加密 ZIP（ZipCrypto / WinZip AES-128 / AES-256）会话级密码解密只读比对与安全提取**（加密 7z/RAR 提示先解压后比对）；**未加密 ZIP 与 TAR/TAR.GZ 归档支持原子跨包复制、删除与添加本地文件**，文件夹比较支持归档原地展开浏览。
- Folder 操作当前只覆盖本地普通文件；网络共享、云占位文件、硬链接、ACL、备用数据流没有完整保证。

## 发布与验证

当前最新正式发版为 **v8.0.1**（构建号 `20261228_224800`，Batch 1–4 全面交付、独立对抗审查复审 GO 0 P0 / 0 P1、21/21 重构总账清零、19/19 热路径 0 违规、`OVER_900_CPP = 0`、75/75 离屏 + 72/72 实窗 CTest、`23/23` 自检、`26` 条棘轮/下限、`2,197` 畸形 + `68` 工作流 + `21` GB 级大样本 + `52/52` 100%/150% DPI 实窗与 `gate.ps1` / `audit_install.ps1`（`GUARD_CF+CETCOMPAT`、`pathLeak=0`）全绿）。正式版本的构建信息、验收清单与更新记录见：

- [本版发行说明](Source/release/v8.0.1/README.md)
- [正式构建信息](Source/release/v8.0.1/BUILD_INFO.txt)
- [正式发布与验收清单](Source/release/v8.0.1/TASK_CHECKLIST.md)
- [上一版发行说明 (v8.0.0)](Source/release/v8.0.0/README.md) · [完整更新日志](CHANGELOG.md)
- [开源许可证（GPLv3）](LICENSE) · [贡献指南](CONTRIBUTING.md)

## 相关文档

- [源码维护说明](Source/README.md)
- [迭代路线图](ITERATION_PLAN.md)
- [本机性能基线](Source/docs/PERFORMANCE_BASELINE.md)
- [第三方声明](Source/THIRD_PARTY_NOTICES.md)
