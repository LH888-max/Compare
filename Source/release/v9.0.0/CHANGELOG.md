# Compare 对比大师 v9.0.0 更新日志

构建号：`20261229_114745` · 发布日期：2026-12-29

## 架构解套、10 项静默缺陷清零与 `ZSTD`/`LZ4` 支持（Batch 1）
- 抽离 `WindowSessionController`、`ArchiveResultModel` 与 `ArchiveTreeModel`，彻底解套 `CompareWindow` 与 `ArchiveComparePage` 单类行数预算。
- 根治 10 项静默缺陷并配回归单测：三方文件夹合并拒访目录记录 `ReadError`；`@script.txt` `sync` 完整透传 `criteria`、`folder-merge` 保留 `filter` 且拒绝未知 `option`；`Compare.iss` 静默升级防旧版卸载弹窗挂死；TortoiseGit 补 `--new-window` 与清理/SVN 提示；`PagedTextPatch` 复用只读句柄消除 `CreateFileW` 风暴；分屏打印取聚焦页、消除 `TextMergePage` 快捷键冲突；`RegSnapshot` 转义多行 `REG_SZ`、图像补 WIC EXIF 与 `>64 MP` `allocationLimit`；双向同步接入 `prev.crc32`；VBR MP3 启用 Xing/VBRI 解析与 `\\?\` 长路径；`AtomicDocumentWriter` 深化编码嗅探并贯通快照防篡改校验。
- 为静态 `libarchive` 启用原生 `ZSTD` / `LZ4` 支持（`.tar.zst` / `.zst` / `.tar.lz4` / `.lz4` / Zstd-ZIP）。

## Beyond Compare 5 最后 4 块高频日用短板封顶（Batch 2）
- 表格比较升级可视化列规则管理面板并支持孤立行跨侧插入/删除合并。
- 文件夹比较新增右键「与…对齐（Align With）」与「仅对选中项按内容比较（Compare Contents…）」、可视化规则面板与可逐项勾选取消的完整动作同步预览视图。
- 三方文本合并新增独立「上一处/下一处差异」导航并补齐不重要文本与等价替换规则。
- 壳层新增可选经典菜单栏开关、核心快捷键扩至 39 项、无修改临时只读标签静默关闭。

## Windows 专业终端与零注册表便携生态（Batch 3）
- 新增轻量纯 Win32 控制台转发器 `Compare.com`（CLI 同步 stdout/stderr、`Ctrl+C` 与 `0/1/2/3` 退出码，GUI 立即释放终端，`--merge`/`--wait` 阻塞等待）；CLI 支持 `-h`/`--help`/`/?`/`-v`/`--version`。
- 安装器新增可选用户 `PATH` 与 `App Paths\Compare.exe`；补齐 `CompareShellExt.dll` `VERSIONINFO`、`Compare.manifest` CMake 版本同步与 `<activeCodePage>UTF-8</activeCodePage>`；便携包内置 `portable.flag` 实现真零写注册表便携模式。

## 全链路中英双语 i18n（Batch 4）
- 全面打通 GUI、核心报错、CLI、`Compare.com`、`CompareShellExt.dll`、HTML 报告与双语安装器的 `zh_CN`/`en_US` 双语体系，落地 `compare_en_US.ts` → 内嵌 `.qm` 与 `sync_i18n.py --check` 零漏译守卫。
- 前置 `QTranslator` 加载，设置页支持一键无损重启切换语言，英文态切换 `Segoe UI Variable`，并扩展中/英 × 100%/150% DPI 实窗矩阵校验。

## BC5 级双语离线 `F1` 帮助中心与开源发布门面（Batch 5–6）
- 交付单实例非模态 4 卷 · 22 实操主题双语离线 `F1` 帮助中心（后退/前进/主页/打印、`QTreeView` 目录树、全文搜索高亮、面包屑、弹窗级 `F1` 上下文直达、浅/深自适应）。
- 交付 150% DPI 图集、中英双语 `README.md` / `README.zh-CN.md`、`SECURITY.md`、双语 `CONTRIBUTING.md`、GitHub 模板、`.github/workflows/release.yml` 与 Winget/Scoop 清单模板；双路独立对抗复审双 **GO（0 P0 / 0 P1）**。
