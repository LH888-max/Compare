# Compare 对比大师 — 开发工具链、门禁与发版操作手册

> 本文件作为 [AGENTS.md](../../AGENTS.md) 的按需扩展手册，集中收录全部脚本参数、CMake 预设、静态分析/ASan 用法、`_real_samples/` 索引与 L2 发版汇报模板，避免常驻上下文膨胀。

---

## 1. `Source/tools/` 脚本总表

| 脚本 | 职责 | 常用命令 |
| --- | --- | --- |
| `dev.ps1` | 增量配置 + 单目标编译 + `-Affected` 构建图最小影响回归 + 定向/分层 CTest（缓存 `vcvars64` + `VSLANG=1033` + Qt + Ninja + 自动 `lld-link` + 高并发 Offscreen，支持 `-Asan`/`-Compact`） | `pwsh -NoProfile -File Source/tools/dev.ps1 -Affected -Compact`（或 `-Targets test_apptheme_kit,Compare -Labels ui_kit`） |
| `lint_diff.ps1` | 对 `git diff` 增量改动跑版本号一致、BOM、门禁防误改、热路径静态审计、`clang-tidy`、`clang-format` | `pwsh -NoProfile -File Source/tools/lint_diff.ps1`（加 `-FormatCheck` 校验排版） |
| `bump_version.ps1` | 一键同步/校验 5 处版本号（`VERSION.txt` / `CMakeLists.txt` / `appversion.h` / `Compare.iss` / `AppxManifest.xml`）及 `.iss`/`.isl` UTF-8 BOM | `pwsh -NoProfile -File Source/tools/bump_version.ps1 -Version v9.3.0 -Build 20270102_130000` |
| `test_real_samples.ps1` | 一键回归 `_real_samples/`（12 套官方脏样本零崩溃 + 严格退出码全工作流样本 + `-Large` 2 路隔离 `PeakWS` GB 级压测 + `-IncludeExtreme` 百 GB 专项 + `-CleanPath`/`-Compact`） | `pwsh -NoProfile -File Source/tools/test_real_samples.ps1 -Quick -Compact`（或 `-Full -CleanPath -Compact` / `-Large -Compact`） |
| `run_corpus_stress.ps1` | 百 GB 级大规模压测引擎（默认 `_real_samples/13_stress_corpus/`，亦支持任意外部盘 `-CorpusRoot`）：自动发现 `dirty/`、`clean_pairs/`、`merge_triples/`、`extreme_large/`，按体积分桶（14 路 `--cli-batch-stdin` 常驻池定期轮换 + 大文件低并发 `PeakWS` 监控），JSONL 流式日志、`-Resume` 断点续跑、`-RetryFailed`、`-Category` 与 `-Asan` | `pwsh -NoProfile -File Source/tools/run_corpus_stress.ps1 -DryRun`（全量直接跑，新盘 `-CorpusRoot <dir> -InitOnly`） |
| `fetch_real_samples.ps1` | 拉取 12 套公开官方畸形测试集、全工作流 GB 级真实大样本与 90–105 GB 双盘极限单文件至 `_real_samples/`（依赖 `download_sample_helper.py`，零自造数据、支持原地偏移断点续传） | `pwsh -NoProfile -File Source/tools/fetch_real_samples.ps1 -Profile All`（极限百 GB：`-Profile Extreme100GB -ExtremeDir C:\CompareLargeSamples`） |
| `test_dpi_real_samples.ps1` | 基于 `_real_samples/` 真实样本（含脏样本与 `zh_CN @ 150%` 123MP/160MB 压测层）在 `PerMonitorV2` 下执行 100%/150% DPI × 浅/深色全工作流实窗校验与截屏留证（支持 `-Compact`） | `pwsh -NoProfile -File Source/tools/test_dpi_real_samples.ps1 -Quick -Compact`（或 `-Full -Compact`） |
| `toolchain_env.psm1` | 工具链零硬编码单源探测模块（显式参数 → 环境变量 → `.toolchain.local.json` → 动态探测，支持 Qt `6.8...<7.0`） | 由各活动 `.ps1` 自动 `Import-Module` |
| `check_refactor_ledger.ps1` | 机审 `Source/cmake/inventory/REFACTOR_LEDGER.json` 21 项重构总账单（基线防倒退/分阶段清零/全量验收，CI 必跑 `-Mode All`） | `pwsh -NoProfile -File Source/tools/check_refactor_ledger.ps1 -Mode All` |
| `capture_ui.ps1` | `PerMonitorV2` 实时读取真实物理屏与 DPI，钳制窗口不超物理屏并自动截屏 | `pwsh -NoProfile -File Source/tools/capture_ui.ps1 -CompareExe <exe> -OutDir <dir> -Theme both` |
| `gate.ps1` | **受保护门禁**：完整性 SHA-256 + Configure 守卫 + Build + 全量并发 CTest + `RevertCheck`（支持缓存 MSVC 环境与最小目标集） | `pwsh -NoProfile -File Source/tools/gate.ps1 -Mode Full -OffscreenTests` |
| `verify_toolchain.ps1` | 校验 PowerShell 7 活动脚本、CMake、Ninja、VS2022、SDK、Qt `6.8...<7.0`、windeployqt | `pwsh -NoProfile -File Source/tools/verify_toolchain.ps1` |
| `build_release.ps1` | L2 分阶段独立进程构建：`Toolchain` / `Configure` / `Build` / `Test` / `Install`（支持 `-Compact` 低 Token 摘要与自动落盘 `_build/logs/`） | `pwsh -NoProfile -File Source/tools/build_release.ps1 -Phase Build -Compact` |
| `audit_install.ps1` | 校验发布运行时目录 DLL 依赖、文件数、许可文件、安全编译标志与路径泄露防护 | `pwsh -NoProfile -File Source/tools/audit_install.ps1 -RuntimeDir _install\v3-msvc2022-release` |
| `build_installer.ps1` | 调用 Inno Setup (`ISCC.exe`) 生成单文件安装程序与 `INSTALLER_SHA256.txt`（支持 `-AppIdOverride` / `-E2ESandbox` 沙盒构建） | 由 `package_release.ps1 -Phase Stage` 或 `test_installer_e2e.ps1` 自动调用 |
| `package_release.ps1` | L2 正式封包三阶段：`Stage` → `Publish` → `FormalAudit`（零 ZIP，支持 `-Compact`） | `pwsh -NoProfile -File Source/tools/package_release.ps1 -Phase FormalAudit -Compact` |
| `archive_symbols.ps1` | 按版本号与构建号归档发布 `.pdb` 符号包（`Compare.pdb`/`CompareCli.pdb`/`CompareShellExt.pdb`）并生成 `SYMBOLS_SHA256.txt` 与 `SYMBOL_MANIFEST.json` | `pwsh -NoProfile -File Source/tools/archive_symbols.ps1 -RequireSymbols` |
| `sign_artifacts.ps1` | 预留 Authenticode 代码签名与 `signtool verify /pa` 校验钩子（支持证书指纹/PFX/自定义签名命令；未配置证书时显式跳过） | `pwsh -NoProfile -File Source/tools/sign_artifacts.ps1 -Files <exe_or_dll>` |
| `test_installer_e2e.ps1` | 以隔离沙盒 AppId 执行 Inno Setup 静默全新安装 → 覆盖升级 → `Compare.com --version` 核验 → 干净卸载 E2E（严防污染正式安装目录） | `pwsh -NoProfile -File Source/tools/test_installer_e2e.ps1 -RuntimeDir _install\v3-msvc2022-release` |
| `sync_package_manifests.ps1` | 同步并校验 Scoop (`compare.json`) 与 Winget (`LiHao.Compare.*.yaml`) 清单的版本号、下载链接、发布日期与 SHA-256 | `pwsh -NoProfile -File Source/tools/sync_package_manifests.ps1 -CheckOnly` |
| `sync_i18n.py` | 扫描 `Source/{src,ui,compare_app}` 全部 `i18n::tr*` 文案、同步/裁剪 `compare_en_US.ts`，并在 `--check` 中严检 0 未包裹中文、0 缺失/废弃条目、0 CJK 泄漏与占位符一致 | `python Source/tools/sync_i18n.py --check`（同步：`--sync --apply-dict <json> --prune`） |
| `verify_runtime.ps1` | 干净 Windows-only `PATH` 校验 `Cli`、`Gui`（100%/150% DPI）与 `UiTest` | `pwsh -NoProfile -File Source/tools/verify_runtime.ps1 -Mode Gui -RuntimeDir <dir> -ScaleFactor 1.5` |
| `audit_perf_hotpaths.py` | `<0.5s` 静态扫描 23 类性能/低开销/交互/打印/防旁路热路径反模式（含 `WORKFLOWUX_DEAD_API`、`UI_BYPASS_SHELL_HEADER_OR_PROGRESS`、`TEST_HARDCODED_QWAIT`），支持 `--self-test` 与 `PERF_UX_LEDGER.json` 棘轮门禁 | `python Source/tools/audit_perf_hotpaths.py --check-ledger Source/cmake/inventory/PERF_UX_LEDGER.json` |
| `run_perf_budgets.ps1` | 增量编译并串行运行 `test_perf_budgets` 与 `test_ux_contracts` 帧耗时/低内存/交互预算门禁 | `pwsh -NoProfile -File Source/tools/run_perf_budgets.ps1` |
| `download_sample_helper.py` | 纯标准库多线程原地偏移断点续传与流式解压辅助器（供 `fetch_real_samples.ps1` 调用） | `python Source/tools/download_sample_helper.py --help` |
| `run_large_file.ps1` / `test_large_file.ps1` | 4 GB / 5 万文件大文件与性能基线压测 | `pwsh -NoProfile -File Source/tools/run_large_file.ps1` |
| `manage_explorer_integration.ps1` / `test_explorer_integration.ps1` | 管理与验证 Win10/11 原生 `IExplorerCommand` 右键菜单（支持中英双语状态输出） | `pwsh -NoProfile -File Source/tools/manage_explorer_integration.ps1 -Action Status` |
| `clean_workspace.ps1` | 白名单防呆多线程极速清理重建目录（`_build` / `_install` / `_staging_*`），底层 `robocopy /MIR /MT` | `pwsh -NoProfile -File Source/tools/clean_workspace.ps1`（加 `-Scope Build` / `-DryRun`） |
| `setup_fast_host.ps1` | 一键生成 `.toolchain.local.json`、配置 `SCCACHE_DIR`/`SCCACHE_CACHE_SIZE`/`VSLANG` 用户环境变量、安装 VS 英语包与 `lld-link`、配置 Defender 排除构建与样本目录 | `pwsh -NoProfile -File Source/tools/setup_fast_host.ps1 -WriteLocalConfig -ConfigureUserEnv -InstallLldLink -ConfigureDefenderExclusions` |
| `pre_commit_hook.ps1` | 本地 Git `pre-commit` 秒级轻量校验（BOM、门禁防误改、版本一致） | 见 §4 启用说明 |

---

## 2. CMake Presets 与 CTest 分层标签

### 2.1 `Source/CMakePresets.json` 预设
- `dev`：Release + Ninja + `BFC_OFFSCREEN_TESTS=ON` + `CMAKE_EXPORT_COMPILE_COMMANDS=ON` → `_build/gate-check`
- `v3-msvc2022-release`：Release + Ninja + 实窗测试（12 并发 + 桌面互斥锁）→ `_build/v3-msvc2022-release`
- `asan`：RelWithDebInfo + Ninja + MSVC `/fsanitize=address`（专用于 T1 无 UI 核心层内存越界/UAF 检测）→ `_build/asan`

> **编译加速说明**：中文 Windows MSVC 默认环境下 `sccache` 会因非 ASCII `/showIncludes` 前缀自动回退为 Core/UI 共享 PCH + 第三方静态库 `UNITY_BUILD`；运行 `pwsh -NoProfile -File Source/tools/setup_fast_host.ps1 -InstallVsEnglishPack -ConfigureDefenderExclusions` 加装 VS 英语包后即可通过 `VSLANG=1033` 自动解锁 `sccache` 跨目录缓存。

### 2.2 CTest `LABELS` 分层（配合 `dev.ps1 -Labels` 使用）
- **层级标签**：`t1_core`、`t2_ui`、`t3_shell`
- **模块标签**：`core_domain`、`core_io`、`core_algorithms`（细分为 `core_algo_archive`、`core_algo_table`、`core_table_adapters`、`core_algo_core`、`core_algo_media`、`core_algo_platform`）、`core_execution`、`core_infrastructure`、`core_application`、`core_shellext`、`ui_kit`、`ui_binary`、`ui_text`、`ui_folder`、`ui_table`、`ui_image`、`ui_archive`、`ui_executable`、`ui_media`、`ui_registry`、`shell`

---

## 3. Qt 自动化 UI 几何与对比度体检器（`bfctest::auditWidgetTree`）

位于 [bfc_ui_test_support.h](../test_support/bfc_ui_test_support.h)，在视觉看图前以 0 视觉 Token 秒级扫描可见控件树：
- **文字截断**：对比可见 `QLabel`/`QPushButton`/`QTabBar` 文本实际像素宽（`fontMetrics().horizontalAdvance`）与内容区宽度；
- **控件重叠与越界**：扫描同层兄弟控件几何交集与超出父容器边界；
- **零尺寸交互控件**：捕获可见但宽或高为 0 的按钮/输入框/下拉框；
- **Win95 助记符残留**：检测 `(S)` / `(F)` / `(E)` / `(R)` / `(V)` / `(T)` / `(H)` / `(N)`；
- **WCAG 2.1 对比度**：提供 `bfctest::contrastRatio(fg, bg)`，校验深浅主题正文 ≥ 4.5:1、大字/图标 ≥ 3.0:1。

---

## 4. 本地 Git `pre-commit` 钩子与高频排障备忘

```powershell
# 一次设置即可在每次 git commit 前自动拦截 BOM 丢失、门禁误改与版本不一致
Set-Content -LiteralPath .git/hooks/pre-commit -Encoding ascii -Value "#!/bin/sh`npwsh -NoProfile -File Source/tools/pre_commit_hook.ps1`nexit `$?`n"
```

- **PDF 导出禁 `QPrinter(HighResolution)`**：Windows Print Spooler 查询可能卡死 80+ 秒，统一使用纯软件 `QPdfWriter`（150 DPI）。
- **新增持久化会话/工作区字段**：必须同步在对应模块 `*_factory.cpp` 校验表中登记，否则 `WindowTests::workspaceRoundTrip` / `test_shell_e2e` 会报未知字段错误。

---

## 5. L2 里程碑发布标准流水线与汇报模板

### 5.1 标准步骤（每阶段在独立 `pwsh` 进程执行防 PATH 溢出）
0. **前置独立对抗审查（强制准入闸门）**：在改版本号和清洁构建前，先独立对照本版本迭代目标与全部改动（`prevTag..HEAD`）做对抗审查，确认所有目标真实实现闭环、无敷衍降级且 **0 P0 / 0 P1**；发现未达标或 P0/P1 缺陷须先修复补测并重跑 Full 门禁，全部达标后方可进入步骤 1。
1. 同步 5 处版本号：`bump_version.ps1 -Version vX.Y.Z -Build YYYYMMDD_HHMMSS`，并更新 `Source/release/vX.Y.Z/`、`CHANGELOG.md`、`ITERATION_PLAN.md`、`README.md`、`Source/README.md`。
2. 跑全量账单、双语与热路径机审、门禁及回滚必红：`python Source/tools/sync_i18n.py --check` + `check_refactor_ledger.ps1 -Mode All` + `audit_perf_hotpaths.py --check-ledger Source/cmake/inventory/PERF_UX_LEDGER.json` + `gate.ps1 -Mode Full -OffscreenTests` + `gate.ps1 -Mode RevertCheck ...`。
3. 通过 `clean_workspace.ps1` 清理 `_build` / `_install` 后执行：`build_release.ps1`（`Toolchain → Configure → Build → Test → Install`）→ `audit_install.ps1` → `archive_symbols.ps1 -RequireSymbols` → `test_installer_e2e.ps1` → `package_release.ps1`（`Stage → Publish → FormalAudit`，可选接入 `sign_artifacts.ps1`）→ `sync_package_manifests.ps1`。
4. 更新 `Final_Releases/LATEST.txt`，使用 `verify_runtime.ps1` 跑干净 `PATH` `Cli` + `Gui (100%/150%)`，并跑 `test_real_samples.ps1 -Full -CleanPath`、`test_real_samples.ps1 -Large` 与 `test_dpi_real_samples.ps1 -Full`。
5. 通过 `clean_workspace.ps1` 删除 `_build` / `_install` / `_staging_*` 临时目录，合并分支回 `main`，打 Tag `vX.Y.Z`，推送 Gitee（`main` + Tag）与 GitHub（`release/vX.Y.Z` + Tag）。

### 5.2 批次交付汇报必备四项（只认原始输出，禁止转述）
1. `gate_report.json` 核心字段（守卫自检、棘轮/下限/行数读数、Inventory & Honesty、CTest 摘要、新增主入口测试名）；
2. `RevertCheck` 回滚必红原始退出码与恢复结果；
3. `_real_samples/` 真实样本与 100%/150% 动态实屏（含本次读取物理尺寸与 DPI）覆盖率（`已测/总数`）；
4. 未执行项明确写“未执行 + 原因”。

---

## 6. `_real_samples/` 本地真实样本库索引（不入 Git）

- `00_malformed_edge/`：34 个核心截断/0 字节/混合编码/损坏头样本 + **12 套官方公开畸形测试集（2,190+ 文件）**：`JSONTestSuite`、`toml-test`、`yaml-test-suite`、`html5lib-tests`、`libxml2_xml_errors`、`PngSuite`、`csv-spectrum`、`snyk_zip_slip`、`calamine_office`、`taglib_media`、`qpdf_pdf`、`goblin_pe`
- `01_table/`：常规 CSV/TSV/XLSX/XLSM/ODS/HTML/JSONL/SQLite + NOAA 原生定宽气象报表（`11/35 MiB`）+ **`large_table/`**（`GeoNames 1.67 GiB / 1,200 万行` TSV、`OpenFoodFacts 13.27 GiB` CSV、**`NOAA GHCND 2024 vs 2025` 同 Schema GB 级真差异对**、**`MTGJSON ~500 MiB` 原生多表复杂 SQLite**）
- `02_text/` & `03_text_merge/`：多编码源码、PDF/DOCX/**PPTX/ODT**/RTF、16 类 `Loghub` 生产日志、Kubernetes `3.3 MiB` OpenAPI JSON、**`large_text/`**（`1.06 GiB + 1.70 GiB` 维基 XML + `181 MiB` 旧金山 GeoJSON）与三方合并样本（含 **`SQLite 3.47/3.48/3.49` `9 MiB` C 源码** + **JSON/YAML/TOML/XML 四大结构化三方合并**）
- `04_folder/` & `05_folder_merge/`：常规源码目录 + `mixed_multiformat_v1 / v2` + `linux_large_pair/`（`Linux 6.12.6` vs `6.12.7`，`173,240` 真实文件）+ Windows 长路径（`>260` 字符）/ 目录联接 / 属性边界
- `06_binary_hex/` & `12_large_stress/`：4 张真实 Linux ISO（约 `20 GiB`）、Linux/LLVM 大源码归档与 **Arch Linux 官方原生 `.pkg.tar.zst` 大包**；另支持 `-Profile Extreme100GB -ExtremeDir <dir>` 断点续传拉取 **`44.16 GiB` Qwen2.5-72B + `46.52 GiB` DeepSeek-R1-70B 原生 GGUF 权重** 与 **Wikimedia `24.22 GiB` 官方 `.xml.bz2`（原生流式解压 `~102 GiB` 英文维基单文件 XML）**
- `07_image/`：常规各格式图片（含 **PngSuite 原生 16-bit/ch PNG、Google 动态 WebP、Microsoft 官方 ICO、Pillow 原生 BMP**）+ **ESA Hubble 324 MP（42.5 MiB）& Webb 123 MP（17/23 MiB）** 超高分辨率天文原图
- `08_archive/` / `09_pe_executable/` / `10_media/` / `11_registry/`：四大专业查看器常规样本（含 **Arch Linux 原生 `.pkg.tar.zst`**、**Mozilla/TagLib 原生 `.opus`/`.aiff`**、**Windows 原生多行 `REG_MULTI_SZ`/`REG_BINARY`**）+ **`180 MiB` 相邻版本 `Electron` x64 & ARM64 原生 PE 对** + **`705 MiB – 4.2 GiB` Blender 4K/1080p 开源电影** + **`73 MiB + 161 MiB` 真实 Windows UTF-16LE 大注册表跨版本差异对**
- `13_stress_corpus/`：用户自扩百 GB 级高强度压测区（`dirty/`、`clean_pairs/`、`merge_triples/`、`extreme_large/`，与 `00..12` 隔离以免拖慢 20 秒发版门禁，由 `run_corpus_stress.ps1` 专属扫描与断点续跑）

---

## 7. `--cli-batch-stdin` 高速 JSONL 管道协议（产品化契约）

用于免进程冷启动高频批量比对/合并（如 `test_real_samples.ps1`、`run_corpus_stress.ps1` 与外部 CI 自动化）：

- **启动**：`Compare.exe --cli-batch-stdin`
- **请求（stdin，UTF-8 JSONL，单行 `≤ 1 MiB`，空行忽略）**：
  - 纯参数数组：`["--text-compare", "a.txt", "b.txt"]`
  - 带关联 ID 对象：`{"id": "req-001", "args": ["--text-merge", "--structured", "auto", "base.json", "l.json", "r.json", "--merge-output", "out.json"]}`
- **响应（stdout，每请求一行紧凑 JSON，立即 flush）**：
  - `{"exitCode": 0|1|2, "stdout": "...", "stderr": "..."[, "id": "req-001"]}`
- **安全与退出契约**：`0` 相同/成功、`1` 差异/冲突、`2` 参数或运行错误；拒绝非字符串元素、超 1 MiB 畸形行及嵌套 `--cli-batch-stdin`；`stdin` 关闭后干净退出 `0`。
