# Compare 对比大师 V5.8 里程碑验收清单

构建号 `20261206_213000`。上一正式版为 `V5.07_20261206_163500`。本版完整落地 Fix-1 ~ Fix-4 源码高危缺陷清零 + 2026 品牌文案焕新 + V5.8-1 ~ V5.8-6 全六批高频交互与专业能力升级。

## V5.8 核心交付验收

| 批次 | 交付内容 | 验收结果 |
| --- | --- | --- |
| **Fix-1 ~ Fix-4** | 全库 14 个 P0 + 52 个 P1 + 34 个 P2 缺陷清零与防回归测试；品牌升级为 Compare 对比大师并清洗开发术语。 | 已完成并合入 `main` |
| **V5.8-1** | Folder 修复时间戳早退、`LeftNewer`/`RightNewer` 颜色与过滤、实时文件名快滤、夏令时 1h 忽略、Touch 改时间、文本规则内容比对、同步预览逐项冲突裁决。 | `test_foldercomparer` / `test_foldersync` / `test_folderreport` / `test_foldercomparedialog` 全通过 |
| **V5.8-2** | Text 底部全宽红蓝字符对齐详情栏、主窗 `Ctrl+H` 查找替换与正则、Undo/Redo、编码与换行格式转换保存、选区/单行复制。 | `test_texteditfile` / `test_textcomparedialog` 全通过 |
| **V5.8-3** | Picture `Ctrl+滚轮` 缩放与拖拽平移、卷帘/洋葱皮联动缩放平移、X/Y 像素偏移微调、Mismatch 强度图 / XOR、R/G/B/A 单通道切换、图像复制剪贴板。 | `test_imagecomparer` / `test_imagecomparedialog` 全通过 |
| **V5.8-4** | Hex 每标签独立实例与现场、多字节拖选/`Shift+方向键`/粘贴/ASCII 编辑、底部 Data Inspector 数值解码、同长度原位覆写快路径。 | `test_comparewindow_ui` 全通过 |
| **V5.8-5** | 资源管理器右键双选直比（保留两步法）、`Ctrl+N` 新建独立窗口与标签拖出、全局命令面板增强、主页会话文件夹分组。 | `test_explorerintegration` + `QmlLint` 全通过 |
| **V5.8-6** | 设置页逐项差异调色盘、快捷键编辑器（冲突检测+重置）、`PrintBus` 11/11 工作流全覆盖、CLI `--report *.html`。 | `test_commandline` 全通过 |
| **L2 全量封包验收** | 清洁构建 353/353 目标、49/49 CTest、`QmlLint`、`Install`、`audit_install`、100%/150% 实窗 `UiTest`（54/54）与 `WidgetTest`（`stderr=empty`）、`Stage → Publish → FormalAudit`（零 ZIP）与最终目录 clean-PATH CLI/GUI 实窗。 | 全部通过 |
