# v6.5.0 正式发布与验收清单

- [x] **v6.5.0-1（全库迭代欠账与高危缺陷清零）**：表格 512 列单一真源与无截断/TSV 复制/正确色标；二进制统一空隙绘制原语/书签/列头/无冲突快捷键；Shell 主页键盘打开、标签文件名与右键、全等宽字体、命名互斥锁双选、归档单次流式提取、图片像素级缩放与吸色、修复 P0 注册表 96 字截断写补丁及 P1 CLI 合并丢编码/内存比对漏语言
- [x] **v6.5.0-2（文本比较视觉连贯性与编辑手感跃升）**：视口裁剪差异连接桥与点击选块、全视口可见行高对比度字符级差异、后台异步差量刷新根除打字全屏闪烁、CRLF/LF 可视化标志、可点击差异总览条与软换行行高同步
- [x] **v6.5.0-3（三方文本合并引擎换血与 BC5 可视化消解）**：Myers/Patience 替换 64 行贪心窗口（含两方手工锚点）、输出窗格左/中/右来源归属条与沟槽点击采纳、三源窗格同步滚动/全篇差异着色/解除 1 MiB 截断/`Ctrl+F` 搜索/冲突汇总与先右后左采纳
- [x] **v6.5.0-4（文件夹“类资源管理器”核心引擎与交互跃升）**：目录行聚合子差异/文件数/字节数与着色、BC5 中央状态与同步方向脊柱列、多线程并发枚举比对与渐进式流式显示、子目录“设为基准文件夹”+ 面包屑、跨侧拖拽复制/移动、`F2` 原地改名、免重扫右键快捷排除及 `FolderMerge` 符号链接安全跳过/过滤规则/单遍三方读盘
- [x] **v6.5.0-5（跨批次独立对抗审计 + L2 清洁构建与门禁）**：独立只读审查清零 4 项 P1 与 2 项文案 P2 并补齐回归测试；空树 `Toolchain (4.59s) → Configure (11.76s, A5+A6+SelfTest 14/14+Ratchet 17/17+LineCeilings 300 prod files / 0 legacy ceilings) → Release Build (507/507, HEADER_DEPENDENCIES_READY)`，`Tests_QtAssertion_Floor = 2947 >= 2847`，`Tests_RequireAssertion_Floor = 1789 >= 1674`，全部 15 条棘轮 `0/0`
- [x] **自动化测试、静态检查与回滚必红验证**：预设 CTest `55/55` 通过（`208.41s` real / `211.34s` preset），`gate.ps1 -Mode Full -OffscreenTests` `55/55` 通过（`122.79s`）；`QmlLint` 通过（`3.38s`）；`Install` 产出 `211` 文件（`124,809,839` 字节），`audit_install.ps1` 零违规（`25` 直接依赖 / `19` app-local）；`RevertCheck` 回滚 `tablecomparedialog_ops.cpp` 与 `foldermerge.cpp` 均验证必红/恢复必绿
- [x] **本机性能基线复测（`PERFORMANCE_BASELINE.md`）**：4 GB 非稀疏二进制 `4.51 s`（`907.8 MiB/s`，峰值 `258.4 MiB`，取消 `24 ms`）；50,000 小文件/侧多线程目录树快速 `7.21 s`（`6,934.5 files/s`）、精确内容 `10.76 s`（`4,648.2 files/s`，取消 `18 ms`）
- [x] **28 轮 100% / 150% 物理实窗回归**：`test_comparewindow_ui` 100%/150% 各 `55/55` 通过（`143.97s` / `172.43s`）、`test_shell_e2e` 100%/150% 各 `18/18` 通过（`38.72s` / `38.61s`）、全部 12 个模块 UI 测试 100%/150% 共 `24/24` 通过，全部 `28/28` 轮 `stderr=empty`
- [x] **正式封包、clean-PATH 验机与双远端同步**：`package_release.ps1`（`Stage → Publish → FormalAudit`，零 ZIP）与最终目录 `Final_Releases/v6.5.0_20261216_110000/Compare` clean-PATH CLI/GUI 100%/150% 实窗验证；更新 `Final_Releases/LATEST.txt`、两份 README、`ITERATION_PLAN.md`，清理 `_build`/`_install`/`_staging_*`，打 Tag `v6.5.0` 并推送双远端
