# Compare V5.4 里程碑验收清单

构建号 `20261203_142500`。上一正式版为 `V5.03_20261201_222000`。本版完成 **V5.4 实战可用性与历史 P0/P1 清剿里程碑**（XLSX/HTML/CSV 表格解锁、中文 Windows 多编码与 GBK ZIP 打通、智能按类型路由、隐藏文件/空目录、图像单次解码提速及 `.reg` 注释续行修复）。

## V5.4 核心交付范围

| 批次 | 交付内容 | 验收证据 |
| --- | --- | --- |
| V5.4-1 表格彻底可用 | XLSX 合并单元格双模式、公式缓存值/文本双模式、左右独立异名工作表、XLSX/HTML↔CSV 跨格式比较；HTML 多编码/多表/`rowspan`/`colspan`；CSV 引号后空白容错；表格 `仅差异`/`相同` 过滤视图与 HTML 差异报告。 | `test_xlsx_adapter`、`test_htmltableparser`、`test_tablecomparer`、`test_tablereport`、`test_tablecomparedialog`（100%/150% 实窗）、`test_responsivecommands`（100%/150% 实窗）及 `test_comparewindow_ui` 全通过。 |
| V5.4-2 中文编码打通 | 新增 `textcodec`（UTF-8 / UTF-8 BOM / UTF-16LE/BE / GB18030 自动探测与无损回写）并接入文本编辑/比较/合并、CSV/TSV、HTML；修复 ZIP 非 UTF-8 中文条目名解码。 | `test_texteditfile`、`test_textcomparer`、`test_textmerger`、`test_tablecomparer`、`test_archivecomparer`、100%/150% 实窗 `test_textcomparedialog` / `test_textmergedialog` / `inlineSave` 全通过。 |
| V5.4-3 智能路由与 P1 清扫 | Explorer 右键/CLI 双文件/文件夹双击共同文件统一按 `formatregistry` 扩展名路由；文件夹可选包含隐藏文件与空目录；图像 `<=64M` 像素单次解码；修复 `.reg` 注释末尾 `\` 吞行 Bug。 | `test_formatregistry`、`test_foldercomparer`、`test_imagecomparer`、`test_registrycomparer`、`test_comparewindow_ui` 及 100%/150% 实窗 `FolderDialog`/`ImageDialog`/`RegistryDialog`/`folderShell` 全通过。 |

## 构建与本机 L2 门禁

| 门禁 | 实际结果 |
| --- | --- |
| 工具链检查（`Toolchain`） | `RESULT=TOOLCHAIN_READY`，MSVC 19.44.35228.0、Qt 6.8.3、CMake 4.3.1、Ninja 1.12.1、Inno Setup 6.7.3，17 个活动 PowerShell 7 脚本通过审计。 |
| 清理后空树配置与全量 Release 构建 | 清理 `_build`/`_install` 后 `Configure`（4.7s）与 `Build`（322/322）均退出 0，`RESULT=HEADER_DEPENDENCIES_READY`、`RESULT=BUILD_READY`。 |
| 完整 CTest | 47/47 全部通过，0 失败，耗时 90.97 秒（`RESULT=TEST_READY`）。 |
| QML lint | `RESULT=QMLLINT_READY`，退出码 0。 |
| 安装与依赖审计 | `Install` 退出 0，`audit_install.ps1` 审计 **210 文件 / 121,554,770 字节**；21 个直接依赖中 18 个随包部署，`Qt6Core.dll` SHA-256 与 Qt 官方原件一致，`references=excluded`。 |
| Windows 100% / 150% 实窗全量回归 | 串行独立进程执行：`UiTest`（`test_comparewindow_ui.exe`）100% 与 150% 各 54/54 通过、0 失败 0 跳过、stderr 空；`WidgetTest`（`test_responsivecommands.exe`）100% 与 150% 均退出 0、stderr 空。 |
| Windows 200% 宿主限制 | 本机物理工作区 2560×1516（nativeDpi=168），200% 逻辑工作区放不下标准大窗与全套主窗用例，记为宿主限制。 |
| 简体中文安装包 E2E 闭环验证 | 实测 `Compare_V5.4_Setup_x64.exe` Per-User 静默安装到隔离临时目录 → 安装后 `Compare.exe` SHA-256 与构建树一致 → `manage_explorer_integration.ps1 -Action Audit` 与 `.bfcsession` 关联校验通过 → clean-PATH CLI 与 100% GUI 实跑通过 → `unins000.exe` 静默卸载清理完成（`RESULT=INSTALLER_E2E_VERIFIED`）。 |
| 封包与正式目录审计 | `Stage → Publish → FormalAudit` 分别退出 0，零 ZIP；`INSTALLER_SHA256.txt`、`RUNTIME_MANIFEST.txt` 与 `SOURCE_MANIFEST.txt` 逐文件校验通过。 |
| 最终目录 clean-PATH 验证 | 仅在 `Final_Releases/V5.04_20261203_142500/Compare` 执行 clean-PATH CLI 与 100%/150% GUI 验证，均通过并确认 `Compare.exe` SHA-256 与构建/安装一致。 |
