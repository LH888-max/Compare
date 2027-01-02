# Compare 对比大师 — 本机性能基线（现行版本实测）

- **工具**：`Source/performance_benchmark/`（`CompareLargeFileValidation`）与 `Source/tools/test_real_samples.ps1 -Large`
- **原则**：禁止用稀疏文件或小文件推算 100/300 GB 结论；每次大阶段架构或核心引擎改动后重跑真实大样本基线防退化。本文件仅保留最近 3 个里程碑实测对比，更早基线可查 Git 历史与 [MILESTONES.md](MILESTONES.md)。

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
