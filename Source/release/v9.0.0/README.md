# Compare 对比大师 v9.0.0（构建号 `20261229_114745`）

> 里程碑主题：**开源完全体大版本（Batch 1–6 全量交付 + 双路独立对抗复审双 GO · 0 P0 / 0 P1：架构解套与 10 项静默缺陷清零 + 静态 `ZSTD`/`LZ4` · BC5 最后 4 块高频日用短板封顶 · `Compare.com` 控制台转发器与零注册表便携模式 · 全链路中英双语 i18n · 4 卷 22 主题 BC5 级双语离线 `F1` 帮助中心 · 开源门面与自动发包流水线）**

## 核心能力与体验升级

1. **架构解套、10 项静默缺陷清零与 `ZSTD`/`LZ4` 原生支持（Batch 1）**：
   - 抽离 `WindowSessionController`、`ArchiveResultModel` 与 `ArchiveTreeModel`，彻底解套 `CompareWindow` 与 `ArchiveComparePage` 单类行数预算；
   - 一次性根治 10 项核心与外围静默缺陷并配回归单测：三方文件夹合并无权限/拒访目录不再静默跳过而是记录 `ReadError`；`@script.txt` `sync` 透传全量 `criteria`、`folder-merge` 保留 `filter` 且拒绝未知 `option`；`Compare.iss` 静默升级防旧版卸载弹窗挂死；TortoiseGit 补齐 `--new-window` 并修复卸载清理与 SVN 含空格路径提示；`PagedTextPatch` 超大文本采纳复用只读句柄消除 `CreateFileW` 风暴；分屏打印取聚焦页、消除 `TextMergePage` 快捷键冲突与死 ID；`RegSnapshot` 转义多行 `REG_SZ`、图像补齐 WIC EXIF 方向与 `>64 MP` `allocationLimit`；双向同步接入 `prev.crc32` 冲突检测；VBR MP3 启用 Xing/VBRI 解析与 `\\?\` 长路径；`AtomicDocumentWriter` 深化编码嗅探并贯通快照防篡改校验；
   - 静态 `libarchive` 启用原生 `ZSTD` / `LZ4` 支持（`.tar.zst` / `.zst` / `.tar.lz4` / `.lz4` / Zstd-ZIP）。
2. **Beyond Compare 5 最后 4 块高频日用短板封顶（Batch 2）**：
   - 表格比较升级可视化列规则管理面板（键列/忽略/不重要/列映射/单列类型与容差），解除孤立行拦截支持跨侧插入缺失行与删除多余行；
   - 文件夹比较新增右键「与…对齐（Align With）」与「仅对选中项按内容比较（Compare Contents…）」，规则面板复用可视化 `TextImportanceRulesPanel`，同步面板升级为可筛选、可逐项勾选取消任意复制/删除/冲突项的完整动作预览视图；
   - 三方文本合并新增独立「上一处/下一处差异」导航（与「冲突」分离）并补齐不重要文本与等价替换规则；
   - 壳层新增可选经典菜单栏开关（支持 `Alt+F/E/S/V`）、核心快捷键扩充至 39 项、无修改临时只读标签支持静默关闭。
3. **Windows 专业终端与真零写注册表便携生态（Batch 3）**：
   - 新增纯 Win32 轻量控制台转发器 **`Compare.com`**（自动优先 `.COM > .EXE`，CLI 同步透传 stdout/stderr、`Ctrl+C` 与 `0/1/2/3` 退出码，GUI 启动即释放终端，`--merge`/`--wait` 阻塞等待）；CLI 完整识别 `-h`/`--help`/`/?`/`-v`/`--version`；
   - 安装包新增可选「添加到用户 `PATH`」与 Windows `App Paths\Compare.exe`（`Win+R` 直启）；补齐 `CompareShellExt.dll` `VERSIONINFO`、`Compare.manifest` CMake 同步版本与 `<activeCodePage>UTF-8</activeCodePage>`；便携包内置 `portable.flag` 实现真零写注册表便携模式并在设置页清晰呈现。
4. **全链路中英双语 i18n（Batch 4）**：
   - 全仓 GUI、核心层报错、CLI、`Compare.com`、`CompareShellExt.dll`、HTML 报告与双语安装向导全面打通 `zh_CN` / `en_US` 双语，建立 `Source/translations/compare_en_US.ts` → 内嵌 `.qm` 与 `sync_i18n.py --check` 零漏译防线；
   - 设置页支持一键无损重启切换语言（保存工作区 `<0.3s` 恢复，零中英混杂），英文态自动切 Windows 11 原生 `Segoe UI Variable`，右键扩展实时读取语言设置生效。
5. **BC5 级双语离线 `F1` 帮助中心与开源发布门面（Batch 5–6）**：
   - 重构 `HelpDialog` 为进程级单实例非模态帮助中心：后退/前进/主页/打印、可拖拽 4 卷 · 22 实操主题 `QTreeView` 目录树、全文搜索高亮、面包屑、章节内目录、相关主题跳转、弹窗级 `F1` 上下文直达与浅/深主题自适应（100% 离线零联网）；
   - 交付 150% DPI 真实样本图集、中英双语 `README.md` / `README.zh-CN.md`、`SECURITY.md`、双语 `CONTRIBUTING.md`、GitHub Issue/PR 模板、`.github/workflows/release.yml` 自动发包流水线及 Winget / Scoop 清单模板。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v9.0.0_Setup_x64.exe`（完整简体中文 / English 双语安装与卸载向导，默认当前用户安装免 UAC，支持可选加入用户 `PATH`、`App Paths` 与资源管理器右键菜单）。
- **绿色便携运行（零写注册表）**：复制整个 `Compare/` 目录（内置 `portable.flag`）运行 `Compare.exe` 或 `Compare.com`（请勿单独复制 `.exe`）。
