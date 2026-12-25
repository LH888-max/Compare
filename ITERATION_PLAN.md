# Compare 对比大师 — 迭代路线图（活跃精简版）

> 更新日期：2026-12-25 · 当前正式基线：**`v7.7.0`**（构建号 `20261223_194500`，Tag `v7.7.0`）
> 工程规范：[AGENTS.md](AGENTS.md) · 工具手册：[TOOLS_GUIDE.md](Source/tools/TOOLS_GUIDE.md) · 代码地图：[CODE_MAP.md](Source/docs/CODE_MAP.md) · UI 规范：[DESIGN_SYSTEM.md](Source/ui/DESIGN_SYSTEM.md) · 已发布里程碑索引：[MILESTONES.md](Source/docs/MILESTONES.md) · 变更日志：[CHANGELOG.md](CHANGELOG.md)

---

## 1. 产品定位与边界

- **定位**：纯本地文件/文件夹/表格/二进制/图像/归档/PE/注册表/媒体对比、合并与同步（**不做**远程、FTP/SFTP/WebDAV、VFS、云盘与 VCS）。
- **路线**：守住 `C++20 + C（静态开源库）+ Qt 6` 极致轻量本体，依托 A5/A6 物理隔离按 **“算法/架构轨” ↔ “UI/交互轨”** 交替推进，保持 >100 GB 有界流式、零数据损坏与全中文 Apple 桌面体验。

---

## 2. 后续迭代规划（`v7.7.1 → v8.0.0`）

| 版本 | 主攻轨道 | 核心目标 |
| --- | --- | --- |
| **`v7.7.1`** | **内部架构纯化与开源底座彻底重构版（零 UI 布局变动 · 计划已定案）** | 零老用户兼容包袱一次到位：① 纯源码静态替换 **9 个开源库**（`xxHash`/`xdiff`/`SQLite`/`toml++`/`ryml`/`yyjson`/`lexbor`/`TagLib`/`libarchive`），默认标准对齐无感升级 Histogram + 缩进启发式，彻底拔除 `tar.exe`/`winsqlite3.dll` 与 ~1 万行手写解析债；② 全仓契约/内存/RAII/热点减压/便携配置与工具链零硬编码（`toolchain_env.psm1` + `Qt6 6.8...<7.0`）；③ 10 个内嵌页正名 `*Page` + `Source/src/` 9 子目录 + 3 依赖解耦算法库 + 一次性门禁与 CI 升级；④ 20–30 GB 真实大样本 + 数千官方脏数据压测与总账单/对抗审查闭环。 |
| **`v7.8.0`** | **格式广度 + 极限性能版（核心层）** | ① 文档/表格补齐 **`.xls`（BIFF8）/ `.pptx` / `.rtf`** 与复杂版面 PDF 优化；<br/>② 文件夹 **50 万+ 小文件极速增量扫描缓存** + **NTFS 软/硬链接与属性精细对比**。 |
| **`v7.9.0`** | **高阶交互与视觉补完版（UI 层）** | ① 补齐剩余 5 个工作流页 `EmptyStateOverlay` 等视觉统一；<br/>② 文本双栏 **代码缩略地图（Minimap）** 与多光标/列选编辑；<br/>③ 主窗口 **多标签左右分屏**、自定义工具栏、图像 **R/G/B/A 独立通道差异视图** 与 120Hz/Win11 Sparse MSIX 打磨。 |
| **`v8.0.0`** | **工程化与跨平台基座版** | ① 持续性能回归看门狗与发版自动化签名流水线；<br/>② 基于纯净无 UI 核心层评估向 macOS / Linux 扩展。 |

### `v7.7.1` 执行阶段简表（8 个原子停靠包 · 严禁跳过）

| 阶段 | 核心交付 | 机械验收门禁 |
| --- | --- | --- |
| **P0 基线与底座** | 切 `refactor/v7.7.1-architecture`；落盘 `REFACTOR_LEDGER.json`、`check_refactor_ledger.ps1`、`toolchain_env.psm1`、`Qt6 6.8...<7.0`、基线数据、`fetch_real_samples.ps1`（~20–30 GB 真实样本 + 数千官方脏数据）及修复 `test_real_samples.ps1` | 账单基线跑通；洁净 `PATH` 换机模拟通过；基线耗时/体积/断言归档 |
| **P1 开源底座置换** | **1A** `xxHash`+`xdiff`+`SQLite`；**1B** `toml++`+`ryml`+`yyjson`+`lexbor`；**1C** `TagLib`；**1D** `libarchive`（`CMake` 启 `C CXX RC`，0 预编译二进制，`Compare.exe` 增重 `≤8 MB`） | 每子批 T1/T2 绿灯 + 旧代码 `git rm` + 畸形边界单测 + 阶段末独立只读对抗审查 |
| **P2 契约与清债** | 4 个纯头文件拆 `.cpp`；剥离底层 `QSettings`；清死兼容控件/旧键/别名；`appidentity`/`workflowid`/`formatutils`/`isDarkPalette`/HTML 报告色单源；便携 INI 模式；封堵 6 处 `readAll()`、38 处 `delete`、3 处裸 Win32 句柄、28 处 detach、CLI `OrganizationName` Bug；全库 `>1,050` 热点压回 `800–950` 行 + 消灭 `*_ops.cpp` + `HexViewWidget ≤1,800`；核心补废弃宏 + `.clang-tidy`；QML `10→11px` & 语法色入 `apptheme` | `check_refactor_ledger.ps1` 本批全归零 + `lint_diff -RunClangTidy` + 独立只读对抗审查 |
| **P3 结构与门禁（已完成）** | 幂等脚本批量 10 页正名 `*Page`（49 文件重命名 / 68 文件 1,406 处更新）；`Source/src/` 196 文件归入 9 业务子目录（`core`/`binary`/`text`/`folder`/`table`/`archive`/`media`/`platform`/`cli`）并消除跨模块 `*_internal.h`；拆 `bfc_algo_core`/`bfc_algo_media`/`bfc_algo_platform` 3 库并重挂 T1 最小依赖；一次性升级 `legacy_guards.cmake`（23/23 自检、26 棘轮/下限、12 类硬锁）、`guard_selftest/`、`gate.ps1`、`inventory/*.json` 与 `.github/workflows/ci.yml` 校验 | 全量编译 + `gate.ps1 -Mode Full`（70/70 CTest）全绿 + `V771_NO_RAW_WIN32_HANDLE` `RevertCheck` 必红 + 对抗扫描清零（`REFACTOR_LEDGER` 20/21 已清零） |
| **P4 合规与 L2 验收** | 同步 `THIRD_PARTY_NOTICES.md`、`licenses/`、`CODE_MAP.md`、清零测试最后 2 处 `SIGNAL()`；全量 L2 回归 + T1 ASan + `test_real_samples.ps1 -Full/-Large/-CleanPath` + 量化对比报告 | `REFACTOR_LEDGER` 21/21 全清零 + `gate.ps1 -Mode Full` + ASan + 峰值内存达标 |

---

## 3. 历史版本按需查阅（不常驻本文件）

- 如需回顾已发布里程碑（`v5.07–v7.7.0`），按需读取 [Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)；
- 如需查看 `v6.6–v7.5` 详细批次归档或逐条变更，分别读取 [Source/docs/ITERATION_ARCHIVE.md](Source/docs/ITERATION_ARCHIVE.md) 与 [CHANGELOG.md](CHANGELOG.md)。

---

## 4. 版本发布 Git 与双远端规范

1. 特性分支验收通过后合入 `main` 并清理临时分支；
2. 通过 `Source/tools/bump_version.ps1` 同步 5 处版本号，更新 `Source/release/vX.Y.Z/`、`LATEST.txt`、`CHANGELOG.md`、[Source/docs/MILESTONES.md](Source/docs/MILESTONES.md)、本文件及两份 `README.md`，打标准 Tag `vX.Y.Z`；
3. 推送 `main` 与 Tag 至 Gitee，推送 `release/vX.Y.Z` 与 Tag 至 GitHub（绝不强推受保护分支）。
