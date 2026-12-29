# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-28 · 当前正式基线：**`v8.0.1`**（构建号 `20261228_224800`，Tag `v8.0.1`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 性能与交互契约：[PERFORMANCE_AND_UX_CONTRACT.md](Source/docs/PERFORMANCE_AND_UX_CONTRACT.md) · 实测基线：[PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md) · 里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位、阶段策略与版本粒度

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程/FTP/SFTP/WebDAV、VFS、云盘与 VCS），守住 `C++20 + C（静态开源库）+ Qt 6` 纯 Qt Widgets 极致轻量本体。
- **阶段策略**：`v8.0.1` 全局质量清零、全工作流对标 Beyond Compare 5（BC5）与丝滑体验封顶版已于 2026-12-28 全量签收发版；现进入 **`v9.0.0`** 开源完全体大版本（架构解套、隐患清零、BC5 最后短板封顶、终端生态、全链路中英双语、BC5 级帮助手册与 GitHub 公开发布）。
- **最高产品北极星**：**全面对标 Beyond Compare 5（BC5）用法、工具栏秩序、会话规则弹窗、全局默认边界、右键与 `F1` 离线帮助——只许向上优化超越，绝不降级**（完整保留结构化三方合并、50 万行 `TableTextArena`、`>64 MiB` `PagedTextPatch` 流式写盘、百 GB 流式二进制、5 万文件 0.32s 枚举与 Apple 浅/深皮肤等代差优势）。
- **工程经济性与防返工原则（见 [AGENTS.md §1.7](AGENTS.md)）**：遵循“小步合入、门槛发版、验证匹配风险、按依赖排顺序防返工、工作树只留活跃真源”。
- **当前基线盘点（`v8.0.1`）**：
  - 核心算法、单帧 `O(visible)` 绘制引擎、安全防线、开源合规与全工作流 BC5 交互体验全部达标：全仓 577 `.cpp` `OVER_900_CPP = 0` / 253 `.h` `OVER_300_H = 0`、`19/19` 热路径 0 违规、`GUARD_CF+CETCOMPAT` 零路径泄露、仿 BC5 非模态离线 `F1` 帮助中心、全软件 100% 说人话与 `i18n` 护栏就绪；
  - 75/75 离屏 + 72/72 实窗 CTest + 2,197 畸形 + 68 工作流 + 21 GB 级大样本 + 52/52 DPI 实窗全绿，安装包 `16.01 MiB` / 便携运行目录 `45.44 MiB`。

---

## 2. 当前活跃迭代：`v9.0.0` — 开源完全体版（架构解套 · 隐患清零 · BC5 最后短板封顶 · 终端生态 · 全链路双语 · BC5 级帮助手册 · 开源发布）

> 推进节奏：在 `feat/v9.0.0`（基于 `main` @ `e9cec08`）按 **Batch 1 → 2 → 3 → 4 → 5 → 6** 严格依赖顺序交付，每 Batch 验绿小步提交；Batch 6 前置双路独立对抗审查（`0 P0 / 0 P1`）+ 唯一一次 L2 清洁封包发版 **`v9.0.0`**。

- **Batch 1 · 架构解套、10 项静默 Bug 清零与 `ZSTD`/`LZ4` 支持**：
  - **类聚合红线解套**：`CompareWindow`（`2,499/2,500` → 抽离独立控制器降至 `<2,000`）与 `ArchiveComparePage`（`2,482/2,500` → 将 `archivecomparepage_model.*` 451L 独立为 `archiveresultmodel.*` 降至 `<2,030`）；
  - **10 项核心与外围静默缺陷根治（配回归单测）**：
    1. `Source/src/folder/foldermerge.cpp:57`：无权限/拒访目录不再静默 `continue`，记录 `ReadError` 防止误判为已删除；
    2. `Source/src/cli/scriptengine.cpp:250-302,328`：`@script.txt` `sync` 完整透传全部 `criteria`（`binary`/`rules-based`/`tolerance`/`versions`/`attributes`/`symlinks`），`folder-merge` 保留 `filter`，拒绝静默吞掉未知 `option`；
    3. `Source/installer/Compare.iss:217-222`：`UninstallAllExisting()` 旧版 HKLM 弹窗加 `not WizardSilent` 守卫（防 Winget/静默升级挂死）；
    4. `Source/src/core/externaltoolconfig.cpp:352`：TortoiseGit 模板补 `--new-window`（防单实例 IPC 秒退导致 `%base` 临时文件被提前删除）；顺修 `removeGitIntegration()` 清理与 SVN 含空格路径提示；
    5. `Source/src/text/pagedtextpatch.cpp:265-320`：超大文本采纳批次复用单只读句柄，消除每行 `CreateFileW` 风暴；
    6. `Source/ui/shell/comparewindow_sessions.cpp:580-589`：分屏 `printActivePage()` 改取 `focusedOrPrimaryWorkflowPage()` 修复聚焦右栏打错左栏；`Source/ui/text/textmergepage.cpp:102,195` 消除 `Alt+Shift+R` 冲突与 `"save"` 死快捷键 ID；
    7. `Source/src/platform/regsnapshot.cpp:43-52`：转义/处理 `REG_SZ` 换行符防止 `.reg` 解析断裂；`Source/src/media/imagecomparer_page.cpp:395,451-505` 抬高双侧 `>64 MP` 回退 `allocationLimit` 并补 WIC EXIF 方向处理；
    8. `Source/src/folder/foldersync.cpp:47-98,337-342`：双向同步冲突检测接入已持久化的 `prev.crc32`（或移除无效计算）；
    9. `Source/src/media/mediacomparer.cpp:207-209`：VBR MP3 启用 Xing/VBRI 头解析 + `\\?\` 长路径前缀；
    10. `Source/src/core/atomicdocumentwriter.cpp:175-184,355-397`：编码嗅探避免 64 KiB 后纯 ASCII 转多字节误判，且 `writeTextDocument()` 贯通快照防篡改校验；
  - **归档格式扩展**：`Source/CMakeLists.txt:296-306` 为静态 `libarchive` 启用 `ZSTD` / `LZ4`（原生支持 `.tar.zst` / `.zst` / `.lz4` / Zstd-ZIP）。
- **Batch 2 · Beyond Compare 5 最后 4 块高频日用短板封顶（UI 100% 定型）**：
  - **表格可视化规则与孤立行合并**：将 `Source/ui/table/tablehelpers_ui.cpp:355-370` 5 项微语法文本框升为可视化列管理面板（勾选键列/忽略/不重要、列映射、单列类型与容差）；解除 `Source/ui/table/tableeditcontroller.cpp:104,178` 孤立行拦截，支持跨侧插入缺失行与删除多余行；
  - **文件夹高频操作与同步全量动作预览**：`FolderContextMenuBuilder` 新增右键「与…对齐（Align With）」与「仅对选中项按内容比较（Compare Contents…）」；`FolderComparePage` 规则复用 `TextImportanceRulesPanel` 淘汰单行 `;` 正则；`FolderSyncPanel` 升级为可筛选、可逐项勾选取消任意复制/删除/冲突项的完整动作预览视图；
  - **三方文本合并增强**：`TextMergePage` 新增「上一处/下一处差异」（与「冲突」区分，便于复核自动合并改动）并补齐不重要文本与等价替换规则；
  - **壳层操作自由度**：设置页新增可选显示经典菜单栏开关（支持 `Alt+F/E/S/V`）；`apptheme::shortcutDefinitions()` 从 13 项扩至 ~35 项核心高频快捷键；无文件修改的临时只读标签支持静默关闭（不再弹多余确认框）。
- **Batch 3 · Windows 专业终端与生态闭环（CLI 与安装器 100% 定型）**：
  - 新增极轻量（~20 KB）控制台转发器 **`Compare.com`**（Win32 控制台子系统，Windows `PATHEXT` 自动优先 `.COM > .EXE`，终端执行 CLI 同步继承 stdout/stderr、响应 `Ctrl+C` 并透传退出码 `0/1/2/3`，GUI 启动即释放终端，`--merge`/`--wait` 阻塞等待）；
  - `Source/src/cli/commandline.cpp` 识别标准 `-h` / `--help` / `/?` / `-v` / `--version`；
  - `Compare.iss` 新增可选任务「添加到用户环境变量 `PATH`」（卸载干净清理）与 Windows `App Paths\Compare.exe`（`Win+R` 直启）；为 `CompareShellExt.dll` 补齐 `VERSIONINFO` `.rc`；`Compare.manifest` 改 CMake `configure_file` 同步版本号并声明 `<activeCodePage>UTF-8</activeCodePage>`；
  - 绿色便携包内置 `portable.flag` 实现真零写注册表便携模式，并在设置页清晰展示便携模式状态。
- **Batch 4 · 全链路中英双语 i18n（零返工一次性扫清）**：
  - 统一收口全仓 154 处局部 `text()` 与 ~6,600 条用户可见中文（GUI + `Source/src/` 报错 + CLI `--help`）至 `i18n::tr()`，建立 `Source/translations/compare_en_US.ts` → `lrelease` 内嵌 `.qm` 与 `Source/tools/sync_i18n.py` 静态漏译防线；
  - 修复 `Source/compare_app/main.cpp` 将 `QTranslator`（含 `compare_<lang>.qm` + `qtbase_<lang>.qm`）前置到 `CompareWindow` 构造之前加载；
  - 四端共享 `app/language`（`auto` 跟随系统 / `zh_CN` / `en_US`）：设置页落地 **方案 A（切换后提示并一键自动无损重启，保存当前工作区/标签 `<0.3s` 恢复，零中英混杂）**；英文态自动切 Windows 11 原生 `Segoe UI Variable` / `Segoe UI`；`CompareShellExt.dll` 每次弹出实时读取语言生效；`Compare.iss` 开放中/英双语向导、同步双语化开始菜单卸载项与文件类型描述并写入 `app/language`；
  - 现有测试默认锁 `zh_CN` 零回归，新增英文模式专项审计并扩展 `test_dpi_real_samples.ps1` 覆盖 **中/英 × 100%/150% DPI × 浅/深色** 零截断。
- **Batch 5 · Beyond Compare 5 级双语离线帮助中心（内容深度定稿）**：
  - 窗口与交互对标 BC5 Help Viewer：进程级真单实例非模态窗口（顺清 `v8.0.1` 多窗 P2），顶部**后退 / 前进 / 主页 / 打印**，左侧可拖拽 **分级目录树（`QTreeView`，4 根卷 · 22 实操子主题）+ 全文搜索高亮**，右侧支持面包屑、章节内目录、相关主题超链接（See Also）与浅/深色自适应，中/英独立 HTML 经 Qt `.qrc` 内嵌；
  - **5 条内容硬标准（逐篇对照真实源码验收）**：① 精确到具体按钮与菜单路径；② 逐项解释 9 个 `SessionRulesDialog` 与设置页真实开关；③ 带真实主题色块的文件夹/文本/三方合并/表格/二进制状态图例表；④ 可直接复制的目录过滤通配符、日志时间戳正则、等价替换、表格关键列容差、Git/SVN/VS Code 接入、CLI 与 `@script.txt` Cookbook；⑤ 痛点导向 FAQ（乱码、>64 MiB、加密归档、Win11 右键、便携模式、诊断报告）+ 弹窗级 `F1` 上下文直达 + 「关于」页 GitHub 纯外链（100% 零后台联网）。
- **Batch 6 · 产品级开源门面、自动发包与 L2 签收**：
  - 基于 150% DPI 真实样本制作高颜值图集（浅/深双拼主图 + 核心代差场景），重写国际主入口英文 `README.md` + 完整中文 `README.zh-CN.md`（顶部互链）、客观竞品对比表与 Windows SmartScreen + SHA-256 说明；
  - 补齐 `SECURITY.md`、双语 `CONTRIBUTING.md`、`.github/ISSUE_TEMPLATE/`（Bug 引导附诊断报告 + Feature）、`PULL_REQUEST_TEMPLATE.md`；
  - 新增 `.github/workflows/release.yml`（**不动受保护 `ci.yml`**；推送 `v*` Tag 自动构建、跑安检并发布 `Setup_x64.exe` + 含 `portable.flag` 的 `Portable_x64.zip` + `SHA256SUMS.txt`）与 Winget / Scoop 清单模板；
  - 前置双路独立对抗审查（0 P0 / 0 P1）→ `check_refactor_ledger -Mode All` + Full 门禁 + `RevertCheck` + 清洁 L2 封包 + CleanPath + 全量/GB 级真实样本 + 中/英 DPI 矩阵 → 合入发版。

---

## 3. 历史版本按需查阅与发布规范

- 已发布里程碑总览（`v5.07–v8.0.1`）见 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)，逐条变更见 [CHANGELOG.md](CHANGELOG.md)；`Source/release/` 仅保留最近 2 版，更早归档由 Git Tag 永久保存。
- 发布流程：特性分支验收通过后合入 `main` 并删临时分支 → `bump_version.ps1` 同步 5 处版本号 → 更新当期 `Source/release/vX.Y.Z/`（清理早于前两版的旧目录）、`LATEST.txt`、`CHANGELOG.md`、`MILESTONES.md`、`PERFORMANCE_BASELINE.md`、本文件与两份 `README.md` → 打 Tag `vX.Y.Z` → 推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。
