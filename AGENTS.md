# Compare 对比大师 — 项目工程规则（V2）

> 定位：以“商业级零数据损坏、零已知高危 Bug、2026 现代流畅体验、高效率本地替代并超越 Beyond Compare”为核心的务实研发规范。产品展示名为 **Compare 对比大师**（可执行文件、CLI 与持久化契约保持 `Compare` 兼容）。

## 1. 六条防 Bug 工程铁律

1. **先清高危缺陷，再叠新功能**：任何已确认的 P0/P1 缺陷优先级高于新特性；修复每个 Bug 必须同步补一个能稳定复现该缺陷的自动回归测试。
2. **Qt 生命周期与并发安全**：
   - `QThread::finished` 回调中**必须先置空 `thread_ = nullptr`，再调用 `completed/failed` 或弹窗**（严禁在模态事件循环后再置空）。
   - 所有 `QThread` 子类析构函数必须 `requestCancel(); wait();`；`QWaitCondition::wakeAll()` 前必须持锁。
   - Model 重置必须先 `beginResetModel()` 再清空底层容器；Dialog 析构前先解绑视图 Model。
3. **原子写盘与路径安全**：
   - 文件落盘（Hex、文本、PDF、复制/移动）必须先写临时文件再原子提交，提交前校验外部修改快照；目标被占用时严禁误报成功。
   - 路径前缀包含判断必须兼容 Windows 驱动器根（如 `E:\` 不得拼成 `E://`）与大小写不敏感。
4. **64 位算术与解析器边界**：
   - 文件偏移、行数乘积、滚动条比例统一使用 `qint64`/`quint64`，禁止 32 位 `int` 相乘溢出。
   - 所有文件解析器（PE / Media / Archive / Registry / Table / Image）必须校验缓冲区边界、递归深度上限与解码体积上限，并配畸形样本测试。
5. **2026 用户向全中文界面与状态诚实**：
   - 所有面向用户的警告、错误、阻塞提示与命令行报错必须使用自然简洁的中文；底层系统/第三方诊断仅作中文说明后的补充。
   - **禁止向用户展示内部研发术语或过时自白**（如“尚未验证”“有界流式”“原子保存”“Qt 解码器”“工作台”等），界面与帮助只写用户真正需要知道的内容。
   - 操作失败或取消后的状态反馈不得被紧随的自动重比瞬间覆盖。
6. **轻文档、重代码、局部修改**：
   - 遵循 `karpathy-guidelines`：只做当前批次必要修改，保护 >100 GB 有界流式内存边界与现有持久化/CLI 契约。
   - **新增及本轮修改**的自定义标识符须简短清晰（1–3 个核心语义词），不做无关的整库历史重命名。
   - 根目录只保留 `AGENTS.md`、`ITERATION_PLAN.md`、`BUILD_FAILURE_LOG.md`、`README.md`；不往仓库堆积临时截图或流水文档。

## 2. Windows 与 PowerShell 7（`pwsh`）可靠性

- 统一使用 **PowerShell 7（`pwsh`）**，不再使用旧 Windows PowerShell 5.1 脚本。
- 构建、测试、QML lint、安装、审计和打包必须分开执行并检查各自退出码；任一步失败立即停止下游，查明根因并记入 `BUILD_FAILURE_LOG.md`，从受影响步骤重跑。
- 复杂 PowerShell 逻辑必须写入 `.ps1` 文件，设置 `$ErrorActionPreference = 'Stop'`，并用 `[ScriptBlock]::Create()` 校验语法后再执行；不得压缩成易被引号破坏的单行命令。
- 文本文件编码保持现有约定（`Compare.iss` / `.isl` 等保持 UTF-8 with BOM）。
- Windows 上使用 `rg` 时路径参数只能传真实文件或目录，配合 `--glob` 过滤。

## 3. 用户电脑边界

- 实窗测试仅操作本轮候选构建与测试进程；**不得修改 Windows 系统显示缩放或全局用户设置**，也**不得在未经明确同意前静默卸载或覆盖 `D:\software\Compare\` 的既有用户安装**。
- 不执行需要人工授权、登录或点击“允许”的门禁操作；联网调研优先用命令行或无需登录的公开官方资料。

- **竞品调研与超越原则**：优先参考 Beyond Compare 5 官方资料与成熟开源项目（WinMerge / Meld / KDiff3 / FreeFileSync / Difftastic）；必要时可对交互与行为做定向深入研究（含 REA 辅助分析），但产品源码与资源保持 100% 自研，且研究工具绝不进入产品构建或运行依赖。

## 4. 效率与速度平衡：分级精准验证（唯一规则出处）

> 核心原则：**严守安全底线，拒绝无效等待**。禁止“改几行就全量编译/全量跑测”，按改动影响面精确匹配最小闭环验证：

| 改动类型 | 编译策略 | 测试与实窗范围 |
| --- | --- | --- |
| **纯文档 / `.gitignore`** | 免编译 | **免测**（仅改 `Source/tools/*.ps1` 时跑 `Toolchain` 静态校验） |
| **纯注释 / 排版 / 文案微调**<br/>*（不改逻辑、信号槽、布局与 `objectName`）* | 随当前批次顺带增量编译确认过编即可 | **免跑 CTest、免跑实窗** |
| **批次内局部修复（单 `.cpp`/单模块测试）** | 攒齐本轮关联修改再编；仅编受影响目标 `--target <test> Compare`（通常数秒） | 只跑 `ctest -R "<对应模块>"`；**未改 UI 布局/控件/渲染时免跑实窗** |
| **L1 批次提交门禁（单模块）** | 复用 `_build` 增量 Release 构建（不清理 `_build`） | 跑本模块及直接调用方 CTest；仅当涉及界面交互/视觉改动时跑该页面 100%/150% 实窗（`stderr=empty`） |
| **L1 批次提交门禁（公共层）**<br/>*（改 `comparewindow` / `taskframework` / `CMakeLists.txt` / 跨模块公共头）* | 复用 `_build` 增量 Release 构建 | 跑全量 CTest + 受影响实窗与 `UiTest` 核心集 |
| **L2 里程碑发布（阶段收官统一执行一次）** | 清理 `_build` / `_install` 后全量清洁构建 | `Toolchain → Configure → Build → 完整 CTest → QmlLint → Install → 依赖审计 → 100%/150% 全量实窗` → `package_release.ps1`（`Stage → Publish → FormalAudit`，零 ZIP）→ 最终目录 clean-PATH CLI/GUI 实窗 → 更新 `LATEST.txt`、两份 README 与 Git Tag 并清理可重建目录 → **合并特性/发布分支回 `main`、清理已合并旧分支，并将 `main` 与所有版本 Tag 推送到远程仓库** |

- **批次合并节奏**：同批内算法/逻辑修复与回归单测一起编写完再统一编译验证；不在中间批次打安装包。
- **通过即提交**：L1 验收通过后立即 Git 提交并更新 `ITERATION_PLAN.md`。
- **发版必同步远程**：每次 L2 正式发版完成后，必须核查并合并待合入的本地/特性分支至 `main`、删除已合并的临时分支，随后执行 `git push origin main --follow-tags`（同步所有新提交与发布 Tag 至已配置远程），并确认 `git status` 干净且远端引用一致。
