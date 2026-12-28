# Compare 对比大师 v8.0.0 更新日志

构建号：`20261228_074000` · 发布日期：2026-12-28

## 临红线瘦身、除刺与 BC5 高频微操封顶（Batch 1）
- 将 12 个 `1,001–1,048L` 核心热点 `.cpp` 按高内聚职责拆至 `≤ 850L`，全仓 569 个生产 `.cpp` 实现 `OVER_900_CPP = 0`，补齐剩余 `*SessionState` 强类型会话编解码并清零过期归档只读文案与交互断点。
- 落地 BC5 高频微操：文件夹右键一键排除扩展名/文件名/目录、一键仅展差异目录、显性目录快照工作流与树内归档操作；表格列头右键直配键列/忽略/不重要/容差；文本“框选标为不重要差异”与“仅在差异行内查找替换”。

## 树级三方结构化语义合并与 `git mergetool`（Batch 2）
- 补齐多文档 YAML（`---`）树形语义视图，落地 JSON / YAML（含多文档）/ XML / TOML / INI 树级三方语义合并引擎（键序无关、数组智能匹配、格式噪音免疫与注释保留回写）。
- 交付三方合并树节点级交互面板 `StructuredMergePanel`、CLI `--text-merge --structured` 与 `git mergetool` 阻塞/退出码集成（支持自动合并 `Ctrl+S` 直存、文件夹 4 参数回调与缺失 `$BASE` 兼容）。

## 百万行表格 UTF-8 Arena、`>64 MiB` 大文本流式采纳与 ZIP64 写回（Batch 3）
- 新增紧凑连续 UTF-8 字节池 `TableTextArena`，50 万 × 6 CSV 峰值估算内存压至 `97.34 MiB`（降约 86%），虚拟视口保持 `0.065 ms/帧`。
- 为 `>64 MiB` 分页虚拟文本画布引入行级 Piece Table 补丁层 `PagedTextPatch`，支持逐差异块左↔右采纳、256 步撤销/重做与后台流式原子写盘（严守原编码/BOM/换行符、无损预检与失败不毁索引不变量）。
- 产品化 `--cli-batch-stdin` JSONL 管道协议；新增原生 ZIP64 读写与自动升级写回；`>64 MP` 超大图流式支持翻转与 180° 旋转，90°/270° 友好降级并保留画布。

## 魔鬼边界终极压测与双路独立对抗审查（Batch 4）
- 新增 `test_devil_boundaries_core` 与 `test_devil_boundaries_shell` 永久套件，覆盖 52 轮大标签开合内存/GDI/USER/OS 句柄零泄漏、高频刷新/取消/关标签/拖入竞态、`>280` 字符超长路径、Emoji/CJK Ext-B、Win32 独占锁、只读/ACL 拒访目录与 NTFS 联接环。
- 根治 `QTabBar` `CloseButton` 每标签泄漏、`bincompare` 超长路径打开失败及独立对抗审查发现的全部 P0/P1 缺陷（UTF-8 BOM 注入、无损编码预检、`StructuredMergePanel` 与多文档 YAML UAF、`PagedTextIndex` 跨线程锁），双路复审 **GO（0 P0 / 0 P1）**。
