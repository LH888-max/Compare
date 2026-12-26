# Compare 对比大师 — 本机性能基线（实测归档）

- **工具**：`Source/performance_benchmark/`（`CompareLargeFileValidation`）
- **原则**：禁止用稀疏文件或小文件推算 100/300 GB 结论；每次大阶段架构或核心引擎改动后重跑本机 4 GB 非稀疏文件与 5 万小文件/侧基线防退化。

## v7.10.0 性能、低开销与全交互深度优化实测快照（2026-12-26，`v7.10.0` L2 收官）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· `pwsh -NoProfile -File Source/tools/run_perf_budgets.ps1` & L2 清洁构建封包

| 维度 | 指标项 | 硬预算红线 | v7.10.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积（L2 正式包）** | `Compare.exe` / `Compare/` / `Setup_x64.exe` | 保持纯 Qt Widgets 极致轻量 | **`12.816 MiB`（`13,438,976` B）** / **`44.66 MiB`（`46,834,464` B，104 文件）** / **`15.75 MiB`（`16,515,970` B）** | 仅增 `Compare.exe` `+229 KB`、安装包 `+58 KB`（含 `HexViewPainter` 与全套低开销架构） |
| **断言与门禁** | CTest / 守卫 / 回滚必红 / 干净 `PATH` 实窗 | 0 告警、0 违规、全绿 | Qt **`3,687`** / `REQUIRE` **`2,734`**；`72/72` 离屏 + `69/69` 实窗 CTest + `23/23` 自检 + `26/26` 棘轮 + `RevertCheck` + `verify_runtime`（CLI + 100%/150% DPI） | 新增 `test_perf_budgets` & `test_ux_contracts` 永久门禁 |
| **真实样本全量** | `test_real_samples.ps1 -Full -CleanPath` & `-Large` | 零崩溃、零失败 | **`1,518/1,518` 畸形（fallback=820, err=21, html5=17）+ `66/66` 配对与三方合并（`63.4s`）+ `7/7` 超大样本（`38.4s`）**（`failures=0`） | 干净 `PATH` 与超大有界流式全绿 |
| **热路径静态门禁** | `audit_perf_hotpaths.py --check-ledger PERF_UX_LEDGER.json` | 14/14 规则 `0` 违规 | **`14/14` 清零（69 → `0` 违规，1.7s）** | 接入 `lint_diff.ps1` 与 `pre_commit_hook.ps1` 永久锁死 |
| **配置与样式开销** | `settingsstore` 4,000 次读配置 / `CompareWindow` 单层 QSS | 磁盘打开 `0` 次 / 窗口 QSS 空串 | **`5 ms`（`directOpens=0`）** / `window.styleSheet().isEmpty()` | 消除高频 `QSettings` I/O 与双层 QSS 级联 |
| **二进制热路径** | `Chunks` 4 MiB 文件 200 次随机读 / `1 MiB` & `16 MiB` 块覆盖撤销 / 4.7 MB 全差异单帧绘制 & 关标签句柄释放 | `deviceOpens ≤ 1` / `undoCount == 1` / `< 2.0 ms/帧`（测试红线 `< 5 ms/帧`） | **`0 ms`（`deviceOpens=0`）** / **`1 ms`（`undoCount=1`）** / **`1.05 ms/帧`**（`QGlyphRun` 批绘离屏全视口） | 持续只读句柄 + 256 KiB 页缓存 + 块级撤销 + `HexViewPainter` `QGlyphRun` 批绘 + `>4 MiB` 后台原子流式保存 |
| **图像热路径** | 4K 图像 `800%` 卷帘单帧绘制 / F7·F8 差异框叠加切换 | `< 4.0 ms/帧` / `< 5.0 ms/步` | **`0.509 ms/帧`** / **`0.165 ms/步`** | 单次解码 + DPR 感知离屏缓存 + 视口裁剪绘制 + 隐藏并排页跳过渲染 |
| **概览条 DPR 缓存** | `DiffOverviewWidget` 20,000 差异单帧渲染 / 1.0→2.0 DPR 切换 | `< 2.0 ms/帧` / 像素尺寸精确匹配 | **`0.013 ms/帧`**（`32×800` @ DPR 2.0） | O(1) 离屏缓存，较 `< 0.5 ms` 目标快 38× |
| **文本视口切片与滚动** | 10k 行 `ExtraSelections` / 1.6 MB 加载 `setPlainText` 次数 / 50k 行高差异滚动单帧 | `< 500` / `== 1` / `< 3.0 ms/帧` | **`32`** / **`1`** / **`1.628 ms/帧`** | 后台预处理与对齐文本一次交付、视口切片高亮与软换行惰性排版 |
| **表格与目录模型** | 50k 行 `TableGridModel` 1,250 格 / `TableResultModel` 幂等排序 ×2 / 50k `FolderResultModel` 2,000 格 | `< 50 ms` / `< 5 ms` / `< 50 ms` | **`0.228 ms`** / **`0.0001 ms`** / **`1.463 ms`** | 无正则扫描对齐、单次背景绘制、全视图虚拟化（0 `QTableWidget`/`QTreeWidget`） |
| **后台事件节流** | `AsyncTaskHost::shouldEmitProgress` 100,000 次紧循环 | `≤ 10` 次放行且终态必达 | **`emitted = 1`** + 终态必达 | 33ms 节流彻底杜绝 100k 跨线程事件队列风暴 |

## v7.9.0 收官实测快照（2026-12-25，`feat/v7.9.0`）

- **测试环境**：Windows 11 x86_64 · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）· 纯 Qt Widgets 架构（零 QML/QtQuick/D3D 依赖）

| 维度 | 指标项 | v7.8.0 基线 | v7.9.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积（L2 正式包）** | `Compare.exe` / `Compare/` / `Setup_x64.exe` | `12.656 MiB`（`13,271,040` B） / `127.28 MiB`（228 文件） / `51.84 MiB`（`54,362,077` B） | **`12.593 MiB`（`13,204,992` B）** / **`44.44 MiB`（`46,600,478` B，104 文件）** / **`15.69 MiB`（`16,456,181` B）** | 便携包 **`-65.1%`**、安装包 **`-69.7%`**、`Compare.exe` 净减 `66 KB` |
| **断言与门禁** | CTest / 守卫 / 重构总账 / 全可点击表面 | Qt `3,377` / `REQUIRE` `2,693`；70/70 CTest + 21/21 总账 | Qt **`3,453`** / `REQUIRE` **`2,732`**；70/70 离屏+实窗 CTest + 23/23 自检 + 26/26 棘轮与下限 + 21/21 总账 + `auditWidgetTree()` 0 违规 | 断言持续抬升、0 告警、全表面 0 P0/0 P1 |
| **真实样本全量** | `test_real_samples.ps1 -Full -CleanPath` & `-Large` | `1,518` 畸形 + `66` 配对 + `7` 大样本 | **`1,518/1,518` 畸形（fallback=820, err=21, html5=17）+ `66/66` 配对与三方合并 + `7/7` 大样本**（`failures=0`） | 干净 `PATH` 与超大有界流式全绿 |

## v7.8.0 收官实测快照（2026-12-25，`feat/v7.8.0`）

- **测试环境**：Windows 11 Version 26H2 x86_64 · 18 逻辑核 · 31.6 GiB 物理内存 · D 盘本地 SSD · Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja）

| 维度 | 指标项 | v7.7.1 基线 | v7.8.0 实测 | 结论 |
| --- | --- | --- | --- | --- |
| **文件夹快速扫描** | 50,000 小文件/侧（`folder_quick`） | `3.455 s`（`14,473 files/s`），`PeakPriv=54.13 MiB` | **`0.317 s`（`157,744 files/s`）**，`PeakPriv=25.93 MiB` / `PeakWS=31.63 MiB` | **10.9× 提速**，峰值内存 **-52%** |
| **文件夹精确内容扫描** | 50,000 小文件/侧（`folder_exact`） | `7.330 s`（`6,822 files/s`），`PeakPriv=65.82 MiB` | **`5.845 s`（`8,555 files/s`）**，`PeakPriv=37.24 MiB` / `PeakWS=44.28 MiB` | **1.25× 提速**，峰值内存 **-43%** |
| **文件夹中途取消** | 50,000 小文件/侧（`folder_cancel`） | 取消延迟 `32 ms`（总耗时 `3.735 s`） | 取消延迟 **`4 ms`**（总耗时 `0.479 s`），`PeakPriv=28.82 MiB` | 毫秒级响应 |
| **超大文件夹压测** | 500,000 小文件/侧（`folder_quick`，Track A 专项） | 未达标（>30s） | **`1.546 s`**，`PeakPriv=287.85 MiB` | 50 万级目录亚两秒完成 |
| **体积（L2 正式包）** | `Compare.exe` / `Compare/` / `Setup_x64.exe` | `12.231 MiB` / `87.00 MiB` / `50.56 MiB` | **`12.656 MiB`（`13,271,040` B）** / `127.28 MiB`（228 文件、19 份许可） / `51.84 MiB`（`54,362,077` B） | `Compare.exe` 仅增重 `+0.425 MiB`（含静态 `libxls`） |
| **断言与门禁** | CTest / ASan / 守卫 / 重构总账 | Qt `3,367` / `REQUIRE` `2,444`；70/70 CTest + 43/43 ASan | Qt **`3,377`** / `REQUIRE` **`2,693`**；70/70 CTest + 43/43 T1 ASan + 4/4 QmlLint + 21/21 总账 | 断言大幅抬升、0 告警、0 ASan 越界 |
| **真实样本全量** | `test_real_samples.ps1 -Full -Large` + v7.8.0 专项 66 例 | `1,511` 畸形 + `66` 配对 + `7` 大样本 | **`1,518/1,518` 畸形（fallback=820, err=21, html5=17）+ `66/66` 配对与三方合并 + `7/7` 大样本 + `66/66` v7.8.0 专项（`.xls`/`.pptx`/`.odt`/`.rtf`/PDF/加密 ZIP）** | `failures=0`，全项 `PeakWs ≤ 148 MiB` |
| **真实大样本（二进制 & 归档）** | 5.91 GiB Ubuntu ISO / 3.71 GiB Debian ISO / 141 MiB Linux tar.xz / 135 MiB LLVM tar.xz | `PeakWs ≤ 147 MiB` | Ubuntu ISO `PeakWs=146.08 MiB` / Debian ISO `PeakWs=146.07 MiB` / Linux tar.xz `69.50 MiB` / LLVM tar.xz `121.80 MiB` | O(1) 恒定有界内存（预算 `≤ 512 MiB`） |

## v7.7.1 P4 收官实测快照（2026-12-25，`refactor/v7.7.1-architecture`）

- **构建配置**：Release（VS2022 `v143` x64 / MSVC `19.44` / Qt `6.8.3` / Ninja） · 洁净部署包 `_build/p4-install/`（0 预编译三方 DLL，18 份 `licenses/` 文件）

| 维度 | 指标项 | P0 基线 | P4 收官实测 | 结论 |
| --- | --- | --- | --- | --- |
| **体积** | `Compare.exe`（Release） | `9,201,152` B（`8.775 MiB`） | `12,825,600` B（`12.231 MiB`） | **`+3.46 MiB`**（远低于 `≤ 8 MiB` 预算） |
| **体积** | 完整运行包目录（`Compare/`） | `128,046,988` B（`122.12 MiB`） | `91,230,527` B（`87.00 MiB`） | **`-35.12 MiB`**（零多余 `lib/`/`include/` 与三方 DLL） |
| **断言与门禁** | CTest 静态断言 / 门禁套件 | Qt `3,325` / `REQUIRE` `2,412` | Qt `3,367` / `REQUIRE` `2,444`；70/70 CTest + 43/43 T1 ASan | 全部抬升且 0 告警、0 ASan 越界/泄漏 |
| **重构总账** | `check_refactor_ledger.ps1 -Mode All` | `0/21` CLEARED | **`21/21`（100% CLEARED, failures=0）** | 全部清零并同步接入 CI `-Mode All` |
| **真实样本全量** | `test_real_samples.ps1 -Full -CleanPath` | `27` 畸形 + `58` 配对 | **`1,511/1,511` 畸形（结构化解析回退 `820` + 严格报错拒绝 `17` + `lexbor` HTML5 `17`）+ `66/66` 配对与三方合并**（`90.7s`，`failures=0`） | 官方 4 大畸形集经 CLI 与 T1 ASan 双链路实测零崩溃；覆盖 `03_text_merge`（7 组）与 `05_folder_merge` |
| **真实大样本（二进制 5.91 GiB）** | `--binary-compare` `ubuntu-24.04.2-desktop-amd64.iso`（`6,049.37 MiB`） | — | `5.55 s`（`1,090 MiB/s`），`PeakWs=146.11 MiB` / `PeakPriv=132.28 MiB` | O(1) 恒定有界内存（断言 `≤ 512 MiB`） |
| **真实大样本（二进制 3.71 GiB）** | `--binary-compare` `debian-12.9.0-amd64-DVD-1.iso`（`3,796.84 MiB`） | — | `3.32 s`（`1,143 MiB/s`），`PeakWs=146.06 MiB` / `PeakPriv=132.23 MiB` | O(1) 恒定有界内存（断言 `≤ 512 MiB`） |
| **真实大样本（二进制跨文件 9.62 GiB）** | `--binary-compare` `ubuntu.iso` vs `debian.iso` + `enwiki.bz2`（288 MiB） | — | 跨 ISO `139 ms`（exit `1`，`PeakWs=147.09 MiB`）；`enwiki.bz2` 原始字节流 `288 ms`（`PeakWs=146.05 MiB`） | 跨大文件快速判异且恒定有界内存 |
| **真实大样本（真归档解压对比）** | `--archive-compare` `linux-6.12.6.tar.xz`（141 MiB）/ `llvm-19.1.7.tar.xz`（135 MiB）/ `sqlite.zip`（2.7 MiB） | — | `13.62 s`（`PeakWs=70.10 MiB`） / `13.72 s`（`PeakWs=106.61 MiB`） / `37 ms` | 静态 `libarchive+liblzma` 全量解压校验 CRC + CLI 有界保留，`7/7` 全绿（`36.8s`，全项 `PeakWs ≤ 512 MiB`） |
| **换机模拟** | 最小系统 `PATH` + 零硬编码环境变量 | `RESULT=READY` | `verify_toolchain.ps1` `RESULT=READY`（exit `0`） | 换机即用、零系统 `tar.exe`/`winsqlite3` |

## v7.7.1 P0 重构基线快照（2026-12-25，`refactor/v7.7.1-architecture`）

- **对比基线版本**：`v7.7.0`（`v7.7.0_20261223_194500`） · Qt `6.8.3`（CMake 范围已升至 `6.8...<7.0`） · MSVC `19.44` x64

| 维度 | 指标项 | P0 基线实测值 | 后续阶段门禁要求 |
| --- | --- | --- | --- |
| **体积基线** | `Compare.exe`（Release） | `9,201,152` bytes（`8.775 MiB`） | P1 接入 9 个静态开源库后增重 `≤ 8 MiB` |
| **体积基线** | 完整运行包目录（`Compare/`） | `128,046,988` bytes（`122.12 MiB`） | 仅允许合理静态库增量，零多余 DLL |
| **体积基线** | 单文件安装程序（`Setup_x64.exe`） | `53,016,713` bytes（`50.56 MiB`） | 同步发布校验 |
| **断言基线** | CTest 静态断言总数（`legacy_guards`） | Qt 断言 `3,325`（下限 `2,847`） / `REQUIRE` `2,412`（下限 `1,674`） | 绝不退化，P1–P4 持续抬升 |
| **真实样本** | 官方畸形测试集（`_real_samples/00_malformed_edge/`） | 原有 `27` + 官方 4 套件 `1,477`（`JSONTestSuite` 318 / `toml-test` 785 / `yaml-test-suite` 351 / `html5lib-tests` 23）= **`1,504`** | 零崩溃、零超时（exit `0..2`） |
| **真实样本** | `test_real_samples.ps1 -Quick -CleanPath`（严格退出码） | `5.78 s`（`malformed=70/70`, `workflowPairs=9/9`, `failures=0`） | 合法配对严格 `0/1`，不跳过 `>=25MB` 大文件 |
| **重构总账** | `Source/cmake/inventory/REFACTOR_LEDGER.json` | 21 项全部实测锁定（`cleared=0/21`, `failures=0`） | P4 收官 `21/21` 全清零 |
| **换机模拟** | 洁净 `PATH`（清空 Qt/CMake/Ninja/VS 环境变量） | `verify_toolchain.ps1` `RESULT=READY`（exit `0`） | 全链路零盘符/版本/IDE 硬编码 |

## v7.7.0 算法专项实测基线（2026-12-23，`feat/v7.7.0`）

- **测试环境**：Windows 11 Version 26H2 x86_64 · 18 逻辑核 · 31.6 GiB 物理内存 · D 盘本地 SSD

| 场景 | 样本规格 | 实测耗时 / 结果 | 正确性验证 |
| --- | --- | --- | --- |
| 大文件实时编辑增量局部 Diff（`IncrementalDiffSession`） | 80,000 行/侧（~5 MiB/侧，总计 ~10 MiB）单行插入/修改/删除 | **`7–10 ms`**（32 MiB 内自动实时重比） | 120 步随机差异模糊测试与全量 `compareTextContents` 100% 等价 |
| 三方合并块内智能消解（CLI `--text-merge` 真实仓库样本） | `_real_samples/03_text_merge/` 5 组多语言三方样本（Python/QML/CMake/TypeScript/C++） | `flask` `clean(0)` / `qml` `clean(0)` / `cmake` `14` 冲突 / `vue` `27` 冲突 / `dense` `90` 冲突 | 零引号/注释/行尾误合并（ASan + `test_textmerger` 全绿） |
| 全量真实复杂样本回归（`test_real_samples.ps1 -Full`） | 27 畸形脏样本 + 58 组跨工作流样本 | `8.70 s`（`malformed=27/27`, `workflowPairs=58/58`, `failures=0`） | 零崩溃、零断言失败 |

## v6.9.0 实测基线（2026-12-20，`feat/v6.9.0-3`）

- **测试环境**：Windows 11 Version 26H2 x86_64 · 18 逻辑核 · 31.6 GiB 物理内存 · D 盘本地 SSD

| 场景 | 样本规格 | 实测耗时 / 吞吐 | 峰值内存（Private Bytes） | 取消延迟 |
| --- | --- | --- | --- | --- |
| 二进制流式相同对比（128 MiB 缓冲） | 4 GB 非稀疏文件 | `5.90 s`（`694.7 MiB/s`） | `258.4 MiB`（恒定有界） | `43 ms` |
| 文件夹快速扫描（大小+时间，多线程） | 50,000 小文件/侧 | `6.26 s`（`7,989.3 files/s`） | `69.5 MiB` | — |
| 文件夹精确内容扫描（多线程） | 50,000 小文件/侧 | `10.75 s`（`4,652.9 files/s`） | `72.6 MiB` | `41 ms` |
| 超大 CSV 流式对比（Fast-Path 块扫描） | 双侧各 97.17 MiB / 500,000 行 × 10 列 | `4.68 s`（`41.5 MiB/s` / `106,837 rows/s`） | 有界流式（4 MiB 读缓冲） | — |

## v6.5.0 实测基线（2026-12-16，`v6.5.0_20261216_110000`）

- **测试环境**：Windows 11 Version 26H2 x86_64 · 18 逻辑核 · 31.6 GiB 物理内存 · D 盘本地 SSD

| 场景 | 样本规格 | 实测耗时 / 吞吐 | 峰值内存（Private Bytes） | 取消延迟 |
| --- | --- | --- | --- | --- |
| 二进制流式相同对比（128 MiB 缓冲） | 4 GB 非稀疏文件 | `4.51 s`（`907.8 MiB/s`） | `258.4 MiB`（恒定有界） | `24 ms` |
| 文件夹快速扫描（大小+时间，多线程） | 50,000 小文件/侧 | `7.21 s`（`6,934.5 files/s`） | `50.6 MiB` | — |
| 文件夹精确内容扫描（多线程） | 50,000 小文件/侧 | `10.76 s`（`4,648.2 files/s`） | `55.2 MiB` | `18 ms` |

## v6.3.0 实测基线（2026-12-13，`v6.3.0_20261213_160500`）

- **测试环境**：Windows 11 Version 26H2 x86_64 · 18 逻辑核 · 31.6 GiB 物理内存 · D 盘本地 SSD

| 场景 | 样本规格 | 实测耗时 / 吞吐 | 峰值内存（Private Bytes） | 取消延迟 |
| --- | --- | --- | --- | --- |
| 二进制流式相同对比（128 MiB 缓冲） | 4 GB 非稀疏文件 | `4.83 s`（`847.3 MiB/s`） | `258.4 MiB`（恒定有界） | `27 ms` |
| 文件夹快速扫描（大小+时间） | 50,000 小文件/侧 | `5.01 s`（`9,973.1 files/s`） | `37.4 MiB` | — |
| 文件夹精确内容扫描 | 50,000 小文件/侧 | `12.12 s`（`4,125.5 files/s`） | `45.9 MiB` | `8 ms` |

## v6.2.0 实测基线（2026-12-11，`v6.2.0_20261211_110000`）

- **测试环境**：Windows 11 Version 26H2 x86_64 · 18 逻辑核 · 31.6 GiB 物理内存 · D 盘本地 SSD

| 场景 | 样本规格 | 实测耗时 / 吞吐 | 峰值内存（Private Bytes） | 取消延迟 |
| --- | --- | --- | --- | --- |
| 二进制流式相同对比（128 MiB 缓冲） | 4 GB 非稀疏文件 | `4.17 s`（`981.8 MiB/s`） | `258.4 MiB`（恒定有界） | `21 ms` |
| 文件夹快速扫描（大小+时间） | 50,000 小文件/侧 | `4.56 s`（`10,973.2 files/s`） | `35.9 MiB` | — |
| 文件夹精确内容扫描 | 50,000 小文件/侧 | `11.17 s`（`4,475.1 files/s`） | `42.2 MiB` | `10 ms` |

## v6.0.0 实测基线（2026-12-07）

- **测试环境**：Windows 11 Version 26H2 x86_64 · 18 逻辑核 · 31.6 GiB 物理内存 · D 盘本地 SSD

| 场景 | 样本规格 | 实测耗时 / 吞吐 | 峰值内存（Private Bytes） | 取消延迟 |
| --- | --- | --- | --- | --- |
| 二进制流式相同对比（128 MiB 缓冲） | 4 GB 非稀疏文件 | `6.56 s`（`624.6 MiB/s`） | `258.4 MiB`（恒定有界） | `36 ms` |
| 文件夹快速扫描（大小+时间） | 50,000 小文件/侧 | `5.14 s`（`9,738.1 files/s`） | `40.2 MiB` | — |
| 文件夹精确内容扫描 | 50,000 小文件/侧 | `11.54 s`（`4,334.7 files/s`） | `41.6 MiB` | `9 ms` |

## 历史参考：V5.7 基线（2026-12-06，`V5.07_20261206_163500`）

| 场景 | 样本规格 | 实测耗时 / 吞吐 | 峰值内存（Private Bytes） | 取消延迟 |
| --- | --- | --- | --- | --- |
| 二进制流式相同对比 | 4 GB 非稀疏文件 | `3.58 s`（`1145.4 MiB/s`） | `130.1 MiB` | `4 ms` |
| 文件夹快速扫描（大小+时间） | 50,000 小文件/侧 | `15.22 s`（`3286.6 files/s`） | `45.6 MiB` | `11 ms` |
| 文件夹精确内容扫描 | 50,000 小文件/侧 | `23.31 s`（`2145.7 files/s`） | `44.0 MiB` | `11 ms` |
