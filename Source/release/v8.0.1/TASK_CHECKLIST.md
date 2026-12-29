# v8.0.1 L2 里程碑发布验收清单

- [x] 前置独立对抗审查闭环：独立对 `main..HEAD` 全量改动执行对抗审查，彻底修复 1 项 P0（`Compare.iss` `[Code]` 注释）与 4 项 P1（`gitConfigSnippet` `.gitconfig` 转义、`test_v801_ux_security` 实打实断言、右键脚本/二进制黑话、忙碌标签单文件 IPC/拖入）及 3 项 P2 并补齐回归测试（commit `f97cb1a`），复审结论 **GO（0 P0 / 0 P1，目标 100% 闭环）**
- [x] 静态门禁、热路径与重构总账：`lint_diff.ps1`、`check_refactor_ledger.ps1 -Mode All`（21/21 清零）、`audit_perf_hotpaths.py`（19/19 规则 0 违规）全绿；577 个 `.cpp` 与 253 个 `.h` 实现 `OVER_900_CPP = 0`、`OVER_300_H = 0`，0 裸 `delete`
- [x] 全量门禁与回滚必红：`gate.ps1 -Mode Full -OffscreenTests`（75/75 CTest、23/23 自检、26/26 棘轮/下限、Qt 断言 4,226 / `REQUIRE` 2,868）与 `gate.ps1 -Mode RevertCheck`（回滚 `externaltoolconfig.cpp` 必红 `exit=8` / 恢复 `exit=0`）全绿
- [x] L2 清洁构建、成品总安检、封包、CleanPath 实窗、真实样本全量/大样本与 100%/150% DPI 实窗矩阵：按 `TOOLS_GUIDE.md §5.1` 逐阶段在独立 `pwsh` 进程完整通过
