# Compare 对比大师 v7.2.0（构建号 `20261222_152000`）

> 里程碑主题：**架构健康、编译期防线与全仓“真·0 残留”彻底清零（冻结新功能 · 全仓 390 生产文件 `<= 1,200` 行 · 185 头文件 `<= 300` 行且全量登记 · 7 大历史类全部 `<= 2,500` 行 · 11/11 嵌入式工作流页 `QWidget` · 18/18 棘轮归零 · 0 自研代码 Qt 私有 ZIP 头 · 0 门禁豁免）**

## 核心更新

1. **门禁全覆盖、编译期防线与入口卫生（`v7.2.0-1`）**：
   - 将 `Source/compare_app/`（含 `.qml`）与 `Source/shell_ext/` 纳入行数上限与红线守卫，CI 增加 `guard_selftest/*.txt`（17/17）SHA-256 完整性校验；
   - 拆分 `ModernNavigation.qml` 为独立 QML 子组件（全量通过 `qmllint`）；修复 `main.cpp` 改走 `settingsstore::open()` 与 RAII 互斥锁句柄；
   - 核心 6 层库启用 MSVC `/W4` + `/we4062` / `/we4267` / `/we4834` 并清零阻断告警。
2. **并发/资源安全底座加固 + 崩溃现场捕获 + T1 ASan（`v7.2.0-2`）**：
   - `foldercomparer.cpp` / `foldercomparer_parallel.cpp` 裸 `std::thread` 全部升级 C++20 `std::jthread`；新增 `ScopedWinHandle` / `ScopedRegKey` 收口 OS 句柄；
   - `AsyncTaskHost` 加固 `QPointer<AsyncTaskHost>` 防销毁重入，并内建 33ms 进度上报节流；
   - 新增零依赖本地原生 `MiniDump` 崩溃转储模块（`crashdump.{h,cpp}`），完成 T1 核心层 MSVC ASan 独立构建与验证。
3. **头文件实现清零、拆胖接口与全 7 大历史大类彻底瘦身（`v7.2.0-3` ~ `v7.2.0-6`）**：
   - 将 4 个历史头文件实现（`executable`/`archive`/`registry`/`image`）全部拆为正规 `.h + .cpp`；拆分 `IWorkflowPage` 胖接口（抽离 `IFolderChildHost` / `IMergeWorkflowPage` / `IBinaryOffsetPage` / `IClipboardWorkflowPage`）；
   - 彻底重构 7 大历史类（总计 32,790 行 → 9,995 行，全部硬锁 `<= 2,500` 行，零 `friend class` 反向指针）：`CompareWindow`（1,967）、`TextCompareDialog`（1,480）、`FolderCompareDialog`（1,451）、`TextMergeDialog`（1,442）、`BinaryComparePage`（1,392）、`TableCompareDialog`（1,176）、`ImageCompareDialog`（1,093）；
   - 全 11 类嵌入式工作流页 100% 统一继承 `QWidget`（仅独立弹窗保留 `QDialog`）；`legacy_guards.cmake` 全部豁免表彻底归零（`0` 豁免、`18/18` 棘轮 `0/0`）。
4. **测试反假绿瘦身、脱 Qt 私有头、边界脏样本库与 L2 正式发布（`v7.2.0-7`）**：
   - 加固 `verifyWorkflowPageContract`：新增显式 `expectZoomable` 契约，非图像页缺失 `bfcZoomTarget` 直接失败（不再静默跳过）；清零测试中丢弃 `QTest::qWaitFor` 返回值写法；
   - 将 `test_textcomparedialog.cpp`（3,907 行）无损拆分为专题文件（`common`/`main`/`nav`/`editing`/`advanced`，每个 `<= 1,269` 行）；重命名历史残留 `test_texteditdialog` → `test_textliveedit`；
   - 新增 4 项独立 T1 单测：`test_atomicdocumentwriter`、`test_structured_diff`、`test_sqlite_table_adapter`、`test_document_extractor`（全量 `62/62` CTest，`Tests_RequireAssertion_Floor = 2346 >= 1674`）；
   - 用自研 ZIP 读取引擎（`archivecompare::detail::readZipEntries` + `readZipEntryData`）替换 `archivecomparer`/`archiveextract`/`document_extractor` 中的 `<private/qzipreader_p.h>`；新增 `textcodec::decodeGb18030Strict` 将 `QTextCodec` 完全收敛在 `textcodec.cpp` 内；
   - 建立 `_real_samples/00_malformed_edge/` 显式边界/畸形脏样本集（27 个样本覆盖 0 字节、截断 ZIP/TAR.GZ/DOCX/PDF/XLSX、损坏 SQLite、非法 UTF-8、坏 JSON/XML/PNG 及独占锁定文件），clean-PATH 实测 **16/16 零崩溃**并输出准确中文提示。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v7.2.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
