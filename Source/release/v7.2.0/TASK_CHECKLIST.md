# v7.2.0 L2 发布验收清单

- [x] v7.2.0-1: 门禁全覆盖（`compare_app/`、`shell_ext/`、`guard_selftest/*.txt` SHA-256）、`ModernNavigation.qml` 拆分与 `qmllint`、`main.cpp` RAII 与 `settingsstore::open()`、核心层 MSVC `/W4` + `/we4062`/`/we4267`/`/we4834`
- [x] v7.2.0-2: 线程 `std::jthread` + `ScopedWinHandle`/`ScopedRegKey` 100% RAII、`AsyncTaskHost` `QPointer` 与 33ms 节流、原生 `MiniDump` 崩溃转储、T1 ASan 独立构建验证
- [x] v7.2.0-3: 4 个头文件实现迁入 `.cpp`、`IWorkflowPage` ISP 拆分、`CompareWindow` 彻底瘦身（`4,910 → 1,967`）
- [x] v7.2.0-4: `TextCompareDialog`（`8,447 → 1,480`）与 `TextMergeDialog`（`3,513 → 1,442`）彻底瘦身
- [x] v7.2.0-5: `FolderCompareDialog`（`5,304 → 1,451`）彻底瘦身
- [x] v7.2.0-6: `BinaryComparePage`（`4,168 → 1,392`）、`TableCompareDialog`（`3,439 → 1,176`）、`ImageCompareDialog`（`3,009 → 1,093`）彻底瘦身，11/11 嵌入式页统一继承 `QWidget`，全仓豁免表归零
- [x] v7.2.0-7: 测试反假绿加固（`expectZoomable` 契约、清零丢弃 `qWaitFor`、拆分 `test_textcomparedialog.cpp`、重命名 `test_textliveedit`、补齐 4 项独立 T1 单测）、脱自研代码 `<private/qzipreader_p.h>` 与 `QTextCodec` 收敛、`_real_samples/00_malformed_edge/` 16/16 零崩溃、空树清洁构建、`gate.ps1 -Mode Full`（62/62）+ `RevertCheck`、clean-PATH 12/12 真实样本 CLI 扫描、22/22 100%/150% DPI 实窗与 BC5 `/solo` 对照、Inno Setup 封包与 clean-PATH 验机
