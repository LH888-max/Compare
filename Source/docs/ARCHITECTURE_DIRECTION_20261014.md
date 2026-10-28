# Compare 后续迭代架构方向

日期：2026-10-14  
状态：架构方向文档；本文只定义长期约束，本身不修改生产代码。  
适用范围：当前本地文件比较、合并、同步和结果浏览产品。

本文用于给后续迭代定方向。它描述长期有效的责任边界、数据流、迁移顺序和文档规则，不代替某一版本的测试记录，也不把计划内容当成已实现功能。

## 1. 这份文档解决什么问题

当前项目已经有任务框架、公共 Shell、会话/工作区、多个比较页面和多种结果模型，但这些部分仍存在两套或多套并行路径：

- `CompareWindow` 同时承担主窗口、Binary/Hex 页面、会话、工作区、拖放、动作和任务协调。
- `workflowux` 已经有 `CompareShell`，但部分页面仍自己创建菜单、路径栏和状态栏，Shell 主要通过对象名和动态属性登记页面结构。
- Binary、Text、Folder、Table、Image、Archive、PE、Media、Registry 等页面各自持有 `QThread` 和取消变量。
- `taskframework` 有统一接口，但当前生产路径还没有完全由它拥有任务生命周期、取消来源和结果语义。
- 结果 sink 仍暴露全量读取接口，分片结果的范围查询还会从文件头开始扫描。
- `bfc_core` 把算法、任务、窗口、页面、第三方库和平台入口放在同一个构建目标中，构建系统不能约束依赖方向。

因此后续架构工作的目标不是拆文件数量，而是建立唯一的责任所有者和唯一的数据流：

> 用户输入进入类型明确的会话模型；会话提交类型明确的任务请求；任务产生可取消、可观察、可恢复的结果；视图只读取有限范围的结果。

## 2. 当前基线和保留原则

当前代码仍以既有比较算法、编辑保护、文件操作安全边界和工作区兼容为回归基线。架构迭代遵循以下原则：

1. 先改变责任归属，再改变实现细节。一个版本只迁移一条可以端到端验证的纵向路径。
2. Binary、Text、Folder、Table 等已有算法先保持结果语义。算法更换必须有独立的正确性、性能和内存目标，不和界面迁移捆绑。
3. 现有页面可以通过适配器接入新边界，但适配器必须有退出条件；不能把兼容层永久保留成第二套生产路径。
4. Qt Widgets 继续承载高密度比较工作区，QML Home 继续作为入口。当前没有切换 GUI 技术栈的理由。
5. 64 位偏移、固定读取缓冲、有界缓存、取消和中文用户错误是所有大数据路径的共同约束。
6. 远程、FTP、SFTP、VFS 和版本控制仍不属于当前产品范围，不因为架构重整而扩展范围。

## 2.1 研究环境与产品实现环境边界

REA/Ghidra/JDK 只用于 Beyond Compare 的静态分析、运行时观察、函数级证据整理和行为矩阵建立。它们属于研究旁路，不属于 Compare 的产品实现栈。

Compare 产品继续使用以下固定实现栈：

- C++20；
- Qt 6.8.3（MSVC 2022 x64）；
- Visual Studio 2022 / MSVC v143 x64；
- CMake + Ninja；
- PowerShell 7 作为 Windows 构建、测试、安装和审计脚本入口。

Java、Ghidra、REA、Python 和 Node.js 不得成为 `Compare.exe` 的编译时、运行时或正式发布依赖。Java 可以存在于用户级 REA 环境中，但 Compare 的 CMake、MSVC、Qt、CTest 和正式运行树不得依赖 `JAVA_HOME`、`JDK_HOME` 或 Java 命令。

每轮对标迭代固定遵循：

```text
REA 定向取证
→ Beyond 行为和证据矩阵
→ Compare 当前源码、测试和发布状态审查
→ 冻结唯一主目标
→ 使用 C++/Qt 实现
→ 独立执行构建、测试、实窗和发布门禁
```

REA 证据只能证明 Beyond 的行为线索或本机观察结果，不能直接证明 Compare 已实现，也不能替代 Compare 自身测试、实窗验证、客户数据验证或正式发布证据。已有逆向报告可以复用；每轮只补齐当前目标缺少的证据，不重复进行无目标的全量逆向。

## 3. 目标架构

```text
Compare.exe / 命令行 / Explorer 入口
                 │ 组装、启动、退出
                 ▼
Application 组装层
  MainWindow · SessionController · DropRouter · WorkspaceService
                 │ typed request / command / state snapshot
                 ▼
UI Shell 与 Workflow Page
  CompareShell · BinaryPage · TextPage · FolderPage · ...
  Shell 拥有公共动作、路径/信息、状态/进度和正文插槽
                 │ WorkflowRequest / TaskHandle / ResultView
                 ▼
Execution 任务层
  TaskService · TaskHandle · Scheduler · Cancellation · Progress
                 │ CompareRequest / ResultSink / terminal event
                 ▼
Domain 与 Algorithm
  CompareOptions · DifferenceRange · MergePlan · CompareAlgorithm
  Binary · Text · Folder · Table · Image · Archive · PE · Media · Registry
                 │ FileReader / ResultStore / Persistence interfaces
                 ▼
Infrastructure
  本地文件读取 · 临时目录 · 分片文件与索引 · 会话/工作区存储
  Windows 集成 · QXlsx/其他格式适配 · 日志和诊断
```

依赖只能向下：入口可以依赖 Application 和 UI；UI 可以依赖 Application 的接口和 ViewModel；Application 可以调用 Execution、Domain 和 Infrastructure 接口；Domain/Algorithm 不依赖 QWidget、QDialog、QMainWindow 或具体 UI 控件；Infrastructure 不反向调用页面。

允许下层使用必要的 Qt Core、容器和文件 API。目标是明确依赖，不是为了追求“纯 C++”而机械重写稳定代码。

## 4. 每个对象只能有一个主要责任

| 对象 | 负责 | 不负责 |
| --- | --- | --- |
| `MainWindow` | 主窗口、当前会话选择、窗口级菜单和关闭流程 | 执行比较、扫描页面控件、保存算法结果 |
| `CompareShell` | 一个会话的公共菜单、动作、路径/信息区、状态/进度区、正文插槽 | 读取算法细节、直接操作文件、判断业务类型 |
| `WorkflowPage` | 工作流正文、专属编辑控件、能力声明和页面级命令 | 创建第二套公共 Shell、持有跨页面任务、用对象名向主窗口回调 |
| `SessionController` | typed 输入、选项、dirty、选中范围、会话身份、任务代数、保存/恢复协调 | 扫描 QWidget 树、把控件对象名当持久化协议 |
| `DropRouter` | 把 Qt 拖放事件转换为 `DropRequest`，再得到 `DropDecision` | 修改页面控件、启动线程或直接执行比较 |
| `TaskService` | 任务句柄、队列、受限并发、取消 token、资源预算、终态和生命周期 | 创建 QWidget、决定页面布局、保存窗口设置 |
| `WorkflowAdapter` | 将某一工作流的 typed request 转成 Domain/Algorithm 可执行请求，并把结果映射为 ViewModel | 复制任务状态机、创建独立取消变量、持有页面指针 |
| `ResultStore` / `ResultReader` | 追加差异、统计和索引，按偏移/序号读取有限范围 | 默认返回全量结果、把结果转成 QWidget |
| `WorkspaceStore` | 版本化会话/工作区序列化、迁移和校验 | 通过 `findChild` 直接写页面控件 |
| `FileOperationService` | 原子保存、外部变化检查、复制/同步安全边界 | 直接改变比较结果或页面状态 |

对象名可以继续用于 QtTest、可访问性和调试定位，但不能再作为生产业务路由、任务分派或工作区字段的唯一依据。

## 5. 关键数据流和状态约束

### 5.1 输入和会话

```text
鼠标/键盘/命令行
      ▼
DropRequest / OpenRequest
      ▼
DropRouter / EntryAdapter
      ▼
WorkflowRequest（文件、文件夹、三方输入、选项）
      ▼
SessionController
      ▼
CompareShell + WorkflowPage
```

路径侧别、文件类型和工作流类型在请求对象中表达。新建空会话、主动打开保存会话、自动保存会话和 Explorer 启动参数是不同的请求来源，不能依赖“当前控件里碰巧留下的文本”来区分。

### 5.2 任务

每次执行都有不可复用的 `TaskId`，并绑定创建时的 `SessionId` 和 `Generation`：

```text
Created → Queued → Running → Completed
                         ├── Failed
                         └── CancelRequested → Canceled
```

暂停/恢复只有在具体工作流确实支持时才加入状态机。任务层只发布结构化事件：状态、进度、错误、结果范围和终态；事件中不能携带 QWidget 指针。

取消只能有一个来源。页面关闭、切换会话或用户点击取消，都通过 `TaskHandle::requestCancel()` 进入同一个 token。worker 结束后，Application 层按 `TaskId + Generation` 检查事件是否仍属于当前会话；迟到结果直接丢弃，不能污染新会话。

### 5.3 结果

```text
固定读取缓冲 → 算法 → 差异区间/统计 → ResultStore
                                      ▼
                           稀疏索引 + 有界缓存
                                      ▼
                         ResultReader(offset/range)
                                      ▼
                              ViewModel → View
```

生产路径不允许通过 `readAll()` 或 `chunks()` 把整个结果重新装入内存。结果记录至少要能按结果序号、左右侧偏移或可见窗口定位；范围查询必须能定位到邻近分片，不能每次从结果文件头顺序扫描。

大文件预算包括读取缓冲、算法工作区、结果缓存、UI 可见缓存、排队消息和格式解码，不把某个 `reserve()` 计数当作进程峰值。每轮大文件验证同时记录 Private Bytes、Working Set、临时磁盘、首结果延迟和取消延迟。

## 6. 构建目标的最终方向

最终需要让构建系统可以阻止错误依赖。目标名称可以按现有工程风格调整，但依赖关系应保持如下形状：

```text
bfc_domain          （数据契约、选项、结果、错误）
        ▲
bfc_algorithms      （Binary/Text/Folder/Table 等算法）
        ▲
bfc_execution       （TaskService、worker、ResultStore 接口）
        ▲
bfc_infrastructure  （文件、分片、会话、格式和 Windows 适配）
        ▲
bfc_application     （会话、工作区、入口协调、工作流适配）
        ▲
bfc_ui              （Shell、Page、Model/View、QML Home 适配）
        ▲
Compare / tests
```

这不是要求下一次就把所有源文件搬完。迁移顺序应是先建立 target 约束，再把一条已经迁移的路径放入正确 target。任何新算法测试至少应能在不链接 Widgets/QML 的目标上构建。

## 7. 迁移顺序

后续版本不再以“V4.02 继续加几个界面功能”作为架构方向，而以以下架构阶段为主目标。实际版本号在上一阶段形成可发布证据后再绑定。

| 阶段 | 唯一主目标 | 完成判据 |
| --- | --- | --- |
| A0 | 文档和基线收口 | 当前发布状态、当前分支、版本号和证据边界一致；旧文档标为历史，不再互相覆盖 |
| A1 | Binary/Hex 的 Shell 与会话所有权 | 一个真实 Shell 拥有公共动作/路径/状态；Binary 页面通过 typed contract 与 Application 通信；该路径不新增业务 `findChild`/`invokeMethod` |
| A2 | Binary 任务所有权统一 | GUI 和 CLI 使用同一请求/选项；一个 TaskService、一个取消 token、一个终态；切换/关闭/重开不会串任务；旧 Binary 独立线程路径退出生产入口 |
| A3 | Binary 结果有界查询 | 增量 ResultStore、持久化分片、稀疏索引和范围读取；生产路径没有全量结果回载；大文件、取消、磁盘不足和恢复有证据 |
| A4 | 逐类迁移既有页面 | Text、Folder、Table，再到其他页面，逐页复用 Shell/Application/Task/Result contract；每迁移一类就删除该类重复外壳和旧状态路径 |
| A5 | 构建边界和兼容层清退 | Domain/Algorithm 测试不链接 UI；第三方库只留在适配目标；旧工作区可恢复；兼容层有明确删除清单 |
| A6 | 视觉和交互验收 | 菜单、路径、正文、状态、键盘、DPI、空态、运行、取消、失败、完成按工作流逐项验证；截图只作为辅助证据 |
| F | 功能深度扩展 | 架构阶段通过后，再按一个具体用户任务扩展格式、归档、合并/同步和高级规则；每版仍只锁定一个主目标 |

当前主线已经进入 **A4 Text 页面逐类迁移**；A0、A1、A2、A3 已形成 V4.01 正式发布基线。A4 完成后进入 A5 构建边界和兼容层清退。A4 执行期间，新增格式和新增工作流继续冻结；阻塞性缺陷、安全修复和证据补齐可以单独进行。

## 8. Markdown 文档的职责和优先级

以后保留 Markdown 驱动迭代，但要让每类文档只有一个职责。优先级如下：

1. `AGENTS.md`：仓库规则、验证方式和用户边界。它不描述产品功能完成度。
2. `Source/docs/ARCHITECTURE_DIRECTION_20261014.md`（稳定后可改名为 `ARCHITECTURE_DIRECTION.md`）：长期架构方向、层次、所有权、阶段和不可违反的约束。架构决策变化时修改这一份。
3. `ITERATION_PLAN.md`：当前阶段、版本顺序和唯一主目标。它只引用架构阶段和迭代记录，不重新复制整套架构。
4. `Source/docs/iterations/<iteration-id>.md`：单轮记录，固定包含“范围、假设、研究事实、设计决定、改动边界、验收矩阵、实际证据、未完成项”。一轮只保留一份主记录。
5. `Source/docs/research/` 下的研究记录：只有当外部产品行为、Qt/Windows API、第三方依赖或许可证确实不明确时才新增；研究记录写事实、来源、未知项和取舍，不写“已实现”。
6. `BUILD_FAILURE_LOG.md`：只记录失败、根因、处理和重新验证结果，不作为功能计划。
7. 版本目录中的 `TASK_CHECKLIST.md`、`BUILD_INFO.txt` 和 FormalAudit：只记录候选包或正式包的实际证据；候选包不能写成正式发布。
8. `README.md` 和 `Source/README.md`：面向用户和维护者的当前快照，只在版本状态真正收口后更新。

### 状态同步规则

主记录状态按 `draft → planned → executing → implemented → released` 推进：

- `planned`：唯一主目标、范围、假设、验收矩阵和停止条件已经冻结；
- `executing`：生产代码或测试已经按冻结范围修改，执行证据正在收集；
- `implemented`：代码、专项测试和本轮要求的回归证据已经完成，但正式发布门禁可能尚未完成；
- `released`：完整发布门禁和发布材料一致性全部通过。

每次状态推进都必须在同一轮主记录写入实际命令、退出码、证据路径和未完成项，并同步 `ITERATION_PLAN.md` 的当前目标。只有 `released` 才能同步更新根 `README.md`、`Source/README.md`、版本目录和 `Final_Releases/LATEST.txt`；失败、跳过或宿主限制必须保留原始边界，不能自动折算为通过。

旧的 V3.xx/V4.xx 研究和状态文档继续保留作为历史证据，但文件头必须明确“历史资料，不作为当前迭代依据”。后续迭代不能通过复制旧状态文件再改几个勾选框来表示完成。

### 单轮主记录模板

每轮主记录至少回答以下问题：

```text
主目标：本轮只解决什么问题？
不变语义：哪些算法、文件格式、内存和安全行为必须保持？
当前证据：源码、测试、实窗和发布材料分别已经证明什么？
设计决定：所有权、接口、数据流和兼容层如何变化？
改动边界：明确列出允许修改和禁止触碰的目录/模块。
验收矩阵：每个目标对应哪个测试、日志或实窗证据？
失败处理：失败后停止哪些下游步骤，记录到哪里？
退出条件：什么证据齐全后才能进入下一阶段？
未完成项：明确写“未完成”，不能用历史证据代替。
```

计划、代码、测试和发布材料出现冲突时，按“实际源码和本轮证据优先于计划描述，FormalAudit 优先于候选包声明”的原则处理；历史文档不能覆盖当前状态。

## 8.1 每个主目标固定分成两个回合

后续每个架构或功能主目标都按“规划回合 → 执行回合”推进。两个回合可以对应两次对话、两次工作日或两个 Git 提交，但不能把它们混成一次边看边改的过程。

### 第一回合：规划回合

规划回合只做审查、取证、设计和文档更新，不修改生产代码、测试代码或发布目录。它需要完成：

1. 读取 `AGENTS.md`、根 README、`ITERATION_PLAN.md`、`BUILD_FAILURE_LOG.md`、`Source/README.md` 和上一正式版证据。
2. 对照 `ARCHITECTURE_DIRECTION_20261014.md`，确定本轮属于 A0、A1、A2 等哪个阶段。
3. 审查当前源码、测试和历史证据，明确“已经存在”“本轮要改”“本轮禁止触碰”和“尚无证据”的边界。
4. 更新本轮主记录，至少写清唯一主目标、假设、不变语义、改动文件范围、接口/数据流设计、验收矩阵、风险和退出条件。
5. 将主记录状态设为 `planned`。没有唯一目标、改动边界或验收矩阵时，规划回合没有完成。

规划回合可以运行只读搜索、静态审查和必要的事实核验；如果为了确认未知事实必须运行构建或测试，应把它记录为“规划阶段的基线证据”，不能将其当成执行回合已经完成。

### 第二回合：执行回合

执行回合只实现规划回合冻结的主记录：

1. 开始前核对当前 Git 基线和主记录的状态；主记录不是 `planned` 时不得直接进入实现。
2. 只修改主记录列出的源码、测试和证据文件；需要扩大范围时先停止实现，记录偏差，再回到新的规划回合。
3. 按验收矩阵逐项执行构建、专项测试、完整测试、实窗和发布门禁；失败后停止依赖该结果的下游步骤，并写入 `BUILD_FAILURE_LOG.md`。
4. 把实际改动、实际退出码、日志位置、未完成项和证据边界回填主记录，不能用计划中的 `[x]` 代替执行结果。
5. 将主记录状态设为 `implemented`、`blocked` 或 `released`。只有所有退出条件和正式发布门禁都通过，才能使用 `released`。

执行过程中发现的新需求、架构分歧或超出范围的缺陷进入下一次规划回合。只有安全问题、数据损坏或阻止继续验证的构建问题可以作为紧急修复插入当前执行回合，并在主记录中单独标记原因和范围。

### 两个回合之间的文档状态

```text
draft → planned → executing → implemented → released
                         └──────→ blocked
```

`planned` 表示计划已经冻结，`implemented` 只表示代码和专项验收完成，`released` 才表示完整发布门禁和材料一致性完成。版本号、`LATEST.txt` 和用户可见 README 只能在 `released` 阶段更新。

### Git 建议

规划回合可以形成一个只包含 Markdown 和研究证据的 `plan:` 提交；执行回合形成一个或多个实现提交，并在结束时把实际证据写回主记录。这样可以单独查看“当时计划了什么”和“最后实际做了什么”，也能在执行失败时保留原始计划。

## 9. 每个架构阶段的最低门禁

架构阶段不能只以“新增接口”“文件拆开”“旧测试通过”作为完成证据。至少要满足：

- 责任门禁：每个迁移对象有唯一所有者，旧路径已删除或有明确退出版本。
- 数据门禁：输入、任务、结果使用 typed contract；没有新增跨页面字符串路由。
- 生命周期门禁：取消、关闭、切换会话和迟到结果都有可重复测试。
- 资源门禁：小数据正确性通过后，按目标数据阶梯记录内存、吞吐、首结果、取消和临时磁盘。
- 回归门禁：既有比较结果、偏移语义、未保存保护、旧会话/工作区和中文错误不回退。
- 构建门禁：迁移目标能在正确的 CMake target 中独立验证，依赖方向没有被 UI 绕开。
- 发布门禁：Configure、Release Build、CTest、QML lint、Install、clean-PATH、实窗、Stage、Package、Audit、Extract、Publish、FormalAudit 全部实际通过后才更新 `LATEST.txt`。

## 10. 明确不采用的方向

- 不创建一个包揽所有页面差异的万能 `BaseCompareDialog`。
- 不引入没有需求支撑的插件平台、通用事件总线或全局单例状态中心。
- 不继续在新代码中用 `findChild`、`objectName` 或 `invokeMethod` 代替类型明确的接口。
- 不为了架构整洁重写已经有黄金数据和回归价值的比较算法。
- 不以候选包、历史测试日志或截图推断正式发布和客户大文件验证已经完成。

这份方向的判断标准是：后续每一轮都能说明“谁拥有它、数据从哪里来、任务何时结束、结果如何按范围读取、证据在哪里”，并且迁移一类页面后可以删除一类旧路径。

## 11. 本轮联网研究依据

GUI 行为和后续架构取舍以 [GUI_RESEARCH_20261014.md](D:/software/BinaryFileComparer_Releases/Source/docs/GUI_RESEARCH_20261014.md) 为本轮研究记录。该记录包含访问日期、官方 URL、可确认事实、开源项目观察、GitHub Skill 适用性、Screen/Flow/State 矩阵和未确认事项。

本方向因此采用以下经过资料支持的判断：

- 公共 Shell 需要拥有会话、标签、公共命令和当前 View 的命令集合；
- Text、Hex、Folder、Merge/Sync 的正文和状态模型不同，不能用万能页面基类抹平差异；
- Qt Model/View、按需取数、线程对象归属、拖放事件阶段和高 DPI 坐标必须作为独立技术边界；
- GUI 计划先记录 Screen/Flow/State，再进入 Shell、任务、结果和视觉 Token 的执行阶段；
- Replica Skill 只提供 clean-room GUI 取证方法，不改变 Compare 的 Qt/C++ 技术栈。
