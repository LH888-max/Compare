# Compare 对比大师 — 本机性能基线（现行版本实测）

- **工具**：`Source/performance_benchmark/`（`CompareLargeFileValidation`）与 `Source/tools/test_real_samples.ps1 -Large`
- **原则**：禁止用稀疏文件或小文件推算 100/300 GB 结论；每次大阶段架构或核心引擎改动后重跑真实大样本基线防退化。本文件仅保留最近 3 个里程碑实测对比，更早基线可查 Git 历史与 [MILESTONES.md](MILESTONES.md)。

## v9.1.0 正式发版与全表面 Apple 化/BC5 重度微操实测快照（2026-12-31，`v9.1.0` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· 清洁 L2 正式包（`Final_Releases/v9.1.0_20261231_113300/`）全链路实测

| 维度 | 指标项 | 硬预算红线 | v9.1.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积与安全加固（L2 正式包）** | `Compare/`（112 文件，含 `Compare.com` + `portable.flag`） / `Compare_v9.1.0_Setup_x64.exe` / 成品安检 | 零路径泄露、`GUARD_CF+CETCOMPAT`、`LICENSE`+PNG 完备 | **`46.82 MiB`（`49,099,597` B）** / **`16.65 MiB`（`17,456,756` B）**；`license=GPLv3`、`appxPng=OK`、`hardening=GUARD_CF+CETCOMPAT`、`pathLeak=0`、Winget SHA-256 自动同步通过 | 新增全套 Batch 1–4 重度微操、4 大 Apple 弹窗与 12 张高 DPI 双主题安装器侧图仅增安装包 `+221 KB` |
| **断言、双语与全量门禁** | CTest / 守卫 / 账单 / 热路径 / 双语 / 回滚必红 | 0 告警、0 违规、0 漏译 | Qt **`4,401`** / `REQUIRE` **`3,068`**；**`75/75`** 离屏（`68.89s`）+ **`72/72`** 实窗（`86.87s`）CTest + `23/23` 自检 + `26/26` 棘轮 + `21/21` 总账 + **`19/19`** 热路径 0 违规 + **`sync_i18n` `5,495/5,495` 零漏译** + `RevertCheck`（`apptheme_qss.cpp` `exit=8 → 0`） | 全仓 `600` `.cpp` / `263/263` `.h` 全面达标，`test_printbus` 虚拟打印机优化后从 `80.8s` 降至 **`0.53s`** |
| **新增核心渲染预算** | 双栏文本 & 三方合并 `18px` Bezier 连接带（20k/12k 行） | `< 2.0 ms/帧` | 双栏 **`1.20 ms/帧`**、三方合并 **`1.08 ms/帧`**（`test_perf_budgets` `17/17` 串行全绿） | 远低于 120Hz 帧预算，暗色高密度差异与失焦选中态均锁死 WCAG `≥ 4.5:1` |
| **CleanPath 独立运行时** | `verify_runtime.ps1`（`Cli` 含 `Compare.com` + `100%/150% Gui`） | 零 PATH 外部依赖、零 stderr | `Cli`（`compareCom=OK`, `stderr=empty`）+ `100% Gui` + `150% Gui` 全部一次通过（实屏 `2560×1516 @168DPI`） | CleanPath 独立发布运行时零外部依赖 |
| **真实样本全量（`-Full -CleanPath`）** | 12 套官方畸形集 + 全工作流配对（14 路 `--cli-batch-stdin` 常驻池） | 零崩溃、0 失败 | **`2,197/2,197` 畸形 + `67/67` 工作流对，0 失败，总耗时 `16.4s`** | CleanPath 独立发布运行时零外部依赖 |
| **GB 级大样本（`-Large`）** | 21 项全工作流 GB 级样本（含 `324 MP` 天文图与 173k 目录） | `21/21` 全绿、有界内存 | **`21/21` PASS（0 失败，`271.8s`）** | 全部大样本有界流式验证全绿 |
| **双语 DPI 实窗矩阵（`-Full`）** | 中/英双语 × 100%/150% DPI × 浅/深色 × 13 真实样本场景（`2560×1516 @168DPI`） | `104/104` 零裁切零崩溃 | **`104/104` PASS（`136.4s`）** + 288 张全弹窗 100%/150% 实窗图双路独立审图双 **GO** | 全双语 × 双 DPI × 双主题 × 全独立弹窗像素级验收通过 |

## v9.0.0 正式发版与开源完全体实测快照（2026-12-29，`v9.0.0` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· 清洁 L2 正式包（`Final_Releases/v9.0.0_20261229_114745/`）全链路实测

| 维度 | 指标项 | 硬预算红线 | v9.0.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积与安全加固（L2 正式包）** | `Compare/`（112 文件，含 `Compare.com` + `portable.flag`） / `Compare_v9.0.0_Setup_x64.exe` / 成品安检 | 零路径泄露、`GUARD_CF+CETCOMPAT`、`LICENSE`+PNG 完备 | **`46.48 MiB`（`48,740,119` B）** / **`16.43 MiB`（`17,230,746` B）**；`license=GPLv3`、`appxPng=OK`、`hardening=GUARD_CF+CETCOMPAT`、`pathLeak=0`、`qt6CoreSha256` 校验通过 | 含 `Compare.com`、全链路双语 `.qm`、4 卷 22 主题双语离线帮助与 `ZSTD`/`LZ4` 仅增安装包 `+435 KB` |
| **断言、双语与全量门禁** | CTest / 守卫 / 账单 / 热路径 / 双语 / 回滚必红 | 0 告警、0 违规、`OVER_900=0`、0 漏译 | Qt **`4,327`** / `REQUIRE` **`3,004`**；**`75/75`** 离屏（`93.1s`）+ **`72/72`** 实窗（`104.2s`）CTest + `23/23` 自检 + `26/26` 棘轮 + `21/21` 总账 + **`19/19`** 热路径 0 违规 + **`sync_i18n` `5,356/5,356` 零漏译** + `RevertCheck`（`foldersync.cpp` `exit=8 → 0`） | 全仓 586 `.cpp` / 257 `.h` 全面达标，`CompareWindow=2,022/2,500`、`ArchiveComparePage=1,704/2,500` |
| **CleanPath 独立运行时** | `verify_runtime.ps1`（`Cli` 含 `Compare.com` + `100%/150% Gui`） | 零 PATH 外部依赖、零 stderr | `Cli`（`compareCom=OK`, `stderr=empty`）+ `100% Gui` + `150% Gui` 全部一次通过（实屏 `2560×1368 @144DPI`） | `Compare.com` 控制台转发与便携运行零依赖闭环 |
| **真实样本全量（`-Full -CleanPath`）** | 12 套官方畸形集 + 全工作流配对（14 路 `--cli-batch-stdin` 常驻池） | 零崩溃、0 失败 | **`2,197/2,197` 畸形 + `67/67` 工作流对，0 失败，总耗时 `18.4s`** | CleanPath 独立发布运行时零外部依赖 |
| **GB 级大样本（`-Large`）** | 21 项全工作流 GB 级样本（含 `324 MP` 天文图与 173k 目录） | `21/21` 全绿、有界内存 | **`21/21` PASS（0 失败，`277.9s`）** | 全部大样本有界流式验证全绿 |
| **双语 DPI 实窗矩阵（`-Full`）** | 中/英双语 × 100%/150% DPI × 浅/深色 × 13 真实样本场景（`2560×1368 @144DPI`） | `104/104` 零裁切零崩溃 | **`104/104` PASS（`137.9s`）** | 全双语 × 双 DPI × 双主题正式发布运行时像素级验收通过 |

## v8.0.1 正式发版与全局质量清零/BC5 丝滑体验实测快照（2026-12-28，`v8.0.1` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· 清洁 L2 正式包（`Final_Releases/v8.0.1_20261228_224800/`）全链路实测

| 维度 | 指标项 | 硬预算红线 | v8.0.1 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积与安全加固（L2 正式包）** | `Compare/`（108 文件） / `Compare_v8.0.1_Setup_x64.exe` / 成品安检 | 零路径泄露、`GUARD_CF+CETCOMPAT`、`LICENSE`+PNG 完备 | **`45.44 MiB`（`47,644,568` B）** / **`16.01 MiB`（`16,785,274` B）**；`license=GPLv3`、`appxPng=OK`、`hardening=GUARD_CF+CETCOMPAT`、`pathLeak=0` | 新增 GPLv3 `LICENSE`、MSIX PNG 与离线 `F1` 帮助中心仅增安装包 `+90 KB` |
| **断言与全量门禁** | CTest / 守卫 / 账单 / 热路径 / 回滚必红 | 0 告警、0 违规、`OVER_900=0` | Qt **`4,226`** / `REQUIRE` **`2,868`**；**`75/75`** 离屏 + **`72/72`** 实窗 CTest + `23/23` 自检 + `26/26` 棘轮 + `21/21` 总账 + **`19/19`** 热路径 0 违规 + `OVER_900_CPP=0` + `RevertCheck`（`8 → 0`） | 全仓 577 `.cpp` / 253 `.h` 全面达标，新增 `test_v801_ux_security` |
| **主题切换与控件契约** | 多标签同明暗切换 / 主页跨明暗切换 / 9 规则弹窗动态 `showPopup()` | `setStyleSheet == 0` (`< 15ms`) / `< 120ms` / 0 截断 | 同明暗 **`0 ms`（`setStyleSheetDelta=0`）**；主页跨明暗 **`~45 ms`**；4 标签跨明暗 **`setStyleSheetDelta=1`**；全部规则弹窗 `QComboBox`、5 枚 `SegmentedGroup` 按钮与列宽断言全绿 | 彻底根治主题切换重入卡顿与下拉框截断 |
| **真实样本全量（`-Full -CleanPath`）** | 12 套官方畸形集 + 全工作流配对（14 路 `--cli-batch-stdin` 常驻池） | 零崩溃、0 失败 | **`2,197/2,197` 畸形 + `68/68` 工作流对，0 失败，总耗时 `17.4s`** | CleanPath 独立发布运行时零外部依赖 |
| **GB 级大样本（`-Large`）** | 21 项全工作流 GB 级样本（含 `324 MP` 天文图与 173k 目录） | `21/21` 全绿、有界内存 | **`21/21` PASS（0 失败，`276.5s`）** | 全部大样本有界流式验证全绿 |
| **DPI 实窗矩阵（`-Full`）** | 100%/150% DPI × 浅/深色 × 13 真实样本场景（2560×1368 @144DPI） | `52/52` 零裁切零崩溃 | **`52/52` PASS（`65.9s`）** + `verify_runtime` CleanPath `Cli` + `100%/150% Gui` 全绿 | 正式发布运行时像素级验收通过 |
