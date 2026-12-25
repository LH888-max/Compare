# v7.7.1 L2 发布验收清单

- [x] P0 基线与底座：`REFACTOR_LEDGER.json`、`check_refactor_ledger.ps1`、`toolchain_env.psm1`、`Qt6 6.8...<7.0`、`fetch_real_samples.ps1`（~10.2 GiB 真实大样本 + 1,511 个官方/畸形样例）及 `test_real_samples.ps1` 严格退出码与大样本压测闭环
- [x] P1 开源底座置换：纯源码静态替换 9 个许可安全开源库（`xxHash`/`libxdiff`/`SQLite3`/`toml++`/`ryml`/`yyjson`/`lexbor`/`TagLib`/`libarchive`），默认对齐无感升级 Histogram + 缩进启发式，彻底移除外部 `tar.exe` / `winsqlite3.dll` 与手写解析债
- [x] P2 契约与清债：5 个纯头文件拆 `.cpp`、剥离核心层 `QSettings`、清理死兼容控件与旧键、单源化 `appidentity`/`workflowid`/`formatutils`/`isDarkPalette`/HTML 报告色、支持便携 INI、封堵 `readAll()`/`delete`/裸 Win32 句柄/`detach`/CLI Bug、压降热点与消灭 `*_ops.cpp`、补齐 `.clang-tidy`
- [x] P3 结构与门禁：10 个内嵌页正名 `*Page`、`Source/src/` 归入 9 业务子目录并消除跨模块 `*_internal.h`、拆 `bfc_algo_core`/`bfc_algo_media`/`bfc_algo_platform` 3 库、升级 `legacy_guards.cmake`（23/23 自检、26 棘轮/下限、13 类硬锁）与 CI SHA-256 校验
- [x] P4 合规与压测：同步 `THIRD_PARTY_NOTICES.md`、`licenses/`（18 份许可文件）、`CODE_MAP.md`，修复 `DelimitedRecordReader` 不对称 EOF 分配瓶颈，完成 43/43 T1 MSVC ASan、`REFACTOR_LEDGER` 21/21 清零与全量真实大样本/畸形集回归
- [x] L2 清洁发版流水线：合并 `refactor/v7.7.1-architecture` 至 `main`、同步 5 处版本号为 `v7.7.1`（`20261225_132500`）、清空 `_build`/`_install` 洁净构建 + 完整门禁与 `RevertCheck` + `audit_install.ps1` + Inno Setup 单文件封包 + `FormalAudit` + 干净 PATH CLI/GUI（100%/150% DPI）与真实样本复验
