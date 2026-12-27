# Compare 对比大师 v7.11.0（构建号 `20261227_191500`）

> 里程碑主题：**BC5 零配置全面超越、文件夹跨格式管线与边扫边看、12/12 全工作流差异地图、突破 `64 MiB` 超大文本分页虚拟画布与冷启动加速版（Batch 1–4 全量交付 + 前置独立对抗审查复审 GO · 0 P0 / 0 P1）**

## 核心能力与体验升级

1. **文件夹跨格式管线与渐进式「边扫边看」（Batch 1）**：
   - 新增统一内容提取与结构化归一化管线 `FileContentPipeline`（接入文件夹规则比对、文本比对与 CLI `--compare-rules` / `--no-rules-structured`），自动覆盖 DOCX/PPTX/ODT/RTF/PDF 文本抽取（无可提取文本的扫描 PDF 自动回退原始字节比对）、JSON/YAML/XML/TOML 结构化归一化、源码词法与外部转换器；
   - 文件夹扫描升级慢盘渐进式「边扫边看」（`onBatch` 33 ms / 64 条节流与缓存命中直出）；CLI 文件夹 JSON 报告改用流式写出，173,240 文件真实样本 `linux_large_pair` 峰值工作集由 `739 MiB` 压降至 **`130.2 MiB`**（`3.54s`）；
   - 新增默认折叠一键展开的文件夹内联快速预览栏 `FolderQuickPreviewPane`，收口 BC5 零配置默认项（`ignoreDstHour=true`、`rulesStructuredNormalize=true`、同步默认安全更新右侧 `UpdateLeftToRight` + 含删除项二次量化确认）。
2. **12/12 全工作流差异地图、BC5 零配置收口与 324 MP 图像流式修复（Batch 2）**：
   - 补齐全部 12 类工作流差异地图：文本一键缩略图、三方合并缩略图、图像缩放悬浮 Navigator（平移零重绘 + 旋转/翻转同步）与三方文件夹合并右侧差异地图条；
   - 全部 `SessionRulesDialog` 底部统一提供「仅当前视图 / 同时设为以后默认」并直连 `sessiondefaults`；
   - 表格新增分隔符自动嗅探与智能表头/键列对齐（同标签切换文件自动复位推断态）；文本新增次要差异分层与空白草稿粘贴即比；
   - 修复 `324 MP` 超高分辨率图像 `--image-compare` 超时卡死缺陷（WIC 分条流式解码 + 单遍有界预览生成 + 按侧独立 EXIF 旋转解码 + `>16 MP` 温和提示）；Inno Setup 安装器新增首装可选右键菜单任务。
3. **突破 `64 MiB` 超大文本分页虚拟双栏画布（Batch 3）**：
   - `≤64 MiB` 保留原有成熟编辑与原子写盘链路零回归；`>64 MiB` 自动切入自研 `QGlyphRun` 恒定低内存分页虚拟双栏只读视图，支持 64 位偏移分页索引、超长单行（`>2 MiB`）滚动块安全解码、行号、差异与行内高亮、差异地图跳转、可取消流式查找、选区复制、F5 同文件原位刷新及切出/关标签秒释 OS 文件句柄。
4. **冷启动提速与架构瘦身（Batch 4）**：
   - 新增 `--profile-startup` / `--profile-startup-exit` 轻量启动探针与首帧后延迟初始化队列（延迟加载 `QTranslator`、主页首帧前 0 次 `.bfcsession` 磁盘读取、延迟创建隐藏菜单图标），将冷启动硬预算纳入永久 `test_perf_budgets`；
   - 抽薄 `foldercomparepage.h`（177L）、`textcomparepage.h` 与 `winhandle.h`（192L），清理 `CompareWindow` 历史 QML 遗留胶水。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.11.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC，支持首装可选勾选资源管理器右键菜单）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
