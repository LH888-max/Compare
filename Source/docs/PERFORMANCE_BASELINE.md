# Compare 对比大师 — 本机性能基线（现行版本实测）

- **工具**：`Source/performance_benchmark/`（`CompareLargeFileValidation`）与 `Source/tools/test_real_samples.ps1 -Large`
- **原则**：禁止用稀疏文件或小文件推算 100/300 GB 结论；每次大阶段架构或核心引擎改动后重跑真实大样本基线防退化。本文件仅保留最近 3 个里程碑实测对比，更早基线可查 Git 历史与 [MILESTONES.md](MILESTONES.md)。

## v9.4.0 正式发版与 UI 底座约束 / BC5 克制感精修实测快照（2027-01-02，`v9.4.0` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· 清洁 L2 正式包（`Final_Releases/v9.4.0_20270102_193800/`）全链路实测

| 维度 | 指标项 | 硬预算红线 | v9.4.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积与安全加固（L2 正式包）** | `Compare/`（112 文件，含 `Compare.com` + `portable.flag`） / `Compare_v9.4.0_Setup_x64.exe` / `.pdb` 符号归档 / 安装 E2E | 零路径泄露、`GUARD_CF+CETCOMPAT`、`LICENSE`+PNG 完备、沙盒安装卸载零残留 | **`47.58 MiB`（`49,891,877` B）** / **`16.87 MiB`（`17,684,534` B）**；`license=GPLv3`、`appxPng=OK`、`hardening=GUARD_CF+CETCOMPAT`、`pathLeak=0`；`.pdb` 符号归档 `3` 文件（`126,382,080` B）；`test_installer_e2e` 沙盒 `fresh=OK` / `upgrade=OK` / `uninstall=OK` / `formalInstallUntouched=True`；Winget SHA-256 自动同步通过 | 完成 Batch 0–4 全仓交互底座升级、双页树视图重构与全部 UX 精修，安装包仅增 `+65 KiB` |
| **断言、双语与全量门禁** | CTest / 守卫 / 账单 / 热路径 / 双语 / 回滚必红 | 0 告警、0 违规、0 漏译、0 固定 `qWait` | Qt **`4,715`** / `REQUIRE` **`3,259`**；`gate.ps1 -Mode Full` 离屏全绿 + **`73/73`** 实窗 CTest（`111.37s`）+ `23/23` 自检 + `26/26` 棘轮 + `21/21` 总账 + **`23/23`** 热路径 0 违规 + **`sync_i18n` `5,912/5,912` 零漏译** + `RevertCheck`（`foldercomparepage.cpp` `exit=8 → 0`） | 全仓 `638` `.cpp` / `281/281` `.h`（11 个子 `CMakeLists`）全面达标，`TextComparePage` 瘦身至 `2,080/2,500` 行 |
| **CleanPath 独立运行时** | `verify_runtime.ps1`（`Cli` 含 `Compare.com` + `100%/150% Gui`） | 零 PATH 外部依赖、零 stderr | `Cli`（`compareCom=OK`, `stderr=empty`）+ `100% Gui` + `150% Gui` 全部一次通过（实屏 `2560×1516 @168DPI`） | CleanPath 独立发布运行时零外部依赖 |
| **真实样本全量（`-Full -CleanPath`）** | 12 套官方畸形集 + 全工作流配对（14 路 `--cli-batch-stdin` 常驻池） | 零崩溃、0 失败 | **`2,207/2,207` 畸形 + `107/107` 工作流对，0 失败，总耗时 `9.63s`** | CleanPath 独立发布运行时零外部依赖，9.63s 全绿 |
| **GB 级大样本（`-Large`）** | 35 项全工作流 GB 级样本（2 路并行隔离 `PeakWS`） | `35/35` 全绿、有界内存 | **`35/35` PASS（0 失败，`174.41s`）** | 35 项全工作流 GB 级真实大样本有界流式全绿 |
| **双语 DPI 实窗矩阵（`-Full`）** | 中/英双语 × 100%/150% DPI × 浅/深色 × 13 真实样本场景（`2560×1516 @168DPI`） | `104/104` 零裁切零崩溃 | **`104/104` PASS（`110.44s`）** + 独立代码对抗审查 **PASS（0 P0 / 0 P1）** + 真 DPI 视觉克制审查 **VISUAL_PASS（0 P0 / 0 P1，主对比区 82%–87%）** | 全双语 × 双 DPI × 双主题实窗验收与 BC5 克制感全绿 |

## v9.3.0 正式发版与商业级体验跃迁实测快照（2027-01-02，`v9.3.0` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· 清洁 L2 正式包（`Final_Releases/v9.3.0_20270102_150000/`）全链路实测

| 维度 | 指标项 | 硬预算红线 | v9.3.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积与安全加固（L2 正式包）** | `Compare/`（112 文件，含 `Compare.com` + `portable.flag`） / `Compare_v9.3.0_Setup_x64.exe` / `.pdb` 符号归档 / 安装 E2E | 零路径泄露、`GUARD_CF+CETCOMPAT`、`LICENSE`+PNG 完备、沙盒安装卸载零残留 | **`47.33 MiB`（`49,626,149` B）** / **`16.80 MiB`（`17,618,187` B）**；`license=GPLv3`、`appxPng=OK`、`hardening=GUARD_CF+CETCOMPAT`、`pathLeak=0`；`.pdb` 符号归档 `3` 文件（`127,275,008` B）；`test_installer_e2e` 沙盒 `fresh=OK` / `upgrade=OK` / `uninstall=OK` / `formalInstallUntouched=True`；Winget SHA-256 自动同步通过 | 新增 Batch 0–3 全部商业级功能（含实时监听、表格脏缓冲/内联差异/排序、只读锁、图像 ROI/遮罩、打印 Inspector 与引导页），安装包仅增 `+79 KiB` |
| **断言、双语与全量门禁** | CTest / 守卫 / 账单 / 热路径 / 双语 / 回滚必红 | 0 告警、0 违规、0 漏译、0 固定 `qWait` | Qt **`4,611`** / `REQUIRE` **`3,251`**；**`76/76`** 离屏（`130.73s`）+ **`73/73`** 实窗（`102.73s`）CTest + `23/23` 自检 + `26/26` 棘轮 + `21/21` 总账 + **`23/23`** 热路径 0 违规 + **`sync_i18n` `5,801/5,801` 零漏译** + `RevertCheck`（`externalchangebanner.cpp` `exit=8 → 0`） | 全仓 `629` `.cpp` / `277/277` `.h`（11 个子 `CMakeLists`）全面达标，13 大核心类全 `≤ 2,500` 行 |
| **CleanPath 独立运行时** | `verify_runtime.ps1`（`Cli` 含 `Compare.com` + `100%/150% Gui`） | 零 PATH 外部依赖、零 stderr | `Cli`（`compareCom=OK`, `stderr=empty`）+ `100% Gui` + `150% Gui` 全部一次通过（实屏 `2560×1516 @168DPI`） | CleanPath 独立发布运行时零外部依赖 |
| **真实样本全量（`-Full -CleanPath`）** | 12 套官方畸形集 + 全工作流配对（14 路 `--cli-batch-stdin` 常驻池） | 零崩溃、0 失败 | **`2,207/2,207` 畸形 + `107/107` 工作流对，0 失败，总耗时 `11.19s`** | CleanPath 独立发布运行时零外部依赖，样本覆盖扩增且耗时更快 |
| **GB 级大样本（`-Large`）** | 34 项全工作流 GB 级样本（2 路并行隔离 `PeakWS`） | `34/34` 全绿、有界内存 | **`34/34` PASS（0 失败，`175.79s`）** | 34 项全工作流 GB 级真实大样本有界流式全绿 |
| **双语 DPI 实窗矩阵（`-Full`）** | 中/英双语 × 100%/150% DPI × 浅/深色 × 13 真实样本场景（`2560×1516 @168DPI`） | `104/104` 零裁切零崩溃 | **`104/104` PASS（`124.22s`）** + 独立对抗审查复审 **PASS（0 P0 / 0 P1）** + 视觉审查 **VISUAL_PASS** | 全双语 × 双 DPI × 双主题实窗验收全绿 |

## v9.2.0 正式发版与商业级成熟度跃迁实测快照（2027-01-02，`v9.2.0` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· 清洁 L2 正式包（`Final_Releases/v9.2.0_20270102_100500/`）全链路实测

| 维度 | 指标项 | 硬预算红线 | v9.2.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积与安全加固（L2 正式包）** | `Compare/`（112 文件，含 `Compare.com` + `portable.flag`） / `Compare_v9.2.0_Setup_x64.exe` / `.pdb` 符号归档 / 安装 E2E | 零路径泄露、`GUARD_CF+CETCOMPAT`、`LICENSE`+PNG 完备、沙盒安装卸载零残留 | **`47.05 MiB`（`49,337,165` B）** / **`16.73 MiB`（`17,537,519` B）**；`license=GPLv3`、`appxPng=OK`、`hardening=GUARD_CF+CETCOMPAT`、`pathLeak=0`；`.pdb` 符号归档 `3` 文件（`120,778,752` B）；`test_installer_e2e` 沙盒 `fresh=OK` / `upgrade=OK` / `uninstall=OK` / `formalInstallUntouched=True`；Winget SHA-256 自动同步通过 | 新增 Batch 1–5 全部模块化隔离、4 大 BC5 特性与全量英文润色，安装包仅增 `+79 KiB` |
| **断言、双语与全量门禁** | CTest / 守卫 / 账单 / 热路径 / 双语 / 回滚必红 | 0 告警、0 违规、0 漏译、0 固定 `qWait` | Qt **`4,631`** / `REQUIRE` **`3,232`**；**`77/77`** 离屏（`78.79s`）+ **`74/74`** 实窗（`95.07s`）CTest + `23/23` 自检 + `26/26` 棘轮 + `21/21` 总账 + **`23/23`** 热路径 0 违规 + **`sync_i18n` `5,682/5,682` 零漏译** + `RevertCheck`（`sessionfoldertree.cpp` `exit=8 → 0`） | 全仓 `618` `.cpp` / `272/272` `.h`（11 个子 `CMakeLists`）全面达标，13 大核心类全 `≤ 2,500` 行 |
| **CleanPath 独立运行时** | `verify_runtime.ps1`（`Cli` 含 `Compare.com` + `100%/150% Gui`） | 零 PATH 外部依赖、零 stderr | `Cli`（`compareCom=OK`, `stderr=empty`）+ `100% Gui` + `150% Gui` 全部一次通过（实屏 `2560×1516 @168DPI`） | CleanPath 独立发布运行时零外部依赖 |
| **真实样本全量（`-Full -CleanPath`）** | 12 套官方畸形集 + 全工作流配对（14 路 `--cli-batch-stdin` 常驻池） | 零崩溃、0 失败 | **`2,197/2,197` 畸形 + `67/67` 工作流对，0 失败，总耗时 `16.56s`** | CleanPath 独立发布运行时零外部依赖 |
| **GB 级大样本（`-Large`）** | 21 项全工作流 GB 级样本（2 路并行隔离 `PeakWS`） | `21/21` 全绿、有界内存 | **`21/21` PASS（0 失败，`172.86s`）** | 并行 `-LargeWorkers 2` 较 v9.1.0 提速约 **36%**，有界流式全绿 |
| **双语 DPI 实窗矩阵（`-Full`）** | 中/英双语 × 100%/150% DPI × 浅/深色 × 13 真实样本场景（`2560×1516 @168DPI`） | `104/104` 零裁切零崩溃 | **`104/104` PASS（`110.61s`）** + 68 张全独立弹窗双主题实图 + 三路独立对抗复审全 **GO** | 全双语 × 双 DPI × 双主题 × 全独立弹窗像素级与 WCAG 对比度（`≥ 6.3:1`）验收通过 |
