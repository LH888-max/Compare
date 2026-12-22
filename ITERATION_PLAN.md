# Compare 对比大师 — 迭代路线图（v6.7.0–v7.2.0）

更新日期：2026-12-22 · 产品名：**Compare 对比大师**（可执行文件、CLI 与持久化契约保持 `Compare` 兼容） · 当前正式基线：**v7.2.0**（构建号 `20261222_152000`，Tag `v7.2.0`） · 工程规则：[AGENTS.md](AGENTS.md) · 完整历史变更见 [CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位与边界

- **目标**：立足本地文件/文件夹比较、合并与同步，坚持 **“先与 Beyond Compare 5 本地核心能力全面持平，再在性能、现代体验与工程自动化上持续优化反超”** 的长期路线，以**商业级零误报与零数据损坏、Content-First 高密度现代 Fluent 2.0 丝滑体验、大文件流式性能与专业算法深度**全面替代并超越 Beyond Compare 5 / WinMerge / FreeFileSync。
- **范围**：本地文件、文件夹、表格、图片、归档、注册表导出/只读快照、PE/版本、媒体标签与封面、三方合并与文件夹同步；**不做**远程、FTP/SFTP/WebDAV、VFS、云存储和 VCS。
- **底线**：保护 >100 GB 有界流式内存边界、纯净现代 v3 会话/工作区格式、回收站安全删除、100% 面向用户的自然简体中文界面；所有工作流交付必须通过**真实复杂脏样本库**（本地 `_real_samples/`，不入 Git）实测对标 BC5，禁止仅凭极简玩具用例验收。

---

## 2. 后续迭代规划

### v6.6.0 — 全工作流真实文件硬伤清零、BC5 默认对齐与 Content-First 视觉重构（L1×4 → L2，最高优先级）

> 触发根因：`v6.5.0` 虽然 55/55 自动化测试全绿，但在 `716.62 MB / 3,134` 文件重型真实样本库（`_real_samples/`）的 **70 组引擎压测 + 16 帧真实桌面窗口逐帧肉眼审计**中，实锤暴露了 HTML 表格段错误崩溃、微软 14 MB Excel 打不开、120 列 `.xlsx` 静默误报相同、30 MB CSV 严格引号拒读、1 MB 单行 JS 窗口未画出、相同文本正中白板、中文 PDF 提取全空/乱码、三方合并漏报 30/90 冲突且打开不自动执行、24 MP 实拍图整图单框、多页 TIFF 漏页、MP4/M4A/MOV/MP3 全线假相等、PE 导出单格截断、四大查看器列宽崩坏与标签首字被吞等一批高危硬伤。本版**暂停盲目堆新功能**，先彻底清零这批实测硬伤并同步落地 Content-First 高密度现代体验。

| 批次 | 主题与模块归属 | 核心交付（每项必须用 `_real_samples/` 对应翻车样本复验通过） | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.6.0-1** | **P0 路由、表格、文本与三方合并硬伤清零**<br/>`bfc_application` / `bfc_algorithms` / `bfc_ui_table` / `bfc_ui_text` / `bfc_shell` | ① **文件路由与启动**：修复 `.docx`/`.pdf` 误进二进制、`.svg` 误进文本；已开标签页跨类拖放自动切换正确工作流；支持 3 路径启动参数直接打开三方合并；<br/>② **表格（清零崩溃/拒读/漏差 + 对齐 BC5）**：修复 1.3 MB 复杂 HTML 表格 `0xC0000005` 闪退；修复微软 14.3 MB `.xlsx` 打不开与 `.xlsx` 漏读 `inlineStr`/选表错位（120 列公式表误报相同）；修复 30 MB CSV 严格引号拒读（改为宽松容错）；修复 GBK 财务 CSV 内嵌换行前两行被压扁、`差异 1/10000` 与绿行号矛盾、1 MiB 截停及金额列截断缺表头；`.xlsx` 默认改用 **`仅左上角`（锚点）**、智能表头/`A/B/C` 列标、按采样自适应列宽、清零 `列 0` 与 `0 到 4095` 残留、默认定位第 1 处差异；<br/>③ **文本比较**：修复 1 MB 单行压缩 JS 与 160 KB 尾 GBK 在真实 GUI 下阻塞未绘出窗口；修复相同文件（如 Win-1252）在“全部”模式下主文本区白板占位、元信息误标 `UTF-8` 且左边缘吃字；修复中文 PDF 提取全空/乱码（补齐基础 `ToUnicode`/流解析且空提取严禁报相同）与 DOCX 表格/嵌套段落；优化 55 MB 大日志流式对比耗时（当前 11.72s）；修复 Myers `8,000` 截断、>64 KiB 中文 GBK 漏检 + UI 手动切编码、`.jsonc` 注释与 64 位整数、`Ctrl+G`/书签真行号、默认关闭“隐藏次要差异”；<br/>④ **三方文本合并**：预填路径/会话载入后**自动执行三方合并**；修复顶部路径栏 `基\|左\|右` 与下方三窗格 `左\|基准\|右` 颠倒（内嵌到各自窗格上方并补全中文标签）及右框线裁字；修复纯 ASCII 基准丢失 GB18030/BOM、混合 CRLF/LF、以及实测漏报 30/90 处“同起点左插+右删改”冲突。 | L1（核心+`table`+`text`+`shell`） | 已完成（L1 门禁 55/55 全绿） |
| **v6.6.0-2** | **P0/P1 文件夹、二进制、图片与 4 查看器硬伤清零**<br/>`bfc_algorithms` / `bfc_ui_folder` / `bfc_ui_binary` / `bfc_ui_image` / `bfc_ui_viewers` | ① **文件夹比较/同步/合并**：默认改用 BC5 式**大小+修改时间（2s 容差）快比**并显示较新箭头（内容比对一键可切）；单锁文件/悬空软链局部标 `ReadError` 不毁整次比较；`.compare_backup` 自动排除并补全 `/` 边界；统一 Compare/Sync 容差与 DST；初始从根目录顶部展示且区分同秒内容不同；修复 `FolderMerge` 预填路径不自动分析、初始表头仅剩 1 列 `相对路径`、空表 4 按钮高亮可点、单侧删误判、非空输出留僵尸文件、双击二进制冲突硬开文本合并、补齐大小/修改时间列；<br/>② **二进制 / Hex**：取消 4 次失败/8 次尝试/64 段永久熔断，支持“修改+插删”邻近重对齐；修复文本替换按 hex 解析与未保存禁搜；Data Inspector 真解码 UTF-8/UTF-16；修复图例与实际高亮打架、`0x73` ASCII 点位丢失、元信息混入英文 `PM` 与未格式化 8 位字节；合并重复按钮并修正初始标签错字；<br/>③ **图片比较**：修复 24 MP 实拍图默认容差 0 退化为全画幅单框 `(0,0) 6000×4000`；支持**多页 TIFF 逐页检测**（根治漏页误报相同）；不同尺寸图改为**顶对齐**（消除高度差错位）、全部差异区域均标框且按缩放适配线宽；透明像素（`alpha == 0`）忽略隐藏 RGB；修复 >16 MP 坐标漂移与偏移裁切/占比口径；<br/>④ **4 查看器**：**Media** 全面根治 MP4/M4A/MOV/同标签 MP3 全线误报相同（解析时长/分辨率/帧率/`tkhd` 旋转角/编码/码率/采样率/声道/流校验）、修复 ID3v1 GBK 4/4 中文乱码、翻译 `MP4/Tag-a9746f6f`/FourCC/流派数字 `13` 为中文并支持 `.mkv` 容器；**Archive** 修复 ZIP DOS 时间 8h 时差、`方法` 数字 `8` 译为 `Deflate`/`Store`/`LZMA`、补齐修改时间/压缩后大小列（右对齐+人性化单位）、默认目录树；**Registry** 修复左侧差异概览条涂错颜色、选中空缺格深灰粗斜线刺眼、保留原始大小写、解码 `REG_EXPAND_SZ`/`REG_MULTI_SZ`/`REG_QWORD`、默认“全部”、修 PDF 报告列错位与表头术语；**PE** 导出符号（如 8,149 项）与导入函数支持分组/展开逐项比对、节按名称对齐、属性名去内部斜杠路径。 | L1（核心+`folder`+`binary`+`image`+`viewers`） | 已完成（L1 门禁 55/55 全绿，59/59 真实样本 + 28/28 实窗 DPI 全绿） |
| **v6.6.0-3** | **Content-First 空间瘦身、列宽纠偏与配色语义统一**<br/>`bfc_ui_kit` / 全 11 页 | ① **全面压缩顶部 Chrome（向 BC5 2 排看齐，内容区占比 ≥ 85%）**：Table 6 排→2 排（工作表迁底栏、过滤/复制精简整合、详情默认折叠）、Image 6 排→2 排且**废除三列窄条挤压横图**（改 2 上 1 下或可切换视图，消灭 >55% 死白区）、Binary 6 排→2 排（去常驻静态图例条）、FolderMerge 4 排→2 排（修正 2×2 路径栏布局）、Folder 根目录藏面包屑并收紧行高（一屏 13 行→25+ 行）、Text 精简默认底部区；<br/>② **全局视觉、列宽与配色纠偏**：修复**激活标签页左内边距不足导致首字母被吞**（跨页共性）；取消 `PairedResultView` 全局 `setStretchLastSection(true)` 末列强拉并**消除 PE/媒体/注册表左右重复的键名与状态列**（把 70%+ 宽度还给路径/属性/值）；取消相同行满屏薄荷绿底色与目录页三重绿色噪音，严禁拿 `Equal` 涂修改右侧单元格，4 查看器统一接入用户调色盘。 | L1（底座全量） | 已完成（L1 门禁 55/55 全绿，44/44 全 11 工作流实窗 DPI 全绿） |
| **v6.6.0-4** | **Fluent 2.0 丝滑手感 + 716 MB 真实样本全量验收 + L2 发版**<br/>`bfc_ui_kit` / `bfc_shell` / 全模块 L2 | ① **零占地现代 Fluent 2.0 丝滑底座**：真 Win11 Mica Alt 极薄顶栏与无缝标签带、6px→10px 悬停展宽现代细滚动条、60/120Hz 惯性平滑滚动与 `F7`/`F8` 缓动跳转（可设开关）、VS Code 式右上角浮层查找/替换栏、22px 一体化分段过滤胶囊、全 11 页统一紧凑路径历史下拉、拖放双侧发光遮罩、右下角非阻塞可撤销 Toast、标签后台旋转进度环、总览条悬停快览气泡与 `Ctrl+K` 超级命令面板；<br/>② **716 MB 真实样本库全量实测验收**（70 组引擎压测 0 崩溃/0 误报 + 16 帧**全屏最大化物理像素无裁切**实窗肉眼对标 BC5）+ 独立对抗审查 + 空树清洁构建、全量 CTest、`gate.ps1 -Mode Full & RevertCheck`、28 轮 100%/150% 物理实窗验收、Inno Setup 封包、clean-PATH 验机与双远端发布。 | L2 | 已完成（L2 门禁 55/55 全绿，96/96 全库 3,133/3,133 文件 100% + 44/44 实窗 DPI 全绿） |

### v6.7.0 — 专业算法深度护城河补齐 + BC5 双边实窗审计 P0/P1 清零（L1×3 → L2，已完成）

> 说明：本版在推进 4 项专业核心引擎能力的同时，将 `v6.6.0` vs `Beyond Compare 5.0.1` 全 11 类工作流（2560×1368）双边实窗审计中发现的全部 **7 项 P0 + 核心 P1** 按模块归属全部并入对应批次一并清零（注：BC5 截屏样本处于用户本机“只看不同”偏好设置，Compare 保持“全部”默认视图并提供顺手的仅看差异/上下文折叠切换）。

| 批次 | 主题与模块归属 | 核心交付（含 BC5 双边实窗 P0/P1 清零 + 真实复杂样本联网扩库） | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.7.0-1** | **全局 UI 底座 P0/P1 清零 + 二进制流式差量补丁与 Hex 升级**<br/>`bfc_io` / `bfc_algorithms` / `bfc_ui_kit` / `bfc_ui_binary` / `bfc_shell` | ① **全局底座 P0/P1**：彻底修复 12/14 页激活标签页长标题左端首字符裁切（`P0-7`）；彻底修复 `TextMerge` 与 `FolderMerge` 三路径 CLI 启动槽位颠倒，严格对齐标准 `left right base`（`P0-1`）；修复当前选中差异行被淡蓝选中态“洗白”问题；比对完成后收起右下角常驻刺眼纯蓝 `100%` 进度块；统一全页导航按钮为 `[上一处] [下一处]` / `[上一冲突] [下一冲突]`；清理仅左侧路径框不对称孤立图标；<br/>② **二进制流式差量补丁（`.bfcpatch` v2）**：升级支持**插入 / 删除 / 复制区间**的流式差量补丁（兼容 v1 只覆写补丁、保持 >100 GB 有界流式内存边界、完整校验和与原子应用/回滚）；<br/>③ **Hex 视图 P0/P1 清零**：解除 `差异 2000` 硬截断对左侧概览条的封锁（18 MB 密集差异文件 0%–100% 完整差异地图，`P0-4`）；修复状态栏分母与字节长度截断并补充精确字节数；支持宽屏自适应 **16 / 24 / 32 字节/行**；默认自动解析首处差异/偏移 0 数据解析器。 | L1（底座+`binary`+`shell`） | 已完成（L1 门禁 55/55 全绿，6/6 真实二进制样本 + 150% DPI 全屏实窗验图全绿） |
| **v6.7.0-2** | **表格整簿多工作表、`.xlsm`/`.ods`、高级容差 + 表格 P0/P1 清零**<br/>`bfc_algorithms` / `bfc_ui_table` | ① **表格 P0/P1 清零**：彻底修复差异单元格背景色“隐身”（如 `基准值`、`验收说明` 仅加粗无红底）与自动跳首处差异时横向滚偏切飞 `行号`/主键列（`P0-2`）；恢复 Excel `numFmt`（百分比/货币/日期）格式化渲染、数值列右对齐、收紧默认行高（向 24–26px 看齐，提升单屏可见行数 30%+）、新增表格全局差异概览条、状态栏补齐编码/分隔符/字节大小、突破 10,000 差异截断上限；<br/>② **整簿多工作表与新格式**：底部紧凑多工作表配对页签（带差异红点）取代全宽双下拉框；新增 **`.xlsm`** 与 **`.ods`** 解析支持（联网扩充多样真实 `.xlsm`/`.ods` 复杂样本入 `_real_samples/01_table`）；<br/>③ **高级容差与交互**：千分位/货币/百分比/多格式日期容差（同步生效于排序主键）；表头右键快捷设主键/排序/忽略/列类型；`.xlsx` 写回保留原日期类型与格式。 | L1（核心+`table`） | 已完成（L1 门禁 55/55、`RevertCheck`、`_real_samples/01_table` 37/37 及 100%/150% 实窗 + BC5 对照全绿） |
| **v6.7.0-3** | **文本语法元素级规则、词级行内 Diff、PDF 中文完整提取 + 文本/合并 P1 清零**<br/>`bfc_algorithms` / `bfc_ui_text` | ① **专业算法深度**：BC5 风格**语法元素级“重要 / 不重要”可视化规则编辑器**（注释、字符串、标识符、预处理、自定义正则独立开关与分色）；**词级行内 Diff**；PDF **`ToUnicode` CMap（`bfchar`/`bfrange`/CID）与 `/ObjStm` 对象流**中文完整提取（联网扩充真实复杂中文 PDF 样本入 `_real_samples/02_text`）；<br/>② **文本 & 三方合并 P1 清零**：修复状态栏语言标识恒显 `默认文本` 并补齐文件字节大小/修改时间/换行符；新增底部**当前行上下对齐详情对比栏**；加强浅色差异与注释行差异可读性、单行差异概览条最小 3px 保底、增强行侧块级复制按钮；三方合并精简顶栏与重复序号列、补齐与路径栏严格对齐的“左侧/基准/右侧”面板标题条、行内词级高亮、提升 `L/B/R` 来源按钮对比度、统一冲突计数口径并增加全局差异概览条。 | L1（核心+`text`） | 已完成（L1 门禁 55/55 全绿） |
| **v6.7.0-4** | **文件夹真双向同步 + 文件夹/图像/4 查看器 P0/P1 清零 + L2 发版**<br/>`bfc_algorithms` / `bfc_execution` / `bfc_ui_folder` / `bfc_ui_image` / `bfc_ui_viewers` / 全模块 L2 | ① **真双向同步引擎**：引入持久化同步状态库（根治“一侧删文件复活”与“双侧同改静默覆盖”冲突）+ **重命名 / 移动识别** + **`.gitignore` 级过滤语法**；<br/>② **文件夹/合并 P0/P1 清零**：修改时间列绝不截断日期（完整 `yyyy-MM-dd HH:mm:ss`）并校准目录时间口径（`P0-3`）、消除三列重复同步方向冗余、收紧行高至 ~24px；FolderMerge 补齐基准大小/时间列、汇总计数与非相同行底色；<br/>③ **图像/4 查看器 P0/P1 清零**：注册表废除 50/50 死平分栏根治 `系巨 ^`/`REG...ORD` 撞车与键路径 100% 截断（`P0-5`）；修复 PE 差异总数 `74` vs `89` 分裂（`P0-6`）、加宽属性列、解码 PE 十六进制标志位与行内高亮；图像差异图升级**显著(红) vs 容差内(蓝)**双色分层 + 明亮灰度 UI 底图 + 重构下方 75% 空白区（左实时容差/缩放滑块 + 中 2× 差异图 + 右元数据/区域列表，图顶栏标红不一致尺寸）；归档铺满宽屏补目录聚合大小与展开/折叠；媒体标签全中文化、左右封面居中并排对齐并补行内高亮与文件元信息；<br/>④ **L2 里程碑收官**：全 `_real_samples/` 100% 覆盖 + 100%/150% DPI + **重跑 Compare v6.7.0 vs BC5 28 张双边实窗截屏复验** + 清洁构建、`gate.ps1`、`RevertCheck`、Inno Setup 封包、clean-PATH 验机、合并 `main` 打 Tag `v6.7.0` 推双远端。 | L2 | 已完成（L2 门禁 55/55、`RevertCheck`、3,695/3,695 全库 100% + 100%/150% 实窗 + BC5 双边对照与正式封包全绿） |

### v6.8.0 — Windows 系统深度融入与自动化（L1×3 → L2，已完成）

| 批次 | 主题与模块归属 | 核心交付 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.8.0-1** | **Windows 10/11 原生现代右键扩展（`IExplorerCommand`）**<br/>`CompareShellExt` / `tools` / `installer` | 零 Qt 依赖纯原生 Win32/COM DLL（`CompareShellExt.dll`），支持动态显示 `与“<已选文件名>”比较`、2 项直比（根除 3 秒配对竞态）、3 项三方合并（标准 `left right base`）、文件夹背景右键与清除已选左侧；默认方案 A（纯 COM 注册表，零证书）+ 可选方案 B（`shell_ext/AppxManifest.xml` Sparse MSIX Win11 顶层菜单开关）；同步升级 `manage_explorer_integration.ps1` 与 `Compare.iss` 并自动清理旧静态菜单。 | L1（`CompareShellExt` + 脚本 + COM 单测） | 已完成本地提交（`test_shellext` + `test_explorer_integration_script` 全绿） |
| **v6.8.0-2** | **`@script.txt` 批处理自动化脚本引擎 & 全能 CLI**<br/>`bfc_application` | 新增独立 `scriptengine.{h,cpp}` 与 `cliautomation.{h,cpp}`：支持 `Compare.exe @script.txt` / `--script`、位置变量 `%1..%9` / `set` / `${var}` / `--var`、条件分支 `if-diff`/`if-equal`、过滤 `filter`、自动同步 `sync` 与三方合并 `folder-merge`；新增 `--folder-sync`（复用持久化双向状态库与重命名检测）、`--folder-merge`（含 `ConflictExit=4` 细粒度退出码）及 **JSON / XML / JUnit XML / SARIF 2.1.0** 机器可读报告。 | L1（CLI + 脚本 + 真实样本 539 文件） | 已完成本地提交（`test_scriptengine` + 真实样本 SARIF/JUnit/XML 全绿） |
| **v6.8.0-3** | **可写 ZIP 归档原子操作与细节收口**<br/>`bfc_algorithms` / `bfc_ui_viewers` / `bfc_ui_binary` | 新增原子可写 ZIP 引擎 `archivewriter.{h,cpp}`（零重压缩流式透传未改动条目、防 ZipSlip、安全拒绝加密包且原文件 SHA-256 零损坏、GBK 旧包兼容）；顺手修复 `archivecompare::extractEntry` 在 Windows 下提取 UTF-8 中文 ZIP 条目的 `QZipReader` 编码缺陷；新增 `ArchiveWriteActions` 子控制器接入归档页跨包复制/删除/添加本地文件；收紧 Binary 进度条最大宽度以缓解 150% DPI 左下角状态截断。 | L2（全量 58/58 CTest + `gate.ps1` + 封包） | 已完成 |

### v6.9.0 — 补齐 BC5 最后 10% 高频护城河 + 开发者生态闭环（L1×3 → L2，已完成）

> 战略定位：**先全面持平 Beyond Compare 5 本地核心能力（95%+），再在工程自动化、大文件性能与现代交互上拉大反超优势**。

| 批次 | 主题与模块归属 | 核心交付（全量真实复杂样本 + 真实主入口验收） | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v6.9.0-1** | **文件夹对齐覆盖 / 批量 Touch + 文本外部转换器 / 文法扩容 / 正则捕获组替换**<br/>`bfc_algorithms` / `bfc_execution` / `bfc_ui_folder` / `bfc_ui_text` / `bfc_ui_kit` | ① **文件夹对齐覆盖（Alignment Overrides）**：独立规则引擎支持正则文件名映射对齐（如 `^(.*)_old(\..*)$` → `$1_new$2`），接入文件夹引擎、会话持久化与可视化规则弹窗；<br/>② **文件夹批量 Touch（时间戳/只读属性）**：支持多选文件/目录批量对齐对侧修改时间、设为指定时间/当前时间及切换只读属性，全后台安全执行并增量刷新；<br/>③ **外部文件转换器（External Conversion）**：按通配符掩码配置外部命令行预处理（超时/体积上限/取消安全/中文报错），将任意专有格式转为纯文本比较；<br/>④ **内置语言文法扩容 + 正则捕获组替换**：跨行词法语言库由 14 种扩充至 **26+ 种**（补齐 Rust/Go/Kotlin/Swift/YAML/TOML/SQL/PowerShell/CMake/Lua/Dockerfile/Shell 等），并在 `TextFindBar` 支持标准正则捕获组替换（`$1`、`$2`、`\1`、`$0`）。 | L1（核心+`folder`+`text`） | 已完成本地提交（5/5 核心+UI CTest + `_real_samples/02_text` 68/68 + `04_folder` 4/4 全绿） |
| **v6.9.0-2** | **开发者生态一键集成、`@script.txt` 脚本 2.0 与配置便携打包**<br/>`bfc_application` / `bfc_ui_kit` / `bfc_shell` | ① **外部工具一键集成向导**：设置页支持一键配置/还原 **`git difftool` / `git mergetool`**，并提供 VS Code / SVN / TortoiseGit 外部比较器命令模板一键复制与环境检测；<br/>② **`@script.txt` 脚本引擎 2.0**：补齐 `text-report` / `table-report` / `hex-report` / `picture-report` 全工作流脚本报告指令、`criteria` 细粒度规则与 `--dry-run` 预演；GUI 增加“将当前会话导出为 `@script.txt` 脚本”；<br/>③ **配置便携打包（`.bfcconfig`）**：一键导出/导入全部偏好、差异调色盘、13 项快捷键、格式掩码、外部转换器与规则预设，支持原子读写与版本校验。 | L1（核心+`kit`+`shell`） | 已完成本地提交（全量 58/58 CTest + `_real_samples/` 5 大类 `@script.txt` 2.0 与 `--dry-run` 实测全绿） |
| **v6.9.0-3** | **表格固定宽度切分、剪贴板表格直比、超大 CSV 流式提速与文档/基线刷新**<br/>`bfc_algorithms` / `bfc_ui_table` / `bfc_shell` / `docs` | ① **固定宽度（Fixed-Width）列切分**：支持自定义列宽或自动空白列探测切分纯文本报表并持久化会话；<br/>② **剪贴板表格直比**：支持左右直接粘贴 TSV/CSV/Excel 选区进入双栏电子表格网格对比；<br/>③ **超大 CSV（100 MB+ / 50 万行）低内存提速** + 联网扩充真实 Fixed-Width / 大 CSV 样本入 `_real_samples/01_table`；<br/>④ 修正 `README.md` 历史版本文案残留，重跑并刷新 `PERFORMANCE_BASELINE.md` 性能基线。 | L1（核心+`table`） | 已完成本地提交（表格 3/3 CTest + `_real_samples/01_table` 37/37 + 50 万行 CSV `4.68s` + 4GB/5万文件性能基线已刷新） |
| **v6.9.0-4** | **全量对抗审计、BC5 双边实窗复验、长稳压测与 L2 发版**<br/>全模块 L2 | 独立对抗审计（清零 3 P0 + 6 P1 + 6 P2 + 2 会话白名单）+ 多标签 25 轮长稳压测 + `_real_samples/` 全库覆盖 + 100%/150% 实窗与 BC5 双边对照 + 空树清洁构建、`gate.ps1 -Mode Full & RevertCheck`、Inno Setup 封包、clean-PATH 验机、合并 `main` 打 Tag `v6.9.0` 推双远端。 | L2 | 已完成 |

### v7.0.0 — 从追平迈向全面反超 Beyond Compare 5（L1×3 → L2，已完成）

> 战略定位：**先补齐 BC5 最后 5% 高频手感细节（含文本中央 18px 拖条/单滚动条/路径栏联动、底部详情栏就地编辑与词级采纳、文件夹展开 ZIP 写入与 TAR/TAR.GZ 原子可写），再以原生结构化语义对比、JSONL/SQLite 现代格式、交互式 HTML 报告 2.0 与会话分组树全面反超 BC5**。

| 批次 | 主题与模块归属 | 核心交付（全量真实复杂样本 + 真实主入口验收） | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v7.0.0-1** | **BC5 最后 5% 高频手感细节 + 归档/文件夹融合写入 + 大文件瘦身**<br/>`bfc_algorithms` / `bfc_ui_text` / `bfc_ui_folder` / `bfc_ui_viewers` / `bfc_shell` | ① **文本分隔条与底部详情升级**：18px 中央差异连接桥嵌柄拖动 + 隐藏左栏冗余垂直滚动条 + 顶部路径栏联动 + 二进制假拖条清理（已完成 `a66cfe9`）；底部当前行上下对齐详情栏升级为**支持就地编辑与词级局部采纳**；<br/>② **TAR / TAR.GZ 原子可写 + 文件夹展开 ZIP 跨侧写入**：在 `archivewriter` 补齐无外部依赖的 TAR / TAR.GZ 原子读写（防路径穿越、原文件无损回滚），并支持文件夹比较中对已展开 ZIP 归档跨侧更新/删除条目；<br/>③ **历史大文件瘦身**：拆分逼近 `1200` 行红线的 `tablecomparer.cpp` 与 `comparewindow_navigation.cpp`。 | L1（核心+`text`+`folder`+`viewers`+`shell`） | 已完成本地提交（6/6 核心+UI+壳层 CTest 全绿，333 生产文件 100% ≤ 1200 行） |
| **v7.0.0-2** | **反超点 ①：原生结构化语义对比（JSON / YAML / TOML / XML / INI）**<br/>`bfc_algorithms` / `bfc_ui_text` | 原生结构化树形语义对比模式（可与纯文本一键切换）：忽略键顺序与无意义格式、按 JSONPath/XPath 精准定位增删改节点，支持按节点/子树一键 L↔R 合并并合法原编码原子回写。 | L1（核心+`text`） | 已完成本地提交（58/58 CTest + `gate.ps1` Full 全绿，8/8 真实样本 16/16 文件往返通过） |
| **v7.0.0-3** | **反超点 ②：JSONL/SQLite 现代格式 + 交互式 HTML 报告 2.0 + 会话分组树**<br/>`bfc_algorithms` / `bfc_application` / `bfc_ui_table` / `bfc_shell` | ① 表格新增 **JSONL (NDJSON)** 与 **SQLite (`.db`/`.sqlite`)** 多表只读直比；<br/>② 升级单文件离线**交互式 HTML 报告 2.0**（浅/深色切换、折叠相同行、搜索过滤、差异跳转条与一键复制）；<br/>③ 主页/侧边栏新增**多级文件夹分组会话树**（分类/置顶/搜索/批量打开）。 | L1（核心+`table`+`shell`） | 已完成本地提交（58/58 CTest + `gate.ps1` Full 全绿，12/12 真实 JSONL/NDJSON/SQLite/HTML2.0 样本与实屏验收通过） |
| **v7.0.0-4** | **全量对抗审计、BC5 双边实窗复验、长稳压测与 `v7.0.0` L2 发版**<br/>全模块 L2 | 联网扩充 JSONL/SQLite/复杂 YAML/TAR.GZ 真实样本入 `_real_samples/` + 独立对抗审计 + 多标签 25 轮长稳压测 + 全库 100% 覆盖 + 100%/150% 物理实窗与 BC5 双边对照 + 空树清洁构建、`gate.ps1 -Mode Full & RevertCheck`、Inno Setup 封包、clean-PATH 验机、合并 `main` 打 Tag `v7.0.0` 推双远端。 | L2 | 已完成（L2 门禁 58/58、`RevertCheck`、21/21 新真实样本 + 25/25 长稳 + `2582×1390` 实窗/BC5 对照与正式封包全绿） |

### v7.1.0 — 精修 + 深度反超（L1×3 → L2，已完成）

> 战略定位：**针对 `v7.0.0-4` 独立对抗审计与实窗视觉 QA 的剩余改进点做深度精修，补齐注释/格式保留语义回写、多文档 YAML、SQLite 长连接与整库 DDL 对比、视觉 P2 清零等高频体验细节**。

| 批次 | 主题与模块归属 | 核心交付 | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v7.1.0-1** | **结构化语义对比 2.0**<br/>`bfc_algorithms` / `bfc_ui_text` | 注释与原格式保留的 Span/行级回写（JSON/JSONC/YAML/TOML/INI，附写前二次解析语义验证与诚实回退）；多文档 YAML 切分/标签识别/无损槽位切换与保存；增量快照 `HistoryBatch` 撤销/重做（100 步）；防索引偏移的多选节点合并；JSONC 未闭合块注释、XML 混合内容空白/DTD 往返、`#comment/#pi/#dtd` 索引定位、INI 行内注释与未闭合节头加固；拆分 `semanticdiffmodel.{h,cpp}` / `structured_patch.cpp` / `structured_history.cpp`。 | L1（核心+`text`） | 已完成本地提交（58/58 CTest + `RevertCheck` + 18/18 真实结构化样本全绿） |
| **v7.1.0-2** | **现代数据格式 2.0**<br/>`bfc_algorithms` / `bfc_infrastructure` / `bfc_ui_table` / `bfc_ui_folder` | SQLite 长连接游标缓存、`NULL` 与 `""` 区分、`.db` 魔数嗅探防误路由、整库 DDL Schema 差异总览、宽表离屏差异列指示/跳转、文件夹归档批量原子写回。 | L1（核心+`table`+`folder`） | 已完成本地提交（58/58 CTest + 双 `RevertCheck` + 20/20 真实 SQLite/JSONL/ZIP 样本全绿） |
| **v7.1.0-3** | **视觉 QA P2 清零与细节打磨**<br/>`bfc_ui_table` / `bfc_ui_viewers` / `bfc_ui_text` / `bfc_infrastructure` | JSONL/SQLite 动态底部编辑提示、多表页签彩色差异圆点、归档状态栏格式准确文案（去 `.tar.gz` 下 `ZIP CRC32`）、展开归档提取按钮防省略号、可选紧凑文本元信息条、Windows 会话文件夹/置顶键路径归一化哈希。 | L1（`table`+`viewers`+`text`） | 已完成本地提交（58/58 CTest + `RevertCheck` + 15/15 真实样本全绿） |
| **v7.1.0-4** | **全量验收与 `v7.1.0` L2 发版**<br/>全模块 L2 | 独立对抗审查（2 P0 + 5 P1 + 7 P2 清零）+ 全库真实样本回归 + 25/25 长稳压测 + 100%/150% 物理实窗与 BC5 `/solo` 对照 + 空树清洁构建、`gate.ps1 -Mode Full`（58/58）、`RevertCheck`、Inno Setup 封包、clean-PATH 验机、合并 `main` 打 Tag `v7.1.0` 推双远端。 | L2 | 已完成（L2 门禁 58/58、351 生产文件 `<=1200`、双 P0 `RevertCheck`、真实样本与实窗/BC5 对照与正式封包全绿） |

### v7.2.0 — 架构健康、编译期防线与全仓“真·0 残留”彻底清零（冻结新功能，L1×6 → L2，已完成）

> 战略定位：**冻结一切新功能，一次性彻底清零 `v7.1.0` 首席架构师全仓审计暴露的全部 6 类系统性技术债与全部 7 个历史大类（合计 32,790 行），不留任何 `DELETE_IN` 尾巴与门禁豁免。交付底线：全仓生产文件 `≤ 1,200` 行（含 QML/原生 DLL）、全仓单类聚合 `≤ 2,500` 行、全仓 `.h ≤ 300` 行、11/11 嵌入式工作流页 100% 继承 `QWidget`、全仓 0 门禁豁免、0 Qt 私有 ZIP 头依赖**。

| 批次 | 主题与模块归属 | 核心交付（先锁门禁防反弹，再逐类彻底清零并实时下调棘轮） | 门禁 | 状态 |
| --- | --- | --- | --- | --- |
| **v7.2.0-1** | **门禁全覆盖、编译期防线与入口卫生**<br/>`CMakeLists.txt` / `legacy_guards.cmake` / `ci.yml` / `compare_app` / `kit` | ① **补齐门禁与 CI 盲区**（经维护者授权）：将 `compare_app/`（含 `.qml`）与 `shell_ext/` 纳入行数与红线守卫，CI 增加 `guard_selftest/*.txt` SHA-256 校验，建立 7 个历史大类的类聚合行数只降不升棘轮（每清零一个即下调归零）；<br/>② **超线与入口卫生**：拆分 `ModernNavigation.qml`（1,539 行）为独立 QML 子组件；修 `main.cpp` 改走 `settingsstore::open()` 与 RAII 互斥锁句柄；清理 `.gitignore` 脏改动；<br/>③ **编译期防线**：在核心层与全库逐步启用 MSVC `/W4` + 关键 `/we4062`（漏枚举）/`/we4267`（64→32 位截断）/`/we4834`（丢弃 `[[nodiscard]]`）并清零告警。 | L1（底座全量 + QmlLint + `RevertCheck`） | 已完成 |
| **v7.2.0-2** | **并发/资源安全底座加固 + 崩溃现场捕获 + T1 ASan**<br/>`bfc_io` / `bfc_algorithms` / `bfc_execution` / `bfc_infrastructure` | ① **线程与 OS 句柄 100% RAII**：`foldercomparer.cpp` & `foldercomparer_parallel.cpp` 裸 `std::thread` 升级为 C++20 `std::jthread`；新增 `ScopedWinHandle` / `ScopedRegKey` 收口 `filecomparer`/`folderoperation`/`regsnapshot`/`main.cpp` 裸句柄；<br/>② **加固 `AsyncTaskHost`**：跨槽 `emit` 前后加 `QPointer<AsyncTaskHost>` 防对象销毁/重入，内建 33ms 进度上报底座节流防热循环打爆主线程事件队列；<br/>③ **崩溃可取证 + 动态体检**：新增轻量级本地原生 `MiniDump` 异常捕获模块（写入诊断目录）；以 MSVC `/fsanitize=address`（ASan）跑通全量 T1 无 UI 核心解析器单测并清零越界/UAF 隐患。 | L1（核心+执行层 CTest + ASan + 并发/高频进度压测 + `RevertCheck`） | 已完成 |
| **v7.2.0-3** | **头文件实现清零、拆胖接口 + `CompareWindow` 彻底清零**<br/>`bfc_ui_kit` / `bfc_ui_viewers` / `bfc_ui_image` / `bfc_shell` | ① **消灭头文件塞实现**：将 `executablecomparedialog_model.h`（472 行）、`archivecomparedialog_model.h`（413 行）、`registrycomparedialog_model.h`（262 行）、`imagecomparedialog_layout.h`（258 行）全部拆为正规 `.h + .cpp` 并显式登记进 `CMakeLists.txt`；<br/>② **拆分 `IWorkflowPage` 胖接口（ISP）**：公共基类仅保留全员通用契约，抽离可选能力接口（`IFolderChildHost` / `IMergeWorkflowPage` / `IOffsetJumpPage`）；<br/>③ **`CompareWindow`（4,910 行 → `≤ 2,000` 行，`.h ≤ 300` 行）彻底清零**：剥离独立 `TabSessionCoordinator`、`DropNavigationRouter`、`FolderChildNavigator`、`WindowShortcutBinder`，还原真正薄宿主并锁死棘轮。 | L1（底座+`shell`+`viewers`+`image` 全量 CTest + 100%/150% 实窗验图） | 已完成 |
| **v7.2.0-4** | **`TextCompareDialog` + `TextMergeDialog` 彻底清零**<br/>`bfc_ui_text` | ① **`TextCompareDialog`（8,447 行 → `≤ 2,500` 行，`.h ≤ 300` 行）彻底清零**：剥离拥有独立状态的正规子控制器/子面板（文本会话序列化器、实时编辑与撤销控制器、行内差异与预览渲染控制器、结构化语义桥接控制器、后台比较任务调度器），彻底消灭 11 文件横向切片假拆分；<br/>② **`TextMergeDialog`（3,513 行 → `≤ 2,500` 行，`.h ≤ 300` 行）彻底清零**：剥离合并操作/导航与状态同步控制器；完成后同步下调两类门禁棘轮。 | L1（`text` T1+T2+T3 CTest + `_real_samples/02_text` & `03_text_merge` + 100%/150% 实窗验图） | 已完成 |
| **v7.2.0-5** | **`FolderCompareDialog` 彻底清零**<br/>`bfc_ui_folder` | ① **`FolderCompareDialog`（5,304 行 → `≤ 2,500` 行，`.h ≤ 300` 行）彻底清零**：剥离树形模型/展示控制器、右键菜单与文件操作执行器、对齐覆盖/同步面板协调器与会话存取器；完成后同步下调门禁棘轮。 | L1（`folder` T1+T2+T3 CTest + `_real_samples/04_folder` & `05_folder_merge` + 100%/150% 实窗验图） | 已完成 |
| **v7.2.0-6** | **剩余 3 大类彻底清零 + 全 11 页 `QDialog → QWidget` 归位**<br/>`bfc_ui_binary` / `bfc_ui_table` / `bfc_ui_image` / 全 UI 模块 | ① **`BinaryComparePage`（4,168 行 → `≤ 2,500` 行）**、**`TableCompareDialog`（3,439 行 → `≤ 2,500` 行，消除 1,194 行贴线）**、**`ImageCompareDialog`（3,009 行 → `≤ 2,500` 行）**全部完成真器官剥离与 `.h ≤ 300` 行收口，全仓类聚合行数棘轮彻底归零（0 豁免）；<br/>② **全 11 类嵌入式工作流页 100% 统一继承 `QWidget`**（10 个历史 `QDialog` 嵌入式页全部完成迁移，仅独立弹窗保留 `QDialog`），验证 Esc/焦点/快捷键/会话无回归。 | L1（全量 CTest + 受影响真实样本 + 全 11 页 100%/150% 实窗验图） | 已完成 |
| **v7.2.0-7** | **测试反假绿瘦身、脱 Qt 私有头、脏样本库与全仓 0 豁免 L2 发版**<br/>`tests/` / `src/` / `_real_samples/` / 全模块 L2 | ① **测试体系加固**：修复 `verifyWorkflowPageContract` 对 `bfcZoomTarget` 缺失的静默跳过（显式 `expectZoomable` 契约）；清零 `QTest::qWaitFor` 丢返回值；拆分 `test_textcomparedialog.cpp`（3,907 行）为专题文件；重命名历史残留 `test_texteditdialog`；为 `atomicdocumentwriter` / `structured_diff` / `sqlite_table_adapter` / `document_extractor` 补独立 T1 单测；<br/>② **脱 Qt 私有头与防腐层隔离**：复用自研 ZIP 解析能力替换 `archivecomparer`/`archiveextract`/`document_extractor` 中的 `<private/qzipreader_p.h>`，将 `QTextCodec` 统一收敛在 `textcodec.cpp` 内部（移除 `mediacomparer.cpp` 直接依赖）；<br/>③ **显式边界脏样本库 + 0 豁免 L2 收官**：在 `_real_samples/` 建立 `00_malformed_edge/`（0 字节、截断包、损坏 SQLite、非法 UTF-8、锁定文件），完成空树清洁构建、全量 CTest、`gate.ps1 -Mode Full & RevertCheck`、全库真实样本与 100%/150% 实窗/BC5 双边复验、Inno Setup 封包、clean-PATH 验机与双远端发布。 | L2 全量门禁 + `RevertCheck` + clean-PATH 验机 | 已完成（L2 门禁 62/62、390 生产文件 `<=1200`、185 头文件 `<=300`、0 豁免、`RevertCheck`、16/16 脏样本、12/12 CLI 与 22/22 实窗 + BC5 对照全绿） |

---

## 3. 已完成里程碑索引（详述见 [CHANGELOG.md](CHANGELOG.md)）

| 版本 | Tag | 核心里程碑主题 | 状态 |
| --- | --- | --- | --- |
| **V5.7** | `v5.07` | 6 层无 UI 核心架构、49/49 CTest 与首版 4 GB / 5 万文件基线 | 已发布 |
| **V5.8 – V5.9** | `v5.08` / `v5.09` | 100 项源码 Bug 清零、2026 品牌焕新与 BC5 专业深度特性补齐 | 已发布 |
| **v6.0.0** | `v6.0.0` | SemVer 统一、JSON/XML/INI 结构化比对、两方直发合并与开源就绪 | 已发布 |
| **v6.1.0 – v6.1.1** | `v6.1.0` / `v6.1.1` | 8 模块二维架构隔离、五大底座落地、`legacy_guards.cmake` 机械守卫 | 已发布 |
| **v6.2.0** | `v6.2.0` | 文本对齐实时编辑、表格双栏网格与 `.xlsx` 原位写回、图片对齐/闪烁、4 查看器升级 | 已发布 |
| **v6.3.0 – v6.3.1** | `v6.3.0` / `v6.3.1` | Unified Patch/掩码搜索/级联报告；全库零老残留与 100% 生产文件 `≤ 800` 行清零豁免 | 已发布 |
| **v6.4.0** | `v6.4.0` | 插件化工厂彻底解耦、废除 `TextEditDialog` 统一实时编辑、全线 BC5 级交互重构 | 已发布 |
| **v6.5.0** | `v6.5.0` | 全库欠账清零（512 列/注册表完整补丁）、文本无闪烁与全视口行内差、Myers/Patience 三方合并、多线程流式文件夹与 BC5 脊柱 | 已发布 |
| **v6.6.0** | `v6.6.0` | 全工作流 716 MB 真实文件硬伤清零、BC5 默认对齐、Content-First 空间瘦身、列宽/调色盘统一与 Fluent 2.0 丝滑体验底座 | 已发布 |
| **v6.7.0** | `v6.7.0` | `.bfcpatch` v2、表格多工作表/`.xlsm`/`.ods`/高级容差、语法规则/词级 Diff/PDF 中文提取、真双向同步与 BC5 双边审计 P0/P1 清零 | 已发布 |
| **v6.8.0** | `v6.8.0` | 原生 `IExplorerCommand` 右键扩展（ClassicCom + 可选 SparseMsix）、`@script.txt` 批处理自动化脚本引擎、CLI `--folder-sync`/`--folder-merge` 与 XML/JUnit/SARIF/JSON 报告、原子可写 ZIP 归档 | 已发布 |
| **v6.9.0** | `v6.9.0` | 文件夹对齐覆盖/批量 Touch、外部文件转换器、26 语言词法与正则捕获组替换、Git/IDE 一键集成、`@script.txt` 2.0、`.bfcconfig` 便携配置包、表格固定宽度/剪贴板直比与 50 万行超大 CSV 提速 | 已发布 |
| **v7.0.0** | `v7.0.0` | 文本 18px 中央分隔条与就地详情词级采纳、原子可写 TAR/TAR.GZ、原生结构化树形语义对比（JSON/YAML/TOML/XML/INI）、JSONL/SQLite 现代格式、交互式 HTML 报告 2.0 与多级会话分组树 | 已发布 |
| **v7.1.0** | `v7.1.0` | 注释/格式保留语义回写、多文档 YAML 槽位切换/保存、增量快照 100 步撤销重做、SQLite 长连接与整库 DDL `结构差异`、宽表差异列跳转、动态编辑提示、2× HiDPI 彩色页签圆点、归档格式准确状态栏、紧凑文本元信息开关与 Windows 会话键归一化 | 已发布 |
| **v7.2.0** | `v7.2.0` | 全仓架构与技术债彻底清零：核心层 MSVC `/W4` 防线、`std::jthread` + OS 句柄 RAII、`MiniDump`、T1 ASan、7 大历史类（32,790 → 9,995 行）全部 `<= 2,500`、11/11 嵌入式页 `QWidget`、18/18 棘轮归零、脱自研 Qt 私有 ZIP 与 `QTextCodec` 收口、补齐 4 项 T1 单测与 `00_malformed_edge/` 脏样本集 | 已发布 |

---

## 4. 版本发布 Git 分支与远程同步规范

> 每次 L2 新版本正式发布必须执行以下 Git 收官动作：
1. **分支核查与合并**：执行 `git branch -a` 检查本地开发/特性分支；已完成验收的特性分支统一合入 `main`（无冲突且通过门禁），并清理已合并的临时分支，保持主干单一清晰。
2. **发版提交与打标**：更新版本号、当期 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、`ITERATION_PLAN.md`、`README.md` 与 `Source/README.md`，并创建标准版本 Tag（如 `v6.6.0`）。
3. **双远端同步与核对**：推送 `main` 与 Tag 至 Gitee 与 GitHub（若 GitHub `main` 受分支保护则同步推送 `release/vX.Y.Z` 发起 PR 待 CI 绿灯合并），核对 `git status` 与远端 Tag 一致性。
