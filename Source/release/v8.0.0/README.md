# Compare 对比大师 v8.0.0（构建号 `20261228_074000`）

> 里程碑主题：**架构瘦身、BC5 高频封顶、代差双引擎（树级三方结构化语义合并 + 百万行表格 UTF-8 Arena & `>64 MiB` 大文本流式采纳写盘）与魔鬼边界终极稳健版（Batch 1–4 全量交付 + 双路独立对抗审查复审 GO · 0 P0 / 0 P1）**

## 核心能力与体验升级

1. **全仓临红线瘦身 + 除刺 + BC5 高频微操封顶（Batch 1）**：
   - 将全部 12 个贴近 `1,050L` 红线的核心 `.cpp` 高内聚拆至 `≤ 850L`，全仓 569 个业务 `.cpp` 实现 **`OVER_900_CPP = 0`**、249 个 `.h` 实现 **`OVER_300_H = 0`**，补齐全部剩余 `*SessionState` 强类型状态编解码与历史过时文案清零；
   - BC5 高频顺手微操全面封顶：文件夹右键一键排除扩展名/文件名/目录、一键仅展开含差异目录、目录快照显性工作流、树内归档操作优化；表格列头右键直配键列/忽略/不重要/容差；文本“框选一键标为不重要差异”与“仅在差异行内查找替换”。
2. **代差壁垒 #1：树级三方结构化语义合并 + 多文档 YAML + `git mergetool`（Batch 2）**：
   - 补齐多文档 YAML（`---`）树形语义视图，落地键序无关、数组智能匹配、格式化噪音免疫的树级 3-Way Semantic Merge 引擎（JSON / YAML 含多文档 / XML / TOML / INI）与注释/格式保留回写；
   - 交付三方合并页树节点级采纳/撤销/重做面板 `StructuredMergePanel`、CLI `--text-merge --structured` 及 `git mergetool` 阻塞退出码契约（含自动合并 `Ctrl+S` 直存、文件夹 4 参数合并回调与 Git add/add 缺失 `$BASE` 兼容）。
3. **代差壁垒 #2：百万行表格 UTF-8 Arena + `>64 MiB` 大文本流式采纳写盘 + ZIP64 写回（Batch 3）**：
   - 重构 `TableDifference` 为紧凑连续 UTF-8 字节池 `TableTextArena`（50 万 × 6 CSV 实测估算内存仅 **`97.34 MiB`**，较旧 `QStringList` 方案降约 **86%**，虚拟滚屏 **`0.065 ms/帧`** 远低于 `< 3 ms/帧` 红线）；
   - 为 `>64 MiB` 分页虚拟文本画布引入行级 Piece Table 补丁层 `PagedTextPatch`（支持逐差异块左↔右精确采纳、256 步撤销/重做、`std::mutex` 线程安全索引与后台 `AsyncTaskHost` 128 KiB 零重编码流式原子写盘，完整守护原 BOM/编码/换行符与写盘四重不变量）；
   - 产品化 `--cli-batch-stdin` 高速 JSONL 管道协议（支持 `{"id","args"}` 与 1 MiB 保护）；补齐原生 ZIP64 读写与自动升级写回；`>64 MP` 超高清图像流式支持水平/垂直翻转与 180° 旋转，90°/270° 友好降级并保留画布。
4. **魔鬼边界终极压测、真实缺陷根治与双路独立对抗审查（Batch 4）**：
   - 新增永久压测套件 `test_devil_boundaries_core` 与 `test_devil_boundaries_shell`：真实 Win32 窗口同窗连续开合 52 次大目录/2 MiB 文本/15k 行表格/1280×960 图像标签，实测 **GDI `23→23`、USER `47→48`、OS 句柄 `833→834`、存活堆 `13.27→13.67 MiB`、Widget `125→125` 零泄漏**；覆盖高频 `F5`/取消/关标签/拖入竞态、`>280` 字符超长路径、Emoji/CJK Ext-B、Win32 独占锁、只读/ACL 拒访目录与 NTFS 联接环；
   - 压测与双路独立对抗审查直接抓出并根治 `QTabBar` 默认 `CloseButton` 每标签 1 Widget 泄漏、`bincompare` 超长路径打开失败、`PagedTextPatch` UTF-8 BOM/无损预检/失败句柄恢复、`StructuredMergePanel` 与多文档 YAML 自赋值 UAF 等全部 P0/P1 缺陷，复审 **GO（0 P0 / 0 P1）**。

## 安装与运行

- **单文件安装程序（推荐）**：直接运行 `Compare_v8.0.0_Setup_x64.exe`（全简体中文安装/升级/卸载向导，默认当前用户安装免 UAC，支持首装可选勾选资源管理器右键菜单）。
- **绿色便携运行**：复制整个 `Compare/` 目录运行 `Compare.exe`（请勿单独复制 `.exe`）。
