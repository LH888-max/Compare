# Compare GUI 与架构迭代研究

访问日期：2026-10-14（Asia/Shanghai）  
研究性质：规划回合，只更新研究和计划依据，不修改生产代码。  
适用范围：Compare 的 Windows Qt Widgets 工作区、QML Home、会话/工作区和本地比较工作流。

本文把联网资料转换成 Compare 自己的 GUI 需求和架构取舍。它不复制第三方代码、图标、截图、商标、文案或专有资源。

## 1. 研究方法和证据等级

资料按以下优先级使用：

1. Beyond Compare 官方帮助、公共命令说明、Feature List 和 Gallery：确认用户可观察的工作流和信息层级。
2. Qt 官方文档：确认 Qt Widgets、Model/View、拖放、线程和高 DPI 的实现边界。
3. 成熟开源比较工具的公开仓库：只观察模块划分和工作流表达，不复制 GPL 代码。
4. GitHub Agent Skill：只借鉴“如何做行为和界面取证”的方法；Skill 本身不是本项目的架构来源。

“官方资料明确写出”属于产品行为依据；“开源仓库的目录和公开说明”属于可观察的工程结构依据；截图像素、性能数值和内部实现没有公开证据时，标记为待验证。

## 2. Beyond Compare 官方资料确认的 GUI 事实

### 2.1 公共窗口和会话层

官方 Feature List 和 Common Commands 明确列出：

- 响应式、多线程界面和标签页界面；
- 保存比较会话、关闭时自动保存会话、保存包含多个窗口和会话的 Workspace；
- Home 视图提供查看器和已保存会话入口；
- 支持拖放开始比较、高 DPI、可配置字体/颜色/快捷键；
- 当前主菜单会随活动 View 改变；
- `Session > New Session` 创建指定类型的空会话；
- `New Tab` 打开新标签并显示 Home；
- `Open Session` 打开会话入口；
- `Load Workspace` 恢复保存的窗口和会话；
- Commands 设置可以配置快捷键以及菜单/工具栏中命令的显隐；
- 退出时会对未保存的编辑进行处理。

这说明公共 Shell 的职责不是“给每个页面套一层相同 QWidget”，而是维护窗口级身份、会话、标签、公共命令和当前 View 的命令集合。View 可以提供专属命令，但命令进入同一个可观察的菜单/工具栏模型。

### 2.2 Hex Compare

官方 Hex Compare Overview 确认：

- Hex Compare 是一个独立的比较会话；
- 内容可以左右并排或上下排列；
- 正文以字节为单位显示，并使用十六进制表示；
- Hex 正文、差异导航和会话命令属于同一个 View 的工作流。

对 Compare 的取舍：Binary/Hex 继续共享输入、任务和结果契约，但 Hex 正文的布局、偏移导航和可见窗口属于 Hex Page 自己的能力，不能抽象成 Text 页面。

### 2.3 Text Compare

官方 Text Compare Overview 确认：

- Text Compare 支持左右并排或上下布局；
- 两个编辑窗格同步滚动；
- 文本颜色表达重要和不重要差异；
- 有缩略图概览、当前行详情和差异导航；
- View 菜单可以在 Text Details、Hex Details 和 Alignment Details 之间切换；
- 文本比较同时包含显示、搜索、编辑和对齐行为。

对 Compare 的取舍：Text 的正文 ViewModel 必须负责行/字符差异、滚动同步和编辑状态；公共 Shell 只承载命令、路径、状态和进度，不把 Text 的编辑模型放入公共 Shell。

### 2.4 Folder Compare

官方 Folder Compare Overview 确认：

- Folder Compare 使用左右并排的 Windows Explorer 风格结构；
- 目标是理解哪些文件相同、不同、缺失或只存在于一侧；
- 文件夹比较包含过滤、规则、同步和文件操作语义。

对 Compare 的取舍：Folder Page 应以 Model/View 表达树/列表和过滤结果，公共 Shell 不持有目录条目；Folder Sync 的预览、确认、执行和恢复必须是明确的操作状态，不能等同于普通“重新比较”。

### 2.5 Merge/Sync 和状态反馈

官方 Feature List 公开列出：

- Text 两方/三方合并、输出窗格、自动合并、冲突标记和按差异段选择；
- Folder 三方合并、同步专用命令和后台文件操作；
- 操作可以暂停，多个操作可以在后台执行；
- 报告、差异过滤、上一处/下一处差异和缩略图概览属于常用工作流。

对 Compare 的取舍：Merge/Sync 不能复用双文件比较的“第二个输入到达即自动比较”规则。它需要自己的输入模型、预览状态、确认状态、冲突状态和可恢复文件操作。

## 3. Qt 官方资料确认的实现边界

### 3.1 Model/View 和大数据正文

Qt Model/View 文档把数据模型、View、Delegate 和选择/导航职责分开：

- Model 提供数据和索引；
- View 负责呈现、导航、选择以及部分交互；
- Delegate 负责定制绘制和编辑；
- View 自带上下文菜单和拖放等 UI 行为。

Qt Fetch More 示例确认 `canFetchMore()` / `fetchMore()` 可以让模型按需追加数据，但这不是无限结果的完整解决方案。Compare 仍然需要结果分片、索引、可见窗口和淘汰策略。

对 Compare 的取舍：Binary/Hex/Text/Table 的正文都应消费有限的 ViewModel/ResultReader，不把 `QByteArray` 全量转换成长期存在的 QWidget 数据。Qt Model/View 是 View 边界，不是替代 ResultStore 的持久化层。

### 3.2 线程和 QObject 所有权

Qt Threads and QObjects 文档确认：

- QWidget 只能在 GUI 线程使用；
- QObject 有线程归属，事件会由其所属线程的事件循环处理；
- 工作对象应在后台线程处理数据，通过信号/槽把结构化结果通知回 GUI；
- 线程退出、对象销毁和事件循环必须有明确的生命周期。

对 Compare 的取舍：页面不能自己创建一套取消变量和结果终态。TaskService 负责 TaskId、取消 token、worker 生命周期和终态，UI 只观察结构化事件。

### 3.3 拖放

Qt Drag and Drop 文档确认：

- DragEnter、DragMove 和 Drop 是不同阶段；
- `dragMoveEvent()` 可以提供光标所在区域的接受反馈和滚动行为；
- Item View、Graphics View、编辑控件和自定义控件都可以参与拖放；
- 最终 Drop action 和 MIME 数据必须在事件链中判断。

对 Compare 的取舍：窗口事件层只把 Qt 事件转换成 `DropRequest`。侧别、工作流和替换确认进入纯逻辑 `DropRouter`，不能继续用对象名扫描作为唯一业务判断。

### 3.4 高 DPI

Qt High DPI 文档确认：

- Qt 使用设备无关像素；
- 高 DPI 下由 Qt 把逻辑坐标映射到物理像素；
- 应用需要提供高分辨率资源，并避免把物理像素当作固定布局单位；
- 多屏和显示设置变化需要独立验证。

对 Compare 的取舍：布局契约使用逻辑尺寸、最小窗口和信息优先级；100%/150%/200% 实窗测试验证结构和可读性，不修改系统全局缩放作为测试手段。

## 4. 开源比较工具的可观察结构

这些项目的许可证不是 Compare 的依赖许可；这里仅记录公开仓库的工作流和目录结构，不能复制代码。

| 项目 | 公开事实 | 对 Compare 的可借鉴点 | 不采用的部分 |
| --- | --- | --- | --- |
| [WinMerge](https://github.com/WinMerge/winmerge) | GPL-2.0；文件/文件夹比较、合并、过滤、Windows Shell 集成和归档支持；仓库有主窗口、编辑视图、外部库和归档适配目录 | Windows 本地产品需要把 Shell 入口、文件夹模型、文本视图和格式适配分开 | 不复制 GPL 代码、资源或内部实现 |
| [KDiff3](https://github.com/KDE/kdiff3) | GPL-2.0；Qt/KF 应用，支持两/三方文件和目录、字符级差异、自动合并、冲突编辑和 Explorer 集成 | Qt 桌面比较工具可以由公共窗口、差异模型、目录模型和合并编辑器组合，而不需要万能页面基类 | 不引入其代码或 GPL 依赖 |
| [Meld](https://github.com/GNOME/meld) | GPL-2.0；公开目录包含 `newdifftab`、`filediff`、`dirdiff`、`task`、`sourceview` 等职责分开的模块 | 以工作流类型划分 Page/Model/Task，比把全部逻辑集中在主窗口更清楚 | 不引入 GTK/Python 技术栈 |

这些项目共同支持一个判断：公共窗口负责会话、命令和生命周期；文件/目录/文本正文是不同的 View/Model；任务和结果不应隐藏在单个巨大窗口类里。

## 5. GitHub Skill 评估

### 5.1 采用的方法：Replica Skill 的 GUI 取证流程

本次以只读方式浅克隆了 [Jakeschincariol/replica-skill](https://github.com/Jakeschincariol/replica-skill)，提交为 `77c9436fb3d18c3d58169efb8caf4fe906b0dc51`，许可证为 MIT。没有把它安装到用户全局 Skill 目录，也没有把其中代码复制到产品。

其中适合 Compare 的方法是：

- 先建立来源表，每条事实有 URL；
- 建立稳定的 Screen Inventory：页面、进入方式、目的、组件和状态；
- 建立 Flow Map：正常路径、边界路径、点击/操作步骤；
- 建立 Component/State Matrix：组件变体、空态、错误态、运行态、焦点和禁用态；
- 把功能、布局和行为差异分别记录；
- 只把公开可观察的功能和交互模式作为 clean-room 输入，不读私有 API、不复制源码、Logo、商标、文案或资源。

Compare 采用这套取证结构，但把输出放在 `Source/docs/`，使用 QtTest、Windows 实窗和本地文件作为验证手段。

### 5.2 不采用的 Skill

- [P4nda0s/reverse-skills](https://github.com/P4nda0s/reverse-skills)（MIT）主要是 IDA、Frida、Unicorn、Android/iOS 和反编译分析，不解决 Compare 的 GUI 行为研究问题。
- [zhaoxuya520/reverse-skill](https://github.com/zhaoxuya520/reverse-skill)（MIT）主要是逆向、渗透和安全研究，不属于本项目的 GUI 或产品架构输入。
- [yetone/native-feel-skill](https://github.com/yetone/native-feel-skill)（MIT）主要针对 WebView/Node/Rust 的跨平台原生感架构；Compare 已经是 Windows Qt Widgets 应用，不采用它的技术栈，只参考其“把平台行为作为可验证约束”的思想。

## 6. Compare GUI 取证矩阵

这是下一轮规划时使用的稳定编号。具体截图和本机操作证据在执行回合补充；没有证据的项不能标为完成。

### 6.1 页面清单

| ID | 页面/工作区 | 入口 | 核心结构 | 必须记录的状态 |
| --- | --- | --- | --- | --- |
| S01 | Home/工作台 | 启动、New Tab、会话菜单 | 新建类型、自动保存会话、保存会话、Workspace | 首次、已有会话、无效会话、加载失败 |
| S02 | Binary Compare | New Session、Explorer、拖放 | 左右路径、文件信息、Hex 正文、差异概览、状态/进度 | 空、单侧、等待、比较中、完成、无差异、失败、取消、编辑未保存 |
| S03 | Text Compare | New Session、拖放 | 左右文本、同步滚动、缩略图、差异导航、编辑/对齐 | 空、编码错误、长文本、编辑、自动重比、保存保护 |
| S04 | Hex View | Binary 会话内 | 字节/十六进制、偏移、可见窗口、导航 | 高偏移、长文件、长度差异、快速定位 |
| S05 | Folder Compare | New Session、Explorer、拖放 | 左右树/列表、过滤、规则、统计、文件操作 | 空、加载中、仅左、仅右、差异、过滤后空、失败 |
| S06 | Table/结构化比较 | New Session、格式路由、拖放 | 两侧表格、列/键/过滤、分页或分片结果 | 格式拒绝、空表、超限、排序、差异导航 |
| S07 | Text/Folder Merge 和 Sync | New Session | 三方输入、冲突/预览、输出、确认、恢复 | 缺输入、冲突、已采用、跳过、取消、写入失败、重试 |
| S08 | Options/Settings | Tools 菜单 | 命令、格式、外观、报告和作用域 | 默认、修改、Apply/Cancel、旧设置迁移 |
| S09 | Session/Workspace 恢复 | Session 菜单、启动参数 | 会话文件、Workspace、自动保存、关闭保护 | 旧格式、损坏、路径失效、未保存编辑 |

### 6.2 关键用户流程

| ID | 流程 | 结果 |
| --- | --- | --- |
| F01 | 新建会话 → 选择类型 → 空会话 → 填输入 → 自动/手动比较 | 目标 View 正确，公共 Shell 不重复，状态清楚 |
| F02 | 单侧拖放、另一侧拖放、双输入拖放 | 落点侧别正确，类型和数量错误有中文反馈 |
| F03 | 打开保存会话/Workspace | 只恢复用户主动保存的状态，损坏或失效路径可解释 |
| F04 | 导航差异 → 查看正文窗口 → 返回/切换会话 | 当前可见范围和选中项稳定，迟到任务结果不串会话 |
| F05 | Text/Binary 编辑 → 动态或手动重比 → 保存/放弃 | 未保存保护、外部变化检查和原子保存保持 |
| F06 | Folder Sync/Merge → 预览 → 确认 → 执行/取消/恢复 | 不把预览当执行，不绕过确认，不丢失恢复信息 |
| F07 | 运行任务 → 进度 → 取消 → 关闭/切换 | 一个任务句柄、一个取消来源、明确终态 |
| F08 | 760×520/1200×720/100%/150%/200% | 菜单、路径、正文、状态和主要动作不消失、不重叠、不裁字 |

## 7. 由研究得出的迭代方向

GUI 迭代顺序不能从颜色和按钮开始，应按用户完成任务的结构推进：

1. **规划回合 P-A0：基线与取证收口**
   - 把本研究作为 GUI 事实依据；
   - 为现有页面建立 S01–S09 和 F01–F08 的覆盖矩阵；
   - 统一当前发布状态、版本号和历史文档标记；
   - 产出下一轮唯一主目标及文件范围。

2. **执行回合 E-A1：Binary/Hex Shell 与会话所有权**
   - 先保证 S02/S04/F01/F02/F03/F04 的公共外壳和 typed 输入；
   - `CompareShell` 拥有公共命令、路径/文件信息、状态/进度和正文插槽；
   - Binary/Hex Page 保留正文和专属动作；
   - 通过 SH/GUI 状态矩阵后删除该路径的字符串业务路由。

3. **规划/执行 A2：任务生命周期和 GUI 反馈**
   - 以 F07 为主目标；
   - TaskId、SessionId、Generation、取消 token、进度和终态统一；
   - 先迁移 Binary，再决定是否迁移其他工作流；
   - 不以“有一个 TaskController 类”作为完成标准，要证明真实后台任务由它拥有。

4. **规划/执行 A3：结果 ViewModel 和有界查询**
   - 以 S02/S03/S04/S06 的正文窗口、导航和大结果为主目标；
   - ResultStore 使用增量分片和索引，ResultReader 按范围提供数据；
   - View 只保留可见窗口和有限缓存；
   - 验证长文件、高偏移、高密度差异和取消。

5. **规划/执行 A4：逐类页面迁移**
   - Text、Folder、Table、Merge/Sync 每次只迁移一种工作流；
   - 每完成一类就删除对应重复 Shell、旧线程控制路径和字符串路由；
   - 依据该类页面的独有状态矩阵验收，不能只检查公共属性。

6. **规划/执行 A5：视觉 Token 和高 DPI**
   - 结构和行为稳定以后，依据 S01–S09 的实窗截图/操作脚本校准字体、间距、颜色、工具栏层级和状态色；
   - 先做逻辑尺寸和信息优先级，再做 100%/150%/200% 验证；
   - 不用离屏截图替代真实窗口证据。

7. **规划/执行 A6：功能深度**
   - 架构和 GUI 验收稳定后，再按一个具体用户任务补归档、表格、高级 Text、Merge/Sync 或其他本地能力；
   - 每个新功能先写 S/F/状态/验收矩阵，再进入执行回合。

## 8. 未确认事项

以下内容不能由本次联网资料直接证明，后续需要 Compare 自己的规划或执行证据：

- Beyond Compare 当前具体版本的每个像素间距、字体文件和内部实现；
- Beyond 的完整任务调度、结果存储和断点恢复内部架构；
- Compare 在 100GB/300GB 客户机器上的真实性能和内存；
- Compare 当前每个页面在 150%/200% 真实 Windows 屏幕上的全部状态；
- 三方 Merge/Sync、Table 和 Archive 的完整用户操作矩阵；
- 当前 Qt 6.8.3 SDK 对所有目标机器的 DPI、字体和平台差异。

这些未知项要写成待验证项，不能凭印象补成产品事实。

## 9. 来源

### Beyond Compare 官方

- [Feature List](https://www.scootersoftware.com/kb/feature_compare)
- [Common Commands](https://www.scootersoftware.com/v5help/commandsbc.html)
- [Hex Compare Overview](https://www.scootersoftware.com/v5help/viewhex.html)
- [Text Compare Overview](https://www.scootersoftware.com/v5help/viewtext.html)
- [Folder Compare Overview](https://www.scootersoftware.com/v5help/viewdir.html)
- [Screenshot Gallery](https://www.scootersoftware.com/home/gallery)

### Qt 官方

- [Model/View Programming](https://doc.qt.io/qt-6.8/model-view-programming.html)
- [Threads and QObjects](https://doc.qt.io/qt-6.8/threads-qobject.html)
- [Drag and Drop](https://doc.qt.io/qt-6/dnd.html)
- [High DPI](https://doc.qt.io/qt-6/highdpi.html)
- [Fetch More Example](https://doc.qt.io/qt-6.8/qtwidgets-itemviews-fetchmore-example.html)

### 开源项目和 Skill

- [WinMerge](https://github.com/WinMerge/winmerge)；GPL-2.0
- [KDiff3](https://github.com/KDE/kdiff3)；GPL-2.0
- [Meld](https://github.com/GNOME/meld)；GPL-2.0
- [Replica Skill](https://github.com/Jakeschincariol/replica-skill)；MIT；本次浅克隆提交 `77c9436fb3d18c3d58169efb8caf4fe906b0dc51`
- [Native Feel Skill](https://github.com/yetone/native-feel-skill)；MIT；只作方法参考，不采用其 WebView/Node/Rust 技术栈
- [Reverse Skills](https://github.com/P4nda0s/reverse-skills)；MIT；安全/二进制逆向，不作为 GUI 架构依据
