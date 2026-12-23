# v7.7.0 L2 发布验收清单

- [x] Batch 1 — 文本代码块移动检测 2.0：新增 `textmovedetect.{h,cpp}`（精确子块提取 + 相邻合并扩展 + 近似移动修改 Myers 对齐 + 紧凑 1..K 编号）、`DiffColorRole::Moved` 双主题 WCAG ≥ 4.5:1、配置/设置联动、双栏高亮与 `↕#N` 跳转及 HTML 报告 2.0
- [x] Batch 2 — 核心层真·手工强制行对齐 2.0：`ManualAlignment` 下沉 `textcomparer.{h,cpp}` 单一真源、核心 `compareSegmentRange()` 分段 Diff、移除旧 UI 伪补空行、手工对齐与实时编辑/Undo 共存自动平移锚点、修复占位行点击吸附
- [x] Batch 3 — 32 MiB 实时编辑增量局部 Diff 引擎：新增 `textincrementaldiff.{h,cpp}` 与 `test_textincrementaldiff`（120 步差异模糊测试 100% 等价 + 跨行词法回退 + 80,000 行局部编辑 7–10 ms）、保留 Qt Undo 栈与行内差异缓存、自动重比上限提至 32 MiB
- [x] Batch 4 — 三方合并块内智能消解：新增 `textmerger_resolve.{h,cpp}`（L1 `zdiff3` 锚点拆分 + L2 严格非重叠词元合并 + L3 可选空白让步）、`SectionSource::AutoMerged` / `autoMergedCount` / `resolutionNote`、CLI JSON 与输出窗格紫蓝归属条/汇总计数/一键回退
- [x] Batch 5a — 独立对抗审计清零：修复 3 P0 / 6 P1 / 6 P2 全部缺陷并固化回归单测，4 项 T1 核心 ASan 与 `lint_diff.ps1` 全绿
- [x] Batch 5b — 完整门禁、回滚必红与真实样本验收：`gate.ps1 -Mode Full -OffscreenTests`（`70/70` CTest、`4/4` QmlLint、`409` 文件 `<=1200`、`194/194` 头文件 `<=300`、`22/22` 棘轮 `0/0`、`19/19` 自检、`Tests_QtAssertion_Floor=3325>=2847`、`Tests_RequireAssertion_Floor=2412>=1674`）；双项 `RevertCheck`（`textmerger_resolve.cpp` / `textincrementaldiff.cpp` 必红 `8` / 恢复 `0`）；`_real_samples/` 全量（`27/27` 脏样本 + `58/58` 工作流对，`0` 失败）
- [x] L2 清洁发版流水线：清空 `_build`/`_install` 清洁构建（`HEADER_DEPENDENCIES_READY`）+ 实窗 `67/67` CTest（`93.17s`）+ `4/4` QmlLint + `audit_install.ps1`（`213` 文件、`128,046,988` 字节）+ Inno Setup 单文件封包（`Compare_v7.7.0_Setup_x64.exe`，`53,016,713` 字节）+ `FormalAudit`（`zipFiles=0`）+ clean-PATH CLI/GUI（100%/150% DPI）与全量真实样本（`27/27` 脏样本 + `58/58` 工作流对，`0` 失败）验证 + 清理临时目录与双远端推送
