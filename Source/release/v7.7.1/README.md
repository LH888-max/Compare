# Compare 对比大师 v7.7.1（构建号 `20261225_132500`）

> 里程碑主题：**内部架构纯化与开源底座彻底重构版（零 UI 布局变动 · 9 个许可安全开源库纯源码静态编入 · 彻底拔除外部 `tar.exe` / `winsqlite3.dll` 依赖 · 工具链与运行配置零硬编码 · 10 页正名 `*Page` 与 `Source/src/` 9 子目录物理重构 · 重构总账 `21/21` 全清零 · `23/23` 自检 · `26` 条棘轮/下限全绿 · `70/70` CTest · `43/43` T1 ASan · `4/4` QmlLint）**

## 核心更新

1. **开源底座彻底静态置换（零预编译二进制、零外部系统工具依赖）**：
   - 纯源码静态编入 **9 个许可安全开源库**（`xxHash`、`libxdiff`、`SQLite3`、`toml++`、`rapidyaml (ryml)`、`yyjson`、`lexbor`、`TagLib`、`libarchive` + `zlib`/`liblzma`/`bzip2`/`zstd`），全面替换手写解析器并拔除外部 `tar.exe` 与 `winsqlite3.dll` 依赖；
   - 默认标准文本对齐无感升级为 `libxdiff` Histogram + 缩进启发式，兼顾结构化代码可读性与性能；
   - `Compare.exe` 实测仅增重 `+3.46 MiB`（远低于 `≤ 8 MiB` 预算），完整部署包瘦身至 ~`87 MiB`（零冗余 `lib/`/`include/` 与三方 DLL），同步落盘 18 份 `Source/licenses/` 许可文件与 `Source/THIRD_PARTY_NOTICES.md`。
2. **契约清债、内存与并发安全收口**：
   - 将 5 个纯头文件实现（含 `maskedpattern`）正规拆分为 `.h + .cpp`；剥离核心层 `QSettings` 至 `bfc_infrastructure`；清理死兼容控件与历史旧键（含 `lookaheadSpin_`）；
   - 确立 `appidentity`、`workflowid`、`formatutils`、`isDarkPalette` 与 HTML 报告色单一真源，支持便携 INI 配置模式与 `toolchain_env.psm1` 工具链零硬编码（`Qt6 6.8...<7.0`）；
   - 封堵无界 `readAll()`、裸 `delete`、裸 Win32 句柄（含 Authenticode 证书）、`detach` 线程与 CLI `OrganizationName` 缺陷；全仓 `>1,050` 行热点压回安全水位、消灭 `*_ops.cpp` 假拆，修复 `DelimitedRecordReader` 不对称行数 EOF 4 MiB 反复分配瓶颈（`nginx_json_logs.jsonl` 由 >45s 超时压至 `2.16s`）。
3. **结构正名与门禁升级**：
   - 10 个内嵌工作流页统一正名为 `*Page`（49 文件重命名）；`Source/src/` 归入 9 个业务子目录（`core`/`binary`/`text`/`folder`/`table`/`archive`/`media`/`platform`/`cli`）并消除跨模块 `*_internal.h`；算法层按依赖解耦为 `bfc_algo_core`、`bfc_algo_media`、`bfc_algo_platform`；
   - 升级 `legacy_guards.cmake`（`23/23` 自检、`26` 条棘轮/下限、`13` 类硬锁含 `HexViewWidget`）、`.clang-tidy`、`REFACTOR_LEDGER.json`（`21/21` 清零并接入 CI `-Mode All`）与 `.github/workflows/ci.yml` SHA-256 校验。
4. **高压真实样本与安全验证**：
   - 经 43/43 T1 MSVC ASan 内存安全验证与 ~10.2 GiB 真实大样本 + `1,511` 个官方畸形测试集（`JSONTestSuite`/`toml-test`/`yaml-test-suite`/`html5lib-tests`）+ `66` 组配对与三方合并压测全绿：5.91 GiB / 3.71 GiB ISO 二进制流式比对恒定 `146 MiB` 峰值工作集，141 MiB `.tar.xz` 归档全量解压校验 `PeakWs ≤ 107 MiB`。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.7.1_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
