# Compare 当前状态审查（2026-09-08）

后续更新：本文件为先前审查快照。用户要求先整体整改架构，当前决策与实施顺序已由 `ARCHITECTURE_RESET_20260908.md` 取代；下文局部治理建议、版本排期和百分比估计不作为当前架构完成度或产品验收依据。

## 审查范围与方法

本审查针对当前源码、V3.98 正式包、CTest/UiTest 证据、现有计划和公开网页。结论区分“代码存在”“自动化测试通过”“真实 Windows 窗口通过”“正式发布证据闭环”，不把其中一层代替另一层。

公开依据：

- Beyond Compare Screenshot Gallery：<https://www.scootersoftware.com/home/gallery>
- Beyond Compare Feature List：<https://www.scootersoftware.com/kb/feature_compare>
- Beyond Compare Common Commands：<https://www.scootersoftware.com/v5help/commandsbc.html>
- Beyond Compare Hex Compare：<https://www.scootersoftware.com/v5help/viewhex.html>
- Beyond Compare Folder Compare：<https://www.scootersoftware.com/v5help/viewdir.html>
- Beyond Compare Text Compare：<https://www.scootersoftware.com/v5help/viewtext.html>
- Qt Drag and Drop：<https://doc.qt.io/qt-6/dnd.html>

GitHub 许可候选核查：

- [QDiffX](https://github.com/djad04/QDiffX)：MIT；是 Qt diff 展示控件，不是完整比较工作流或拖放路由。
- [SmartDiff](https://github.com/sekhar-dev79/smart-diff)：MIT；是独立 Qt 比较应用，不是可嵌入当前架构的组件。
- [Qt_widgets_dragAndDrop](https://github.com/Demonist/Qt_widgets_dragAndDrop)：公开仓库未发现明确 LICENSE；只能作为示例参考。

结论：当前任务没有找到可以直接引入、同时不改变 Compare 现有结果模型和文件边界的 GitHub 组件。Qt 原生 API 已满足拖放、窗口和 Model/View 需求；QDiffX/SmartDiff 不直接接入。

## 当前功能与 Beyond Compare 差距

### 已有并有本机证据

Binary/Hex、Folder Compare、Text Compare、Text Merge、Folder Merge、Table、Picture、ZIP/ZIP64 中央目录、EXE/DLL 元数据、媒体标签、`.reg` 导出、会话、工作区、多标签、文件操作、报告、设置和资源管理器经典菜单均有代码和不同程度的 CTest/UiTest。

V3.98 已补上比较页拖放：普通双文件工作流和 Folder Compare 主要输入区使用 Qt 事件过滤器接收文件；单输入填侧、双输入自动比较、中文拒绝和替换确认已测试。

### 与公开 Beyond 行为的主要差距

| 能力 | Compare 当前状态 | 差距定级 |
| --- | --- | --- |
| 统一窗口、菜单、会话和工具栏习惯 | 有统一主窗口，但多个 `*CompareDialog` 仍各自创建命令、路径和状态区域 | 大 |
| 本地双文件/双文件夹比较 | 已实现，支持自动比较和拖放 | 小到中 |
| Hex 对齐模式 | 有偏移/长度/读取块/差异策略；没有截图中的“无/快速/完成”三级对齐设置 | 大 |
| Hex 文件锁加载阈值 | 当前没有等价的“达到大小后不带文件锁加载”用户设置 | 中 |
| Text 比较 | 有双栏、差异导航、编辑、有界动态重比、书签和手工对齐 | 中；高级规则、格式和完整编辑语义仍不足 |
| Folder Compare | 有双树、过滤、结构、复制、Move/Delete/Rename 和同步入口 | 中；完整本地目录语义和细节布局不足 |
| Folder Sync | 有预览、摘要、确认、复制和恢复 | 中；完整 Undo/冲突策略和 Beyond 本地同步方向语义不足 |
| 三方 Text/Folder Merge | 有真实三方流程和确认/预览 | 中；细粒度选择、全部冲突策略、落点和外部来源不足 |
| Table | CSV/TSV/HTML 单表/XLSX 工作表路径存在 | 大；Excel 公式/写回、多表、更多表格格式不足 |
| Picture | 有三视图、变换、容差和差异区域 | 中到大；像素级交互、元数据树、更多格式和大图证据不足 |
| Archive | ZIP/ZIP64 中央目录元数据比较 | 大；Beyond 公开资料覆盖的归档类型、归档内浏览和写回未实现 |
| Registry | `.reg` 导出比较 | 大；live registry、树、编辑和写回未实现 |
| Version/Media | 有限 PE 和媒体元数据 | 中到大；完整属性树、播放和更多媒体语义不足 |
| 远程/VCS/FTP/SFTP/VFS | 用户明确排除，不属于产品目标 | 不计入差距或迭代计划 |
| 拖放 | V3.98 代码和 QtTest 事件链已完成；资源管理器手工跨窗口证据受环境限制 | 中；交互已补，外部实拖证据未闭环 |
| 任务恢复和有界大文件 | 本机有界内存、取消、恢复和工具包 | 证据差距大；客户真实 100GB/300GB 尚未验证 |

按用户确认的本地产品范围估计，Compare 已覆盖 Beyond 本地常用工作流的约 60%–70%。远程、FTP、SFTP、VFS 和版本控制已明确排除，不再拉低覆盖率，也不进入待办。这是审查估计，不是用户调研分数。

## 视觉与交互差距

视觉差距的核心不是颜色，而是产品外壳所有权没有真正统一。

- `comparewindow.cpp` 约 24.8 万字节，承担主窗口、Binary 页面、会话、工作区、菜单、拖放和大量状态逻辑。
- `textcomparedialog.cpp` 约 18.8 万字节；Folder、Table、Media 等页面也各自构建路径栏、命令行和状态栏。
- `sessionCommandRow`、`sessionPathBar`、`sessionStatusBar` 在多个 Dialog 重复出现。
- Beyond 的稳定感来自同一窗口的固定信息层级：菜单/工具栏、路径和文件信息、正文、状态；Compare 当前虽然有 `workflowux` 和动作槽位标记，但主要仍是约定和属性登记，不是所有页面真正由单一 Shell 持有。
- Compare 已有响应式和三档进程缩放证据，但这不等于系统级 DPI、多屏、辅助技术和真人零学习验证。

视觉体验差距估计：常用本地页面约 65%–75% 接近公开层级；统一性、细节间距、图标语义、状态文案和三方流程缺口使整体约 55%–65%。这不是像素相似度，也不是 Beyond 官方评分。

## 代码冗余与“屎山”审查

结论：存在明显的结构冗余和高耦合，但不能把整个项目判为不可维护的屎山。当前更准确的定级是“功能增长过快形成的巨型窗口加重复 Dialog 外壳，核心算法仍有模块边界”。

### 已确认的冗余/耦合

1. 多个 Dialog 重复创建 `sessionCommandRow/sessionPathBar/sessionStatusBar`、路径标签、浏览按钮、开始/取消按钮和状态布局。
2. `CompareWindow` 通过大量 `findChild`、对象名字符串和 workflow 分支驱动不同页面，编译期类型保证弱。
3. 每种工作流重复实现路径载入、自动开始、取消、进度、错误和报告按钮连接。
4. `CompareWindow` 同时承担窗口壳体、会话持久化、Binary 专属编辑、拖放路由、工作区恢复和格式入口，职责过宽。
5. 测试数量多，但不少测试曾经直接调用内部函数或只验证路径字段，真实 Windows 输入链和文档一致性需要单独补强。

### 不应马上做的事情

- 不要为了“清理代码”重写 Binary、Text 或 Table 核心。
- 不要把所有页面强行抽成一个巨型基类。
- 不要复制 GitHub 独立应用的整套架构。

### 建议的局部重构边界

- V3.99 只抽取公共 Shell 的界面承载和动作模型，保留页面正文。
- 先让 Shell 提供 typed `PaneSpec`、`ActionSpec`、`StatusModel`，再逐页迁移；不要继续用字符串 `findChild` 扩展新功能。
- 把拖放路由独立成纯逻辑 `DropRequest -> DropDecision`，窗口事件层只负责转换 Qt 事件。
- 给每个工作流保留一个适配器，避免在 `CompareWindow` 增加更多类型分支。

## 重新排序后的迭代计划

| 版本 | 唯一目标 | 交付 |
| --- | --- | --- |
| V3.98 | 比较页拖放输入 | 已正式发布；代码和事件测试完成，Explorer 手工拖放证据受环境限制 |
| V3.99 | 公共 Shell 实际所有权 | Folder/Text/Binary/Hex 先迁移；菜单、路径、状态、进度、焦点统一 |
| V4.00 | 其余普通工作流接入 Shell | Table/Picture/Archive/PE/Media/Registry 迁移和逐页视觉校准 |
| V4.01 | 三方 Merge/Sync 输入和冲突模型 | 三输入落点、预览、确认、冲突、取消和恢复 |
| V4.02 | 本地功能差距补齐 | Hex 对齐模式、文件锁阈值和用户要求的本地格式/归档能力，按许可证和实际需求拆分子版本 |
| V4.03 | 外部和发布验证 | 系统级 DPI、多屏、辅助技术、客户 100GB/300GB、材料一致性和退化门禁 |

每版都必须完整正式发布：Toolchain → Configure → Build → Test → QML lint → Install → clean-PATH → Stage → Package → Audit → Extract → Publish → FormalAudit → 更新 `LATEST.txt`。任一门禁未完成，版本保持开发中。

## 每版测试方法

### V3.99 Shell

- `SH-01`–`SH-12`：Shell 实例数量、动作槽位、页面专属动作隔离、生命周期、焦点、Tab 顺序、状态机、进度、拖放回归和 760×520/1200×720 几何。
- 运行既有 Folder/Text/Binary 专项、完整 CTest、UiTest 三档和 V3.84 性能基线。

### V4.00 普通工作流视觉

- `VP-01`–`VP-18`：Table/Picture/Archive/PE/Media/Registry 的单侧载入、双侧载入、自动比较、空态、运行、取消、完成、失败、进度、菜单和键盘。
- 每类采集结构 JSON、真实窗口截图和状态文案；截图不能代替行为断言。

### V4.01 三方流程

- `M-01`–`M-12`：左/基准/右顺序、缺失输入、冲突、采用、跳过、预览、确认、取消、失败恢复、长路径和键盘-only。

### V4.02 功能补齐

- Hex 对齐模式要有无/快速/完整三组结果等价性和性能测试。
- 文件锁阈值要有边界文件、句柄占用、取消和外部修改测试。
- 新格式或归档接入必须先验证许可证、依赖封包、失败恢复和真实输入来源。

### V4.03 外部验证

- 系统设置级 DPI、多屏、辅助技术和真人零学习任务分别记录。
- 客户真实 100GB/300GB 只收脱敏 JSON，必须包含硬件、场景、正确性、吞吐、峰值内存和取消延迟。

## 当前审查结论

V3.98 的拖放功能已经实现并正式发布；在用户确认的本地范围内，产品仍明显落后于 Beyond Compare 的归档、Registry、Hex 对齐选项、统一外壳和完整操作细节。远程、FTP、SFTP、VFS 和版本控制明确排除。代码存在可维护性风险，主要是巨型 `CompareWindow`、重复 Dialog 外壳和字符串驱动页面耦合，属于可以按 V3.99 局部治理的问题，不建议现在进行大规模重写。GitHub 候选没有直接可用且不改变现有语义的组件，继续采用 Qt 原生 API 是合理选择。
