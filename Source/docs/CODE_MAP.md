# Compare 对比大师 — 模块、源码与测试速查地图

> 目的：让新会话/新模型 1 轮查表直达目标源码与精准 `dev.ps1` 编译测试命令，避免反复 `glob`/`grep` 探索。

## 1. 12 类工作流映射表（引擎 ↔ UI ↔ 测试）

| 工作流 | 核心引擎 (`Source/src/`) | UI 页面与控制器 (`Source/ui/`) | T1 核心测试 | T2 UI 测试 | `-Labels` |
| --- | --- | --- | --- | --- | --- |
| **文本比较** | `textcomparer*.cpp`, `textmovedetect.cpp`, `textincrementaldiff.cpp`, `linediff.cpp`, `textlexer*.cpp`, `textalignmap.cpp`, `texteditfile.cpp`, `textpatch.cpp`, `structuredsemantic.cpp`, `document_extractor.cpp`, `externalconverter.cpp` | `ui/text/textcomparedialog.cpp`, `textcomparewidgets.cpp`, `textcomparemenubar.cpp`, `textpreviewedit.cpp`, `textvisualhighlighter.cpp`, `textfindbar.cpp`, `structuredtreepanel.cpp`, `textpatchdialog.cpp`, `textrulepresetsdialog.cpp` | `test_textcomparer`, `test_textincrementaldiff`, `test_textalignmap`, `test_texteditfile`, `test_textpatch`, `test_structured_diff`, `test_document_extractor`, `test_textreport` | `test_textcomparedialog`, `test_textliveedit` | `ui_text` / `core_algorithms` |
| **三方文本合并** | `textmerger.cpp`, `textmerger_resolve.cpp`, `linediff.cpp` | `ui/text/textmergedialog.cpp`, `textmergewidgets.cpp` | `test_textmerger` | `test_textmergedialog` | `ui_text` |
| **文件夹比较 & 同步** | `foldercomparer*.cpp`, `foldersync.cpp`, `foldercopy.cpp`, `folderoperation.cpp`, `folderrename.cpp`, `folderalignoverride.cpp`, `folderincremental.cpp`, `folderreport.cpp` | `ui/folder/foldercomparedialog.cpp`, `foldertreecontroller.cpp`, `folderresultmodel.cpp`, `folderactionexecutor.cpp`, `foldersyncpanel.cpp`, `folderfilterbar.cpp`, `folderalignoverridedialog.cpp`, `folderbatchrenamedialog.cpp`, `foldertouchdialog.cpp` | `test_foldercomparer`, `test_foldersync`, `test_foldercopy`, `test_folderoperation`, `test_folderrename`, `test_folderincremental`, `test_folderreport` | `test_foldercomparedialog` | `ui_folder` |
| **三方文件夹合并** | `foldermerge.cpp` | `ui/folder/foldermergedialog.cpp`, `foldermergedialog_ops.cpp` | `test_foldermerge` | `test_foldermergedialog` | `ui_folder` |
| **表格比较** | `tablecomparer*.cpp`, `tableadapter.cpp`, `htmltableparser.cpp`, `ods_table_adapter.cpp`, `jsonl_table_adapter.cpp`, `sqlite_table_adapter.cpp`, `tablefixedwidth.cpp`, `tablereport.cpp` | `ui/table/tablecomparedialog.cpp`, `tablegridview.cpp`, `tablecelldelegate.cpp`, `tableoverviewbar.cpp`, `tablesheetcoordinator.cpp` | `test_tablecomparer`, `test_htmltableparser`, `test_xlsx_adapter`, `test_sqlite_table_adapter`, `test_tablereport` | `test_tablecomparedialog` | `ui_table` |
| **二进制 / Hex** | `filecomparer.cpp`, `binarypatch.cpp`, `binaryreport.cpp`, `binarysession.cpp`, `filesearcher.cpp` | `ui/binary/binarycomparepage.cpp`, `hexviewwidget*.cpp`, `hexsearchbar.cpp`, `hexinspectorbar.cpp`, `binaryreportdialog.cpp`, `binarywidgets.cpp` | `test_binarypatch`, `test_binaryreport`, `test_filesearcher` | `test_binarycomparepage` | `ui_binary` |
| **图像比较** | `imagecomparer.cpp`, `imagealign.cpp`, `imagemetadata.cpp` | `ui/image/imagecomparedialog.cpp`, `imageblendcanvas.cpp`, `imageviewportcontroller.cpp`, `imageworkbenchlayout.cpp`, `imagemetadatapanel.cpp` | `test_imagecomparer` | `test_imagecomparedialog` | `ui_image` |
| **归档比较（ZIP/TAR）** | `archivecomparer*.cpp`, `archivewriter.cpp`, `archiveextract.cpp`, `archivereport.cpp` | `ui/viewers/archivecomparedialog*.cpp`, `archivewriteactions.cpp` | `test_archivecomparer`, `test_archivewriter` | `test_archivecomparedialog` | `ui_viewers` |
| **PE / EXE 版本** | `executablecomparer.cpp`, `peauthenticode.cpp`, `executablereport.cpp` | `ui/viewers/executablecomparedialog*.cpp` | `test_executablecomparer`, `test_executablereport` | `test_executablecomparedialog` | `ui_viewers` |
| **媒体标签与封面** | `mediacomparer*.cpp`, `mediacover.cpp`, `mediareport.cpp` | `ui/viewers/mediacomparedialog.cpp`, `mediacoverpanel.cpp` | `test_mediacomparer` | `test_mediacomparedialog` | `ui_viewers` |
| **注册表比较** | `registrycomparer.cpp`, `regsnapshot.cpp`, `registryreport.cpp` | `ui/viewers/registrycomparedialog*.cpp` | `test_registrycomparer` | `test_registrycomparedialog` | `ui_viewers` |

## 2. 底座、壳层、QML、CLI 与系统集成

| 领域 | 关键文件 | 对应测试 | `-Labels` |
| --- | --- | --- | --- |
| **主题与 UI 底座 (`bfc_ui_kit`)** | `ui/kit/apptheme.{h,cpp}`, `apptheme_qss.cpp`, `apptheme_icons.cpp`, `apptheme_win.cpp`, `appleproxystyle.{h,cpp}`, `workflowux.cpp`, `pairedresultview.cpp`, `toggleswitch.cpp`, `segmentedgroup.cpp`, `emptystateoverlay.cpp`, `toastwidget.cpp`, `titlebar.cpp`, `responsivecommandbar.cpp`, `smoothscroll.cpp`, `printbus.cpp` | `test_apptheme_kit`, `test_printbus` | `ui_kit` |
| **主窗口壳层 (`bfc_shell`)** | `ui/shell/comparewindow*.cpp`, `windowmenuactionbinder.cpp`, `tabsessionstore.cpp`, `windowdroprouter.cpp`, `folderchildnavigator.cpp`, `cmdpalette.cpp`, `settingsdialog.cpp`, `settingsintegrationpage.cpp`, `helpdialog.cpp` | `test_comparewindow_ui_shard0..3`, `test_shell_e2e_shard0..3`, `test_responsivecommands*` | `shell` |
| **QML 主页 (`compare_app`)** | `compare_app/ModernNavigation.qml`, `HomeSessionRail.qml`, `HomeSessionDetailCard.qml`, `HomeDropZone.qml`, `main.cpp` | `all_qmllint`, `test_comparewindow_ui_shard*` | `shell` |
| **CLI / 脚本 / 报告 (`bfc_application`)** | `src/commandline.cpp`, `cliautomation.cpp`, `scriptengine*.cpp`, `htmlreport2.cpp` | `test_commandline`, `test_cli_process`, `test_scriptengine` | `core_application` |
| **执行 / 写盘 / 会话底座** | `src/asynctaskhost.cpp`, `atomicdocumentwriter.cpp`, `comparesession.cpp`, `compareworkspace.cpp`, `formatregistry.cpp`, `textcodec.cpp`, `crashdump.cpp` | `test_asynctaskhost`, `test_atomicdocumentwriter`, `test_comparesession`, `test_compareworkspace`, `test_formatregistry`, `test_foundation` | `t1_core` |
| **Win11 原生右键 (`CompareShellExt`)** | `shell_ext/shell_ext_logic.cpp`, `shell_ext_com.cpp`, `AppxManifest.xml` | `test_shellext`, `test_explorer_integration_script` | `core_shellext` |
| **测试公共底座 (`bfc_ui_test_support`)** | `test_support/bfc_ui_test_support.{h,cpp}`（含 `BfcUiTestApp`、`verifyWorkflowPageContract`、`auditWidgetTree`、`contrastRatio`、`runShardedQTest`） | 全部 `t2_ui` / `t3_shell` | `t2_ui` / `t3_shell` |
