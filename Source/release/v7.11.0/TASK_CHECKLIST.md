# v7.11.0 L2 里程碑发布验收清单

- [x] 前置独立对抗审查闭环：独立对照 `v7.10.0..HEAD` 全部 Batch 1–4 迭代目标执行对抗审查，修复 7 项 P1 缺陷与 EXIF+324 MP 混比问题（commit `101f374`），复审结论 **GO（0 P0 / 0 P1，目标 100% 闭环）**
- [x] 静态门禁、热路径与重构总账：`lint_diff.ps1`、`check_refactor_ledger.ps1 -Mode All`（21/21 清零）、`audit_perf_hotpaths.py`（14/14 规则 0 违规）全绿；509 个 `.cpp` 与 232 个 `.h` 全部严守行数红线，0 裸 `delete`
- [x] 全量门禁、回滚必红与 T1 ASan：`gate.ps1 -Mode Full -OffscreenTests`（72/72 CTest、23/23 自检、26/26 棘轮/下限、`--no-tests=error` 生效）、`gate.ps1 -Mode RevertCheck`（回滚必红 `exit=8` / 恢复 `exit=0`）与 T1 MSVC ASan（43/43、0 警告 0 ASan 错）全绿
- [x] 全真实样本与 100%/150% DPI 实窗巡检：`test_real_samples.ps1 -Full`（`2,197/2,197` 畸形 + `68/68` 工作流对）、`test_real_samples.ps1 -Large`（`21/21` GB 级大样本含 324 MP 天文图与 173k Linux 树）、`test_dpi_real_samples.ps1 -Full`（`52/52` 浅/深 × 100%/150% DPI 实窗）全绿
- [x] L2 清洁构建、安装审计、封包与 CleanPath 实窗交付：按 `TOOLS_GUIDE.md §5.1` 执行独立进程清洁构建/测试/安装、`audit_install.ps1`、`package_release.ps1`（`Stage → Publish → FormalAudit`）、`verify_runtime.ps1`（干净 PATH `Cli` + 100%/150% `Gui`）及 `test_real_samples.ps1 -Full -CleanPath` 验收交付
