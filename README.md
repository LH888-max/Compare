# Compare 对比大师

> **English Overview**: **Compare** is an open-source (GPLv3), native Windows 10/11 x64 local file, folder, text, binary/hex, table, image, archive, PE, media, and registry comparison, 3-way merge, and sync application built with C++20 and Qt 6.8. Key capabilities include >100 GB bounded streaming binary diff & virtual-gap hex editing, 14-language multiline syntax/comment-aware text diff & dynamic 3-way merge (`Ctrl+Z` undo, JSON/XML/INI normalization), lossless original-encoding CSV writeback, folder sync/merge with archive expansion and `.bfcsnap` snapshots, and a Fluent light/dark UI with global `Ctrl+Wheel` zoom and 13 customizable shortcuts. Local workflows only (no remote/FTP/cloud/VCS).

Compare 对比大师是 Windows 10/11 x64 上的本地文件比较、合并和同步工具。

当前正式版本为 **v6.1.1**（在 `v6.1.0` 基础上完成全 6 批架构清债与五大底座 100% 收口：全 11 类工作流接入 `IWorkflowPage` 与单源会话持久化、全库 100% 切换 `AsyncTaskHost` 清零 13 个旧线程类、`AtomicDocumentWriter` 统一落盘与表格后台异步写回、`CompareWindow`/`TextCompareDialog` 模块化拆分、`bfc_io` 独立分层、CLI/GUI 共享 `workflowrouter` 与 `--auto-compare`、9/9 CMake 棘轮机械守卫与 `Source/tests/{t1_core,t2_ui,t3_shell}` 分层重组），构建号为 `20261209_144500`。[打开本版发布目录](Final_Releases/v6.1.1_20261209_144500/) · [单文件安装包 `Compare_v6.1.1_Setup_x64.exe`](Final_Releases/v6.1.1_20261209_144500/Compare_v6.1.1_Setup_x64.exe)

Compare 面向本地文件和文件夹工作流，提供双栏比较、差异导航、合并、同步、会话保存和工作区恢复。它参考公开的常用比较工作流，使用自己的代码和资源；不承诺兼容其他产品的专有格式、脚本或退出码。

## 主要功能

| 工作流 | 状态 | 当前范围 |
| --- | --- | --- |
| Binary / Hex | 增强支持 | 64 位偏移、有界流式读取（本机 4 GB 非稀疏实测 624.6 MiB/s 写入级吞吐 / 1.15 GiB/s 峰值）、每标签独立实例与独立比对/搜索线程、增删字节虚拟空隙对齐与对侧内存未保存修改实时联动、选区/差异块左↔右一键复制合并（支持 `Ctrl+Z` 撤销）、内联查找替换栏 `HexSearchBar`、底部数值解码栏 `HexInspectorBar`、HTML/JSON/CSV/PDF 报告与打印预览。 |
| Text | 增强支持 | 双栏水平可拖拽分栏、平滑贝塞尔差异连接带与悬停就地原子采纳胶囊、独立内联 `TextFindBar`（双侧/左/右/当前范围、整词、正则、匹配计数与真实源文件行号）、同行多处字符差异跳转、14 语言跨行状态机词法高亮与语言感知注释忽略（含 YAML/Shell/PowerShell/CMake）、JSON/XML/INI 结构化预处理状态标识与一键规范化导出、轻盈折叠条、剪贴板直接比较、UTF-8/UTF-16/GB18030 自动探测与原编码原子写盘、移动块检测、等价替换规则、`.docx`/`.pdf` 只读纯文本提取比较以及 HTML/CSV/PDF 报告与打印预览。 |
| Text Merge | 增强支持 | 左侧、基准、右侧三方及空基准两方输入（支持原编码与 14 语言高亮）、动态 `QTextCursor` 冲突区间（手改不破坏剩余冲突导航）、局部原子编辑完整保留 `Ctrl+Z` 撤销栈、三源窗格行号与冲突联动滚动、手工锚定对齐、选区级局部采纳、绑定输出路径一键 `Ctrl+S` 保存并可回传文件夹合并状态。 |
| Folder | 增强支持 | 单遍 $O(N)$ 建树（本机 5 万文件/侧实测快速 5.14s / 精确 11.54s）、递归比较（可选隐藏文件与空子目录）、独立 `FolderFilterBar`（目录段匹配与扫描期剪枝、内置忽略预设与过滤历史）、归档原地展开与 `.bfcsnap` 目录快照（虚拟条目双击自动解压临时文件直开比对）、BC 风格父子会话联动与 `Ctrl+M`/`Ctrl+Alt+M` 原地翻页、`Alt+Up` 返回父目录、单侧孤立文件安全复制到对侧并前进、批处理与实时预览批量重命名、回收站安全删除与 HTML/CSV/PDF 报告。 |
| Folder Sync / Merge | 增强支持 | 独立文件夹同步主页卡片（逐项冲突裁决、自定义时间容差、空目录同步、覆盖前版本化备份）；三方文件夹合并全后台可取消扫描/复制、多选批量裁决与筛选栏、双击冲突行自动打开并启动 `TextMergeDialog` 且按 `Ctrl+S` 后自动回传“已手动合并”状态；仅覆盖本地普通文件夹。 |
| Table | 增强支持 | CSV、TSV、多表 HTML（`rowspan`/`colspan`/多编码）与 XLSX（合并单元格双模式、公式缓存值/文本双模式、左右独立异名工作表、跨格式比对）、列级跨名映射与每列独立类型/容差、单元格编辑并通过 `AtomicDocumentWriter` 按原编码与真实物理列无截断写回 CSV、底部单元格差异详情与自动数值差、表头重排、快滤、排序及 HTML/CSV/PDF 报告与打印预览。 |
| Picture | 增强支持 | 并排原图/差异热力图、实时卷帘滑块（Split Slider）、洋葱皮叠透（Onion Skin）、Mismatch 强度图 / XOR、R/G/B/A 单通道切换、`Ctrl+滚轮` 缩放与拖拽平移、X/Y 像素偏移微调、透明 PNG 棋盘格底纹、实时 RGBA 差值详情、忽略指定色与右键吸管拾色、旋转/翻转、差异区域导航与 PNG/PDF 导出。 |
| Archive | 只读增强支持 | **ZIP / ZIP64 / TAR / TAR.GZ / TGZ / GZ / 7z / RAR** 多格式只读树形比较与跨格式比对（支持 UTF-8 与 GB18030 中文文件名、加密包提示与快速过滤），双击条目自动临时解压（单文件 64 MiB 上限、退出清理）并路由内容比较；不修改归档内容。 |
| PE / Version | 元数据比较 | EXE/DLL 的 PE 头、版本资源、导入/导出表与数字签名结构化字段比较（支持快滤与仅看差异）。 |
| Media | 标签比较 | MP3、FLAC、MP4、OGG、Opus 等媒体标签字段比较（支持快滤与仅看差异）。 |
| Registry | 文件比较 | `.reg` 导出文件比较、相同项显示、快滤与 `.reg` 补丁导出；不提供在线 Registry 或 Hive 编辑。 |

所有工作流统一实现 `IWorkflowPage` 契约，共用标签页、多窗口（`Ctrl+N` / 拖出标签）、偏好与快捷键总线（`PreferencesBus`）、全局 `Ctrl+滚轮` 等宽缩放、会话/工作区保存、拖放输入、11/11 打印预览与中文状态提示。

## 快速开始

1. **推荐安装方式**：直接运行正式版本目录中的全简体中文单文件安装程序 **`Compare_v6.1.1_Setup_x64.exe`**（约 49.5 MB）。安装与卸载向导全部界面均为简体中文；检测到本机已安装旧版/同版时会在向导界面**显式提示版本号与旧目录**，提供“先自动卸载旧版再升级安装（保留个人会话与工作区）”或“仅卸载旧版并退出”选择，目标目录已有绿色版时亦会显式弹窗确认；默认按当前用户安装（无需管理员权限，不弹 UAC，也可切换为所有用户安装），支持桌面快捷方式、Windows 资源管理器右键比较菜单（含双选直比与两步法）与 `.bfcsession` / `.bfcworkspace` 双击关联，并支持一键干净卸载。
2. **绿色便携方式**：也可复制正式版本目录中的整个 `Compare/` 文件夹（211 个文件，无需解压）到目标电脑，直接启动 `Compare.exe`；不要只复制单个 EXE。
3. 启动后默认进入 960px 居中现代主页，按 **`Ctrl+K`** 可随时呼出全局命令面板，按 **`Ctrl+P`** 可对当前比较结果直接打印预览或导出 PDF；全 11 类工作流均支持 `Ctrl+滚轮` / `Ctrl+`/`Ctrl-`/`Ctrl+0` 联动缩放，并在设置页提供深浅主题独立差异调色盘与 **13 项自定义快捷键** 实时多窗口同步。
4. 比较完成后，可以使用差异导航、过滤、复制/采用、合并或报告功能；需要再次使用时保存会话或工作区。

文件和文件夹也可以通过 Windows 资源管理器中的 Compare 菜单双选直比，或先选择左侧再与已选左侧比较。Windows 11 中该菜单位于“显示更多选项”中。

## 文件操作安全

- 删除操作会先请求确认，并只尝试将文件移入回收站，不会静默永久删除。
- 移动、复制、删除和重命名前会检查源对象、目标路径和并发替换情况；所有文本/合并/CSV/补丁落盘统一经由 `AtomicDocumentWriter` 校验外部修改快照、保留原编码并原子提交。
- 符号链接、快捷方式语义、Junction、越界目标、相同或相互嵌套的左右根目录会被拒绝并显示中文原因。
- 三方 Merge 和 Sync 先生成预览，确认后写入独立输出或执行计划；失败时保留恢复记录。

## 已知限制

- 当前产品范围是本地工作流；远程、FTP、SFTP、VFS、云存储和版本控制不在本版本范围内。
- Binary 使用 64 位偏移和有界流式读取，不把整个大文件装入内存。实际速度、内存和取消延迟取决于目标机器和输入数据。
- Text 编辑、三方合并、图片解码和部分结构化比较有各自的内存或临时磁盘边界。Text 编辑总量上限为 64 MiB；较小内容支持停止输入后自动重比。
- HTML 表格支持多表、`rowspan`/`colspan` 与自动编码识别，输入上限为 64 MiB，仅只读比较不支持写回。
- XLSX 只读导入限制为 64 MiB 包和每个工作表 1,000,000 个单元格；支持合并单元格双模式与公式缓存值/公式文本双模式，不支持 `.xls`、实时公式重算或写回。
- 归档比较支持 ZIP/ZIP64、TAR/TAR.GZ/TGZ/GZ、7z 与 RAR 只读比对、树形浏览、加密包提示及条目临时解压（单文件 64 MiB 上限），文件夹比较支持归档原地展开浏览，不修改归档内容。
- Folder 操作当前只覆盖本地普通文件；网络共享、云占位文件、硬链接、ACL、备用数据流没有完整保证。

## 发布与验证

**v6.1.0** 完成了完整 L2 里程碑清洁构建与全量实窗回归（运行目录 `Compare/` 共 `211` 个文件、`123,835,500` 字节；单文件安装包 `Compare_v6.1.0_Setup_x64.exe` 为 `51,938,411` 字节），包含完整的 `v6.1.0_20261209_124000` 正式包、`INSTALLER_SHA256.txt`、纯净运行目录 `Compare/` 与源码归档（零 ZIP）。

空树配置与全量 Release 构建（`399/399`）通过，CMake **A5 5 层无 UI 核心 + A6 8 模块 UI 双向依赖守卫**通过，完整 CTest **51/51**（`151.45s`）全部通过，QML lint 与依赖审计零违规，100%/150% Windows 实窗主窗回归（各 `55/55`，`108.36s`/`110.22s`，`stderr=empty`）及 8 个核心模块套件共 16 轮 100%/150% 实窗回归（含 `test_shell_e2e`、`test_binarycomparepage`、`test_textcomparedialog`、`test_textmergedialog`、`test_foldercomparedialog`、`test_foldermergedialog`、`test_tablecomparedialog`、`test_imagecomparedialog`，全部 `stderr=empty`）全部通过；最终目录 `Final_Releases/v6.1.0_20261209_124000/Compare` clean-PATH CLI（`v6.1.0 20261209_124000`）与 100%/150% GUI 实窗启动全部通过。

正式版本的构建信息、校验与发布清单见：

- [正式构建信息](Final_Releases/v6.1.0_20261209_124000/BUILD_INFO.txt)
- [正式发布与验收清单](Final_Releases/v6.1.0_20261209_124000/TASK_CHECKLIST.md)
- [安装包 SHA-256 校验](Final_Releases/v6.1.0_20261209_124000/INSTALLER_SHA256.txt)
- [LATEST.txt](Final_Releases/LATEST.txt)
- [开源许可证（GPLv3）](LICENSE) · [贡献指南](CONTRIBUTING.md)

## 相关文档

- [源码维护说明](Source/README.md)
- [迭代计划](ITERATION_PLAN.md)
- [第三方声明](Source/THIRD_PARTY_NOTICES.md)
- [历史正式版本](Final_Releases/)
