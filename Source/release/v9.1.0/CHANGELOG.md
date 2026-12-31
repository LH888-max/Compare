# Compare 对比大师 v9.1.0 更新日志

构建号：`20261231_113300` · 发布日期：2026-12-31

## 文本与三方合并“BC5 重度微操”封顶（Batch 1）
- 交付交互式底部 `TextDetailBar`：支持横向同步滚动、无占位符选中复制、UCS-4 码点级上下字符精确对齐与「字符对齐 / UTF-8 Hex」切换。
- 三方文本合并新增冲突块就地快捷采纳胶囊（左 / 右 / 左+右 / 右+左）与点击底部输出行即时反亮来源侧。
- 文本页新增局部选区比较（Compare Selection），无需临时文件直接拉起纯内存草稿对比标签。
- 双栏文本与三方合并中央新增 `18px` 低透明度 Bezier 差异连接带，单帧渲染耗时稳定 `< 2.0 ms`。

## 文件夹 / 表格 / 二进制 / 图像“BC5 剩余短板”封顶（Batch 2）
- 文件夹新增异步流式「在差异文件中搜索内容（Find in Files）」（支持正则/大小写/UTF-16/范围筛选与结果树一键直达目标行）与单文件容错队列（重试 / 跳过 / 全部跳过 / 取消）。
- 新增会话一键导出 `@script.txt` 向导（支持参数化路径、演练模式、预览/复制/保存与 `Compare.com` 命令行生成）。
- 表格比较升级真·单元格内直接编辑（`Enter`/`Tab`/`Esc` + 绑定文件与工作表的 `Ctrl+Z`/`Ctrl+Y` 安全撤销重做）与超宽表关键列冻结。
- 二进制 `HexInspectorBar` 升级为同屏左右双边对照解码并标红差异字段；图像比较新增 8× A/B 放大镜、支持旋转/翻转变换的框选像素测量（ΔRGB / ΔE）及多帧 GIF/WebP/TIFF 逐帧对比。

## 全仓 100% Apple 化视觉底座与 4 大原生弹窗升级（Batch 3）
- 统一全仓 `QTreeView` / `QListWidget` 选中、悬停与失焦态（`INACTIVE_SELECT_BG` 浅/深色 WCAG `≥ 4.5:1`），消除 `ArchiveComparePage` 与 `#helpNav` 缩进槽断裂。
- 清扫工具栏与 `NoFrame` 主视口多余硬边框；通过 `AppleProxyStyle` 升级下拉框胶囊、表头排序箭头、微调器与悬浮感滚动条。
- 替换 4 类 Qt 原生系统弹窗：全新 `ApplePrintPreviewDialog`（纯软件本地虚拟打印机工厂免除离线物理打印机 Print Spooler 阻塞 + 暗色画布适配）、现代 `AppleColorDialog`、统一 Apple Alert 语义徽章 `QMessageBox` 与轻量 `QInputDialog`；清零重复 `- Compare` 窗口标题后缀。

## 帮助中心精修、外围触点与横切收口（Batch 4–6）
- 精修 `HelpDialog`（无边框分组导航、300px 目录树自绘单一圆角胶囊、页内 `Ctrl+F` 查找高亮与 `Ctrl+滚轮` 缩放）；校准暗色高密度差异叠加态 WCAG `≥ 4.5:1`；升级 PDF 图像圆角卡片；定制 100%/150%/200% × 浅/深色自适应 3 步极简 Inno Setup 安装器。
- `local-source-path` 路径泄露正则下沉 `lint_diff.ps1`，新增 `sync_package_manifests.ps1` 同步 Winget/Scoop 清单；全量 5,495 条中英双语零漏译、4 卷帮助文档同步更新、永久防复发单测锁死；双路独立对抗复审双 **GO（0 P0 / 0 P1）**。
