# Compare 对比大师 v7.11.0 更新日志

构建号：`20261227_191500` · 发布日期：2026-12-27

## 文件夹反超 BC5 与跨格式内容管线（Batch 1）
- 新增统一内容提取与结构化归一化管线 `FileContentPipeline`，贯通文件夹规则比对、文本比对与 CLI（`--compare-rules` / `--no-rules-structured`），自动支持 DOCX/PPTX/ODT/RTF/PDF 抽取（无可提取文本 PDF 自动回退原始字节比对）、JSON/YAML/XML/TOML 结构化归一化、源码词法与外部转换器。
- 文件夹扫描支持慢盘渐进式「边扫边看」（`onBatch` 33 ms / 64 条节流与缓存命中直出）；CLI 流式写出文件夹 JSON 报告，173,240 文件真实样本 `linux_large_pair` 峰值工作集由 `739 MiB` 降至 `130.2 MiB`（`3.54s`）。
- 新增默认折叠一键展开的文件夹内联快速预览栏 `FolderQuickPreviewPane`，收口 BC5 零配置默认值（`ignoreDstHour=true`、`rulesStructuredNormalize=true`、同步默认安全更新右侧 `UpdateLeftToRight` + 含删除项二次量化确认）。

## 12/12 差异地图、BC5 零配置收口与 324 MP 图像流式修复（Batch 2）
- 补齐 12/12 全工作流差异地图：文本一键缩略图、三方合并缩略图、图像缩放悬浮 Navigator（平移零重绘 + 旋转/翻转同步）、三方文件夹合并右侧差异地图条。
- 全部 `SessionRulesDialog` 统一底部「仅当前视图 / 同时设为以后默认」并直连 `sessiondefaults`；表格新增分隔符自动嗅探与智能表头/键列对齐（同标签切换文件自动复位推断态）；文本新增次要差异分层与空白草稿粘贴即比。
- 修复 `324 MP` 超高分辨率图像 `--image-compare` 超时卡死缺陷（WIC 滑窗分条流式解码 + 单遍 `<=4096×4096` 有界预览 + 按侧独立 EXIF 旋转解码 + `>16 MP` 温和提示）；Inno Setup 新增首装可选右键菜单选项。

## 突破 64 MiB 超大文本分页虚拟视图与冷启动加速（Batch 3 & Batch 4）
- `>64 MiB` 文本自动切入自研 `QGlyphRun` 恒定低内存分页虚拟双栏只读画布（64 位偏移分页索引、超长单行滚动块安全解码、行号、差异/行内高亮、地图条跳转、无竞态流式查找、选区复制、F5 同文件原位刷新、切出/关标签秒释 OS 句柄）；`≤64 MiB` 保留原成熟编辑与原子写盘链路零回归。
- 新增 `--profile-startup` / `--profile-startup-exit` 启动探针与首帧后延迟初始化队列（`QTranslator`、`HomePageWidget` 0 预帧磁盘会话读、隐藏菜单图标），并将冷启动硬预算纳入永久 `test_perf_budgets`。
- 抽薄 `foldercomparepage.h`（177L）、`textcomparepage.h`、`winhandle.h`（192L），清理 `CompareWindow` 历史 QML 胶水，通过独立对抗审查（7 项 P1 清零，复审 GO 0 P0 / 0 P1）。
