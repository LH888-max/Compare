# v7.10.0 L2 里程碑发布验收清单

- [x] 前置独立对抗审查闭环：完成两轮独立对抗审查（首轮 3 P0 + 3 P1 修复于 `4b5aaa5`；二轮 1 P0 + 3 P1 修复于 `333f8b6`），核验 `v7.9.1..HEAD` 全部 5 批迭代目标真实落地、受 SHA-256 保护门禁文件 0 改动、最终 0 P0 / 0 P1
- [x] 热路径静态门禁与性能/交互自动化基线：`audit_perf_hotpaths.py` 14/14 规则 `69 → 0` 违规清零；`test_perf_budgets` & `test_ux_contracts` 全部硬红线实测达标（Hex 4.7 MB `1.05 ms/帧`、4K 图像 `0.509 ms/帧`、概览条 `0.013 ms/帧`、50k 文本 `1.628 ms/帧`、50k 表格 `0.228 ms`、50k 目录 `1.463 ms`）
- [x] 全量离屏门禁与回滚必红：`gate.ps1 -Mode Full -OffscreenTests` 72/72 CTest、23/23 自检、26/26 棘轮/下限、`Prod_Headers_Registered=219/219` 0 告警通过；`gate.ps1 -Mode RevertCheck` 回滚必红验证通过
- [x] L2 清洁构建、实窗测试、安装审计与封包：`build_release.ps1`（`Toolchain → Configure → Build → Test → QmlLint → Install`）、`audit_install.ps1`、`package_release.ps1`（`Stage → Publish → FormalAudit`）全绿
- [x] 干净 `PATH` 实窗验收与真实样本全量回归：`verify_runtime.ps1`（`Cli` + 100%/150% DPI `Gui`）与 `test_real_samples.ps1 -Full -CleanPath` & `-Large` 全量零失败通过
