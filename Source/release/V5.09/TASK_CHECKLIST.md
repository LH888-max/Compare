# Compare 对比大师 V5.9 里程碑验收清单

构建号 `20261207_132000`。上一正式版为 `V5.08_20261206_213000`。本版完整落地极简顶栏与汉堡菜单净化 + V5.9-1 ~ V5.9-4 全部专业深度超越能力。

## V5.9 核心交付验收

| 批次 | 交付内容 | 验收结果 |
| --- | --- | --- |
| **顶栏与菜单净化** | 彻底移除常驻经典菜单栏与设置项，递归过滤 `≡` 汉堡菜单中的 0 可见动作空子菜单。 | `test_comparewindow_ui` 全通过 |
| **V5.9-1** | Folder 原地展开 `.zip/.tar/.7z/.rar`、`.bfcsnap` 流式 CRC32 快照与离线比对、独立 Folder Sync 主页卡片与 `.compare_backup/` 覆盖前版本化备份。 | `test_foldercomparer` / `test_foldersync` / `test_foldercomparedialog` / `QmlLint` 全通过 |
| **V5.9-2** | Text 移动代码块检测、等价替换规则、`.docx`/`.pdf` 只读纯文本提取、`FolderMergeDialog` 冲突行双击直达 `TextMergeDialog`。 | `test_textcomparer` / `test_texteditfile` / `test_textcomparedialog` 全通过 |
| **V5.9-3** | Table 跨名列映射、每列独立类型与数值容差、单元格编辑与跨侧原子 CSV 写回。 | `test_tablecomparer` / `test_tablecomparedialog` 全通过 |
| **V5.9-4** | PE 导入/导出表与 Authenticode 签名、Registry 相同项视图与 `.reg` 补丁导出、Archive 树形视图与加密 ZIP 提示、4 大只读查看器统一快滤框。 | `test_executablecomparer` / `test_registrycomparer` / `test_archivecomparer` / `test_mediacomparer` 及 4 个 UI 测试全通过 |
| **L2 全量封包验收** | 清洁全量构建 353/353 目标、49/49 CTest、`QmlLint`、`Install`、`audit_install`、100%/150% 实窗 `UiTest`（54/54）与 `WidgetTest`（`stderr=empty`）、`Stage → Publish → FormalAudit`（零 ZIP）与最终目录 clean-PATH CLI/GUI 实窗。 | 全部通过 |
