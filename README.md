# Compare 对比大师

> **English Overview**: **Compare** is an open-source (GPLv3), native Windows 10/11 x64 local file, folder, text, binary/hex, table, image, archive, PE, media, and registry comparison, 3-way merge, and sync application built with C++20 and Qt 6.8. Key capabilities include >100 GB bounded streaming binary diff, unified virtual-gap hex editing with bookmarks & column headers, wildcard masked hex search, 64-bit offset history & streaming `.bfcpatch` patches; single-mode live aligned text editing with flicker-free async refresh, viewport-clipped diff bridges, full-viewport inline diffs, 14-language multiline syntax/comment-aware diff, Unified Diff `.patch` export/apply, 10 built-in unimportant-text rule presets, bookmark cycling & persisted manual alignments; Myers/Patience 3-way & 2-way text merge with colored source-origin gutters, synchronized source search & `Ctrl+Z` undo; multi-threaded progressive-streaming folder compare with directory-row aggregation, BC5-style status/sync spine, Set-as-Base breadcrumbs, cross-side drag-and-drop, inline `F2` rename, instant in-memory exclude, archive expansion, `.bfcsnap` snapshots, incremental subset refresh, cascade HTML & multi-file `.patch` reports, plus single-pass 3-way folder merge; 512-column dual-pane spreadsheet table diff with multi-cell TSV copy, lossless CSV/TSV & in-place multi-sheet `.xlsx` writeback; multi-scale auto-align / EXIF & ICC / flicker / per-side transform image diff; CLI `--patch` / `--include-file-diffs`; per-workflow session default templates & custom file-format masks; safe archive subtree extraction, PE exports & offline Authenticode inspection, media embedded cover-art diff, read-only live Windows registry snapshot diff; and a Fluent light/dark UI with global `Ctrl+Wheel` zoom and 13 customizable shortcuts. Local workflows only (no remote/FTP/cloud/VCS).

Compare 对比大师是 Windows 10/11 x64 上的本地文件比较、合并和同步工具。

当前正式版本为 **v6.6.0**（全工作流 716 MB 真实文件硬伤彻底清零 + Beyond Compare 5 默认对齐 + Content-First 视觉瘦身与 Fluent 2.0 丝滑体验底座：修复 HTML 表格崩溃/14 MB XLSX/120 列公式表/30 MB CSV/1 MB 单行 JS/55 MB 大日志 0.27s 提速/三方合并密集冲突/文件夹大小+时间快比与单锁文件容错/二进制邻近重对齐/24 MP 实拍图与多页 TIFF 逐页检测/MP4·MOV·MKV·MP3 真实流解析与四大查看器列宽调色盘统一；全 11 页顶部 Chrome 压缩至 2 排、图片改默认 2 上 1 下、根治激活标签首字被吞并落地 60/120Hz 平滑滚动、6px→10px 悬停展宽细滚动条、全页紧凑路径历史、双侧发光拖放遮罩、可撤销 Toast、标签进度环与总览条悬停快览气泡；全库 **328 个生产文件 100% ≤ 800 行**且 `0` 历史豁免、14/14 守卫自检与 17/17 棘轮/下限全绿、716 MB 真实样本库 `3,133/3,133` 文件 100% 实测通过），构建号为 `20261217_210000`（本地打包目录 `Final_Releases/v6.6.0_20261217_210000/` · 单文件安装包 `Compare_v6.6.0_Setup_x64.exe`）。[本版发行说明](Source/release/v6.6.0/README.md) · [完整更新日志](CHANGELOG.md)

Compare 面向本地文件和文件夹工作流，提供双栏比较、差异导航、合并、同步、会话保存和工作区恢复。它参考公开的常用比较工作流，使用自己的代码和资源；不承诺兼容其他产品的专有格式、脚本或退出码。

## 主要功能

| 工作流 | 状态 | 当前范围 |
| --- | --- | --- |
| Binary / Hex | 增强支持 | 64 位偏移、有界流式读取（本机 4 GB 非稀疏实测 `4.51s` / `907.8 MiB/s`、恒定 `258.4 MiB` 峰值内存、取消 `24ms`）、每标签独立实例与独立比对/搜索线程、**64 位流式 `.bfcpatch` 二进制补丁导出与正反向应用**（SHA-256 前后校验与尾部截断/扩展）、**`Alt+Left`/`Alt+Right` 偏移导航历史**、增删字节虚拟空隙对齐与对侧内存未保存修改实时联动（统一绘制原语、首半字节 `A_` 实时反馈、`00..0F` 列头与画布 `◆ 书签`）、选区/差异块左↔右一键复制合并（支持 `Ctrl+Z` 撤销）、内联查找替换栏 `HexSearchBar`（含 `DE ?? A? ?F` 通配符掩码搜索）、底部数值解码栏 `HexInspectorBar`、HTML/JSON/CSV/PDF 报告与打印预览。 |
| Text | 增强支持 | **视口裁剪贝塞尔差异连接桥（滚出 1px 也不消失）与全视口可见行高对比度字符级差异**、**后台异步差量刷新对齐态实时编辑（彻底消除打字全屏闪烁）**、**`CRLF`/`LF` 换行可视化标志、可点击差异总览条与软换行行高同步**、标准 Unified Diff (`.patch`/`.diff`) 导出与正反向应用向导（可配上下文、±50 模糊偏移定位、冲突高亮预览与原编码安全落盘）、10 项工程不重要文本规则预设与字符级内联差异降级、`F2`/`Shift+F2` 书签循环与手工对齐持久化、独立内联 `TextFindBar`、同行多处字符差异跳转、14 语言跨行状态机词法高亮与语言感知注释忽略、JSON/XML/INI 结构化预处理与规范化导出、轻盈折叠条、剪贴板直接比较、UTF-8/UTF-16/GB18030 自动探测与原编码安全写盘、移动块检测、等价替换规则、`.docx`/`.pdf` 只读纯文本提取比较以及 HTML/CSV/PDF 报告与打印预览。 |
| Text Merge | 增强支持 | **Myers / Patience 三方与两方合并引擎**（任意跨度大块增删不失步，两方支持手工锚定对齐）、**输出窗格左/中/右彩色来源归属条与沟槽点击切换采纳**、**三源窗格同步滚动/全篇差异着色/解除 1 MiB 截断/`Ctrl+F` 搜索/冲突汇总统计与“先右后左”采纳**、动态 `QTextCursor` 冲突区间（手改不破坏剩余冲突导航）、局部编辑完整保留 `Ctrl+Z` 撤销栈、选区级局部采纳、原编码/BOM/行尾无损保存与一键 `Ctrl+S` 回传文件夹合并状态。 |
| Folder | 增强支持 | **多线程并发枚举与比对 + 渐进式流式显示**（本机 5 万文件/侧实测快速 `7.21s` / `6,934.5 files/s`，精确内容 `10.76s` / `4,648.2 files/s`，取消 `18ms`）、**目录行汇总子目录差异状态/文件数/总字节数并着色 + BC5 中央状态与同步方向脊柱列（`=`/`≠`/`→`/`←`/`×`）**、**子目录“设为基准文件夹”+ 顶部可点击面包屑导航、跨侧拖拽复制/移动、`F2` 原地内联改名、右键快捷排除免全盘重扫**、选中项/子目录 `Shift+F5` 局部增量刷新、可折叠子文件差异级联 HTML 报告与目录级多文件 `diff --git` `.patch` 导出、规则比较联动 JSON/XML/INI 结构化规范化与不重要正则过滤、独立 `FolderFilterBar`（目录段匹配与扫描期剪枝、内置忽略预设与过滤历史）、归档原地展开与 `.bfcsnap` 目录快照、BC 风格父子会话联动、批处理批量重命名、回收站安全删除与 HTML/CSV/PDF 报告。 |
| Folder Sync / Merge | 增强支持 | 独立文件夹同步主页卡片（逐项冲突裁决、自定义时间容差、空目录同步、覆盖前版本化备份）；三方文件夹合并全后台可取消扫描/复制、**单遍三方流式读盘、包含/排除与隐藏文件过滤、符号链接/目录联接安全跳过与汇总提示**、多选批量裁决与筛选栏、双击冲突行自动打开并启动 `TextMergeDialog` 且按 `Ctrl+S` 后自动回传“已手动合并”状态；仅覆盖本地普通文件夹。 |
| Table | 增强支持 | **默认双栏电子表格网格视图 `TableGridView`（底层与 UI 统一 512 列单一真源、零 256 字截断、网格多选 `Ctrl+C` 复制完整 TSV 选区、1-based 列规则 UI 与 0-based `.bfcsession` 无损兼容）**、垂直/水平滚动与列宽/选区联动、`[忽略]` 与跨名映射列头、双击内联编辑、单元格与整行 `L↔R` 异步写回（支持一键切回经典 11 列摘要视图并持久化）、CSV/TSV 原编码无截断写回、`.xlsx` 保留多工作表与样式原位写回（非 XLSX 自动隐藏选表行）、多表 HTML（`rowspan`/`colspan`/多编码）只读比较、列级跨名映射与每列独立类型/容差、底部单元格差异详情与自动数值差、表头重排、快滤、排序及 HTML/CSV/PDF 报告与打印预览。 |
| Picture | 增强支持 | **多尺度自动像素对齐**、**并排 EXIF / ICC 元数据差异面板**、**单侧独立旋转（0°/90°/180°/270°）与水平/垂直翻转真实像素比对**、**自动闪烁（Flicker）对比模式**（150–2000ms 可调与单步切换）、并排原图/差异热力图、实时卷帘滑块（Split Slider）、洋葱皮叠透（Onion Skin）、Mismatch 强度图 / XOR、R/G/B/A 单通道切换、`Ctrl+滚轮` 缩放与拖拽平移、X/Y 像素偏移微调、透明 PNG 棋盘格底纹、实时 RGBA 差值详情、忽略指定色与右键吸管拾色、差异区域导航与 PNG/PDF 导出。 |
| Archive | 只读增强支持 | **ZIP / ZIP64 / TAR / TAR.GZ / TGZ / GZ / 7z / RAR** 多格式只读树形比较与跨格式比对（支持 UTF-8 与 GB18030 中文文件名、加密包提示与快速过滤）、**安全条目与子树后台提取**（路径穿越/非法字符拦截与防压缩炸弹体积上限），双击条目自动临时解压（单文件 64 MiB 上限、退出清理）并路由内容比较；不修改原归档内容。 |
| PE / Version | 元数据增强 | EXE/DLL 的 PE 头、版本资源、导入表、**深度导出表**（模块名、序号基址、序号/转发目标与全表 SHA-256 摘要）与**离线只读 Authenticode 签名证书详情**（主体、颁发者、序列号、指纹与有效期 UTC，零网络查询，支持快滤与仅看差异）。 |
| Media | 标签与封面 | MP3、FLAC、MP4、OGG、Opus 等媒体标签字段比较，支持 **ID3v2 / FLAC / MP4 内嵌封面提取与后台解码并排缩略图差异对比**（支持快滤与仅看差异）。 |
| Registry | 文件与只读快照 | `.reg` 导出文件比较、**Windows 本机注册表树严格只读快照对比**（仅 `KEY_READ` 权限、「本机键…」选择器与 `reg://` 会话往返）、相同项显示、快滤与 `.reg` 补丁导出；绝不修改实机注册表。 |

所有工作流统一实现 `IWorkflowPage` 契约，共用标签页、多窗口（`Ctrl+N` / 拖出标签）、**按工作流会话默认模板**、**自定义文件格式通配符掩码**（同步驱动 GUI 路由与 CLI `--auto-compare`）、偏好与快捷键总线（`PreferencesBus`）、全局 `Ctrl+滚轮` 等宽缩放、会话/工作区保存、拖放输入、11/11 打印预览与中文状态提示。

## 快速开始

1. **推荐安装方式**：直接运行正式版本目录中的全简体中文单文件安装程序 **`Compare_v6.6.0_Setup_x64.exe`**。安装与卸载向导全部界面均为简体中文；检测到本机已安装旧版/同版时会在向导界面**显式提示版本号与旧目录**，提供“先自动卸载旧版再升级安装（保留个人会话与工作区）”或“仅卸载旧版并退出”选择，目标目录已有绿色版时亦会显式弹窗确认；默认按当前用户安装（无需管理员权限，不弹 UAC，也可切换为所有用户安装），支持桌面快捷方式、Windows 资源管理器右键比较菜单（含双选直比与两步法）与 `.bfcsession` / `.bfcworkspace` 双击关联，并支持一键干净卸载。
2. **绿色便携方式**：也可复制正式版本目录中的整个 `Compare/` 文件夹（211 个文件，无需解压）到目标电脑，直接启动 `Compare.exe`；不要只复制单个 EXE。
3. 启动后默认进入 960px 居中现代主页，按 **`Ctrl+K`** 可随时呼出全局命令面板，按 **`Ctrl+P`** 可对当前比较结果直接打印预览或导出 PDF；全 11 类工作流均支持 `Ctrl+滚轮` / `Ctrl+`/`Ctrl-`/`Ctrl+0` 联动缩放，并在设置页提供深浅主题独立差异调色盘与 **13 项自定义快捷键** 实时多窗口同步。
4. 比较完成后，可以使用差异导航、过滤、复制/采用、合并或报告功能；需要再次使用时保存会话或工作区。

文件和文件夹也可以通过 Windows 资源管理器中的 Compare 菜单双选直比，或先选择左侧再与已选左侧比较。Windows 11 中该菜单位于“显示更多选项”中。

## 文件操作安全

- 删除操作会先请求确认，并只尝试将文件移入回收站，不会静默永久删除。
- 移动、复制、删除和重命名前会检查源对象、目标路径和并发替换情况；所有文本/合并/CSV/补丁落盘统一经由 `AtomicDocumentWriter` 校验外部修改快照、保留原编码并原子提交。
- 符号链接、快捷方式语义、目录联接、越界目标、相同或相互嵌套的左右根目录会被拒绝并显示中文原因。
- 三方 Merge 和 Sync 先生成预览，确认后写入独立输出或执行计划；失败时保留恢复记录。

## 已知限制

- 当前产品范围是本地工作流；远程、FTP、SFTP、VFS、云存储和版本控制不在本版本范围内。
- Binary 使用 64 位偏移和有界流式读取，不把整个大文件装入内存。实际速度、内存和取消延迟取决于目标机器和输入数据。
- Text 编辑、三方合并、图片解码和部分结构化比较有各自的内存或临时磁盘边界。Text 编辑总量上限为 64 MiB；较小内容支持停止输入后自动重比。
- HTML 表格支持多表、`rowspan`/`colspan` 与自动编码识别，输入上限为 64 MiB，仅只读比较不支持写回。
- XLSX 导入与原位写回限制为 64 MiB 包和每个工作表 1,000,000 个单元格；支持合并单元格双模式、公式缓存值/公式文本双模式及保留多工作表与既有格式的单元格/整行写回，不支持旧版 `.xls` 与实时公式重算。
- 归档比较支持 ZIP/ZIP64、TAR/TAR.GZ/TGZ/GZ、7z 与 RAR 只读比对、树形浏览、安全条目/子树提取、加密包提示及条目临时解压（单文件 64 MiB 上限），文件夹比较支持归档原地展开浏览，不修改原归档内容。
- Folder 操作当前只覆盖本地普通文件；网络共享、云占位文件、硬链接、ACL、备用数据流没有完整保证。

## 发布与验证

**v6.6.0** 完成了完整 L2 里程碑空树清洁构建、全库 716 MB / 3,133 文件（11/11 目录 100%）真实样本实测验收、44 轮 100%/150% 物理桌面实窗验收、独立对抗审计与零豁免架构门禁验证（运行目录 `Compare/` 共 `211` 个文件、`125,390,062` 字节；单文件安装包 `Compare_v6.6.0_Setup_x64.exe` 为 `52,366,720` 字节，SHA-256 `BEE41C14CE607AB9305D5A163B88F743107E5BBB5071F93621D024D985C95C8E`），包含完整的 `v6.6.0_20261217_210000` 正式包、`INSTALLER_SHA256.txt`、纯净运行目录 `Compare/` 与源码归档（零 ZIP）。

空树配置（`8.77s`）与全量 Release 构建（`520` 目标，`261.69s`，`HEADER_DEPENDENCIES_READY`）通过，CMake **A5 6 层无 UI 核心 + A6 8 模块 UI（6 业务库 `PRIVATE` 物理隔离）+ 14/14 守卫自检 + 17/17 棘轮/下限（15 条棘轮全 `0/0`，`Tests_QtAssertion_Floor = 3028 >= 2847`，`Tests_RequireAssertion_Floor = 1863 >= 1674`）+ 全库 328 个生产文件 100% ≤ 800 行（`0` 历史豁免）** 全部通过（`gate.ps1 -Mode Full -OffscreenTests` 与 `RevertCheck` 均全绿，SHA-256 完整性校验通过），完整 CTest **55/55**（`113.20s`）全部通过，QML lint（`3.62s`）与依赖审计（`25` 直接依赖 / `19` app-local）零违规，716 MB 真实样本库 `96/96` CLI（11/11 目录 `3,133/3,133` 文件 100% 覆盖）与全 11 类工作流 `44/44` 轮 100%/150% Windows 物理实窗回归（全部 `stderr=empty`）全部通过；最终目录 `Final_Releases/v6.6.0_20261217_210000/Compare` clean-PATH CLI 与 100%/150% GUI 实窗验证全部通过。

正式版本的构建信息、验收清单与更新记录见：

- [正式构建信息](Source/release/v6.5.0/BUILD_INFO.txt)
- [正式发布与验收清单](Source/release/v6.5.0/TASK_CHECKLIST.md)
- [本版发行说明](Source/release/v6.5.0/README.md) · [完整更新日志](CHANGELOG.md)
- [开源许可证（GPLv3）](LICENSE) · [贡献指南](CONTRIBUTING.md)

## 相关文档

- [源码维护说明](Source/README.md)
- [迭代路线图](ITERATION_PLAN.md)
- [本机性能基线](Source/docs/PERFORMANCE_BASELINE.md)
- [第三方声明](Source/THIRD_PARTY_NOTICES.md)
