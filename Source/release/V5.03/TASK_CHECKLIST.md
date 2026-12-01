# Compare V5.3 里程碑验收清单

构建号 `20261201_222000`。上一正式版为 `V5.02_20261201_171500`。本版完成 **F1a 文本比较与合并高频能力里程碑**（剪贴板比较、四大对齐算法、精细规则与不重要差异蓝色着色过滤、三方文本合并手工对齐）并将单文件安装包补齐为 100% 全量简体中文向导。

## F1a 核心交付范围

| 批次 | 交付内容 | 验收证据 |
| --- | --- | --- |
| F1a-1 剪贴板比较 | 现代主页快捷按钮与 `会话 > 新建会话 > 剪贴板比较 (Ctrl+Shift+C)`；文本页 `粘贴剪贴板到左侧/右侧` 与 `与剪贴板比较`；支持文件+剪贴板混比、交换、规则实时重比与原子另存（`saveTextDocumentAs`）。 | `test_textcomparedialog` + `test_comparewindow_ui::clipboardCompare`（100%/150% 实窗）+ QML lint 全通过。 |
| F1a-2 文本三大对齐算法 | 实现 **Standard（含差异块内接近匹配）/ Myers O(ND)（线性空间中蛇分治）/ Patience Diff（唯一锚点 LIS）/ 不对齐** 四模式 + 歪斜容差（默认 2000 行）+ 绝不对齐差异行 + > 64 MiB 自动流式回退；接入规则面板、工作区/会话持久化、CSV 报告与 CLI。 | `test_textcomparer`（60 行插入重同步、函数重排、接近匹配、绝不对齐与越界校验）+ 全量 CTest 47/47 与 150% 实窗全通过。 |
| F1a-3 精细规则与不重要差异 | 拆分行首/行中/行尾空白、比较换行符、忽略常见语言注释（保留字符串字面量与 C 预处理器指令）、孤立行重要、自定义多条不重要正则（含中文语法校验）；启用工具栏 `次要` 一键开关与浅/深主题 Fluent 蓝色次要差异高亮（正文 + 沟槽 + 差异表）。 | `test_textcomparer` + `test_textcomparedialog` + 全量 CTest 47/47 与 150% 实窗全通过。 |
| F1a-4 三方合并手工对齐 | `TextMergeOptions` 新增 `MergeAnchor` 与 `ignoreComments`；`TextMergeDialog` 新增左右到基准锚定/撤销/清空菜单动作、青色锚点高亮与交叉/越界中文拦截，紧凑窗（760×520）保持正文 ≥ 75% 高度。 | `test_textmerger` + 100%/150% `test_textmergedialog` + 150% `UiTest`（`mergeShell`/`mergeLifecycle`/`mergeDirtyGuard`）全通过。 |
| 全量简体中文安装包 | 新增 `Source/installer/ChineseSimplified.isl`（UTF-8 with BOM，全量 400+ 项简体中文，含安装模式选择弹窗、准备安装汇总、解压进度与卸载向导，采用 `Microsoft YaHei UI`）。 | Inno Setup 6.7.3 零警告编译通过，E2E 闭环实测通过。 |

## 构建与本机 L2 门禁

| 门禁 | 实际结果 |
| --- | --- |
| 工具链检查（`Toolchain`） | `RESULT=TOOLCHAIN_READY`，pwsh 7.6.4、MSVC 19.44.35228.0、Qt 6.8.3、CMake 4.3.1、Ninja 1.12.1、Inno Setup 6.7.3，17 个活动 PowerShell 7 脚本通过审计。 |
| 清理后空树配置与全量 Release 构建 | 清理 `_build`/`_install` 后 `Configure`（5.1s）与 `Build`（321/321）均退出 0，`RESULT=HEADER_DEPENDENCIES_READY`、`RESULT=BUILD_READY`。 |
| 完整 CTest | 47/47 全部通过，0 失败，耗时 111.18 秒（`RESULT=TEST_READY`）。 |
| QML lint | `RESULT=QMLLINT_READY`，退出码 0。 |
| 安装与依赖审计 | `Install` 退出 0，`audit_install.ps1` 审计 **210 文件 / 121,484,626 字节**；21 个直接依赖中 18 个随包部署（含 `Qt6Svg.dll` 与 `Qt6Core.dll`），`Qt6Core.dll` SHA-256 与 Qt 官方原件一致，`references=excluded`。 |
| Windows 100% / 150% 实窗全量回归 | 串行独立进程执行：`UiTest`（`test_comparewindow_ui.exe`）100% 与 150% 各 54/54 通过、0 失败 0 跳过、stderr 空；`WidgetTest`（`test_responsivecommands.exe`）100% 与 150% 均退出 0、stderr 空；`test_textmergedialog.exe` 100%/150% 均退出 0、stderr 空。 |
| Windows 200% 宿主限制 | 本机物理工作区 2560×1368（nativeDpi=144），200% 逻辑工作区放不下标准大窗与全套主窗用例，记为宿主限制。 |
| 简体中文安装包 E2E 闭环验证 | 实测 `Compare_V5.3_Setup_x64.exe`（50,969,917 字节）Per-User 静默安装到隔离临时目录 → 安装后 `Compare.exe` SHA-256 与构建树完全一致 → `manage_explorer_integration.ps1 -Action Audit` 通过 → `.bfcsession` 关联校验通过 → clean-PATH CLI 与 100% GUI 实跑通过 → `unins000.exe` 静默卸载后临时目录及全部 5 项 HKCU 注册表键自动清除（`RESULT=INSTALLER_E2E_VERIFIED`）。 |
| 封包与正式目录审计 | `Stage → Publish → FormalAudit` 分别退出 0，零 ZIP；`INSTALLER_SHA256.txt`、`RUNTIME_MANIFEST.txt` 与 `SOURCE_MANIFEST.txt` 逐文件校验通过。 |
| 最终目录 clean-PATH 验证 | 仅在 `Final_Releases/V5.03_20261201_222000/Compare` 执行 clean-PATH CLI 与 100%/150% GUI 验证，均通过并确认 `Compare.exe` SHA-256 与构建/安装一致。 |
