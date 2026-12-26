# Compare 对比大师 — 本机性能基线（现行版本实测）

- **工具**：`Source/performance_benchmark/`（`CompareLargeFileValidation`）与 `Source/tools/test_real_samples.ps1 -Large`
- **原则**：禁止用稀疏文件或小文件推算 100/300 GB 结论；每次大阶段架构或核心引擎改动后重跑真实大样本基线防退化。本文件仅保留最近 3 个里程碑实测对比，更早基线（`V5.7 – v7.7.1`）已完整归档至 [ITERATION_ARCHIVE.md §6](ITERATION_ARCHIVE.md)。

## v7.10.0 性能、低开销与全交互深度优化实测快照（2026-12-26，`v7.10.0` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· `pwsh -NoProfile -File Source/tools/run_perf_budgets.ps1` & L2 清洁构建封包

| 维度 | 指标项 | 硬预算红线 | v7.10.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积（L2 正式包）** | `Compare.exe` / `Compare/` / `Setup_x64.exe` | 保持纯 Qt Widgets 极致轻量 | **`12.816 MiB`（`13,438,976` B）** / **`44.66 MiB`（`46,834,464` B，104 文件）** / **`15.75 MiB`（`16,515,970` B）** | 仅增 `Compare.exe` `+229 KB`、安装包 `+58 KB` |
| **断言与门禁** | CTest / 守卫 / 回滚必红 / 干净 `PATH` 实窗 | 0 告警、0 违规、全绿 | Qt **`3,687`** / `REQUIRE` **`2,734`**；`72/72` 离屏 + `69/69` 实窗 CTest + `23/23` 自检 + `26/26` 棘轮 + `21/21` 总账 + `RevertCheck` + `verify_runtime`（100%/150% DPI） | 新增 `test_perf_budgets` & `test_ux_contracts` 永久门禁 |
| **真实样本全量** | `test_real_samples.ps1 -Full -CleanPath` & `-Large` | 零崩溃、零失败 | **`1,518/1,518` 畸形 + `66/66` 配对与三方合并（`63.4s`）+ `7/7` 超大样本（`38.4s`）**；升级后 56.67 GiB 大样本库实测 `20/21`（13.27 GiB CSV 峰值 `27.7 MiB`、1.70 GiB 文本 `18.4 MiB`、4.20 GiB 4K MKV `14.9 MiB`、17.3 万文件目录 `4.00s`；发现 `324 MP` 超大图超时已排入 `v7.11.0`） | 全工作流有界流式验证就绪 |
| **热路径静态门禁** | `audit_perf_hotpaths.py --check-ledger PERF_UX_LEDGER.json` | 14/14 规则 `0` 违规 | **`14/14` 清零（69 → `0` 违规，1.7s）** | 接入 `lint_diff.ps1` 与 `pre_commit_hook.ps1` 永久锁死 |
| **配置与样式开销** | `settingsstore` 4,000 次读配置 / `CompareWindow` 单层 QSS | 磁盘打开 `0` 次 / 窗口 QSS 空串 | **`5 ms`（`directOpens=0`）** / `window.styleSheet().isEmpty()` | 消除高频 `QSettings` I/O 与双层 QSS 级联 |
| **二进制热路径** | `Chunks` 4 MiB 200 次随机读 / `16 MiB` 块撤销 / 4.7 MB 全差异单帧绘制 | `deviceOpens ≤ 1` / `undoCount == 1` / `< 2.0 ms/帧` | **`0 ms`（`deviceOpens=0`）** / **`1 ms`（`undoCount=1`）** / **`1.05 ms/帧`**（`QGlyphRun` 批绘） | 长驻只读句柄 + 256 KiB 页缓存 + 块级撤销 + `>4 MiB` 后台流式保存 |
| **图像热路径** | 4K 图像 `800%` 卷帘单帧绘制 / F7·F8 差异框叠加切换 | `< 4.0 ms/帧` / `< 5.0 ms/步` | **`0.509 ms/帧`** / **`0.165 ms/步`** | 单次解码 + DPR 离屏视口裁剪缓存 + 跳过隐藏页 |
| **概览条 DPR 缓存** | `DiffOverviewWidget` 20,000 差异单帧渲染 / 1.0→2.0 DPR | `< 2.0 ms/帧` / 像素尺寸精确匹配 | **`0.013 ms/帧`**（`32×800` @ DPR 2.0） | O(1) 离屏缓存 |
| **文本视口与滚动** | 10k 行 `ExtraSelections` / 1.6 MB `setPlainText` / 50k 行滚动单帧 | `< 500` / `== 1` / `< 3.0 ms/帧` | **`32`** / **`1`** / **`1.628 ms/帧`** | 后台预处理一次交付 + 视口切片高亮 |
| **表格/目录与节流** | 50k 表格 1,250 格 / 幂等排序 / 50k 目录 2,000 格 / 100k 进度紧循环 | `< 50 ms` / `< 5 ms` / `< 50 ms` / `≤ 10` | **`0.228 ms`** / **`0.0001 ms`** / **`1.463 ms`** / **`emitted=1`** | 无正则对齐 + 全视图虚拟化 + 33ms 进度节流 |

## v7.9.0 收官实测快照（2026-12-25，`feat/v7.9.0`）

- 纯 Qt Widgets 架构（卸载全部 QML/QtQuick/D3D 依赖）：`Compare.exe` **`12.593 MiB`** / `Compare/` **`44.44 MiB`（`-65.1%`）** / `Setup_x64.exe` **`15.69 MiB`（`-69.7%`）**；Qt `3,453` / `REQUIRE` `2,732`；70/70 CTest + `auditWidgetTree()` 0 违规。

## v7.8.0 文件夹引擎与大样本实测快照（2026-12-25，`feat/v7.8.0`）

| 指标项 | v7.7.1 基线 | v7.8.0 实测 | 结论 |
| --- | --- | --- | --- |
| 50,000 小文件/侧快速扫描 | `3.455 s`（`PeakPriv=54.13 MiB`） | **`0.317 s`（`157,744 files/s`, `PeakPriv=25.93 MiB`）** | **10.9× 提速**，峰值内存 **-52%** |
| 50,000 小文件/侧精确内容扫描 | `7.330 s`（`PeakPriv=65.82 MiB`） | **`5.845 s`（`8,555 files/s`, `PeakPriv=37.24 MiB`）** | **1.25× 提速**，峰值内存 **-43%** |
| 50,000 文件中途取消 / 500,000 文件快速扫描 | 取消 `32 ms` / `>30 s` | 取消 **`4 ms`** / 50 万文件 **`1.546 s`（`PeakPriv=287.85 MiB`）** | 50 万级目录亚两秒 |
