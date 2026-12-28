# v8.0.0 L2 里程碑发布验收清单

- [x] 前置双路独立对抗审查闭环：独立对 `main..HEAD` Core 与 UI/Shell 全量改动执行对抗审查，彻底修复 5 项 P0（含自赋值 UAF 与跨线程锁）与 10 项 P1 并补齐回归测试（commits `49b2d64` / `e691ed2`），双路复审结论 **GO（0 P0 / 0 P1，目标 100% 闭环）**
- [x] 静态门禁、热路径与重构总账：`lint_diff.ps1`、`check_refactor_ledger.ps1 -Mode All`（21/21 清零）、`audit_perf_hotpaths.py`（14/14 规则 0 违规）全绿；569 个 `.cpp` 与 249 个 `.h` 实现 `OVER_900_CPP = 0`、`OVER_300_H = 0`，0 裸 `delete`
- [x] 全量门禁、回滚必红与 T1 ASan：`gate.ps1 -Mode Full -OffscreenTests`（74/74 CTest、23/23 自检、26/26 棘轮/下限、Qt 断言 4,055 / `REQUIRE` 2,844）、`gate.ps1 -Mode RevertCheck`（回滚必红 `exit=8` / 恢复 `exit=0`）与 T1 MSVC ASan（44/44、0 警告 0 ASan 错）全绿
- [x] 魔鬼边界与语料压测：真实 Win32 窗口 52 轮大标签开合零泄漏（GDI `23→23`、USER `47→48`、OS 句柄 `833→834`、存活堆 `13.27→13.67 MiB`、Widget `125→125`）、并发竞态零残文件与 `run_corpus_stress.ps1` 真实语料压测零崩溃零挂死
- [x] L2 清洁构建、安装审计、封包、CleanPath 实窗、真实样本全量/大样本与 52/52 DPI 实窗交付：按 `TOOLS_GUIDE.md §5.1` 逐阶段在独立 `pwsh` 进程完整通过
