# v6.4.0 正式发布与验收清单

- [x] **v6.4.0-0（旧格式清零与 Shell 路径回退移除）**：废除 V1 `.bfcsession` 与 V1/V2 `.bfcworkspace` 双轨兼容；删除 `CompareWindow` 全部 `findChild` 路径回退并新增 `Shell_FindChildPath_Forbidden = 0/0` 守卫（同步 `.github/workflows/ci.yml` SHA-256）；重命名 `test_asynctaskhost.cpp`
- [x] **v6.4.0-1（架构插件化封口）**：下沉 `bfc_shell` ~716 行硬编码工作流描述/校验/标题至各模块 `workflowfactory` 注册表；删除 `folderoperation.cpp` 中 `formatVersion == 1` 旧日志兼容
- [x] **v6.4.0-2（壳层/主页 + 文本/文件夹核心交互重构）**：临时标签零伪脏标、中键关标签、`Ctrl+T`、全工作流主页自动记录与卡片去重；彻底删除 `TextEditDialog` 统一文本单模式实时编辑，修复高亮重绘误清差异与路径下拉重入竞争；修复文件夹右键复制方向 P0 反向缺陷并补齐真实右键回归与回滚必红测试
- [x] **v6.4.0-3（二进制/表格/图片/专业查看器交互齐平）**：Binary 首半字节视觉与编辑不跳回 Diff #0、Table 512 列/多选/保留滚动、Image 180ms 防抖实时预览与 800%/0–100% 卷帘、Archive 单右键菜单与全部 4 类查看器 `Ctrl+F`
- [x] **L2 清洁构建与门禁**：空树 `Toolchain (3.34s) → Configure (8.53s, A5+A6+SelfTest 14/14+Ratchet 17/17+LineCeilings 284 prod files / 0 legacy ceilings) → Release Build (497/497, 156.25s, HEADER_DEPENDENCIES_READY)`，`Tests_QtAssertion_Floor = 2867 >= 2847`，`Tests_RequireAssertion_Floor = 1688 >= 1674`，全部 15 条棘轮 `0/0`
- [x] **自动化测试、静态检查与回滚验证**：全量 CTest `55/55` 通过（`186.73s` real / `189.53s` preset）；`QmlLint` 通过（`3.07s`）；`Install` 产出 `211` 文件（`124,504,175` 字节），`audit_install.ps1` 零违规（`25` 直接依赖 / `19` app-local）；`RevertCheck` 回滚文件夹复制方向修复后 `test_foldercomparedialog` 必红、恢复必绿
- [x] **28 轮 100% / 150% 物理实窗回归**：主窗 `UiTest` 100%/150% 各 `55/55` 通过（`107.45s` / `100.86s`，`stderr=empty`）；全部 13 个 UI/Shell 测试可执行程序 100%/150% 共 `26/26` 轮全部通过（`stderr=empty`）
- [x] **正式封包与验机**：`package_release.ps1`（`Stage → Publish → FormalAudit`，零 ZIP）与最终目录 `Final_Releases/v6.4.0_20261214_155000/Compare` clean-PATH CLI/GUI 100%/150% 实窗验证
- [x] **发布收官与双远端同步**：更新 `Final_Releases/LATEST.txt`、两份 README、`ITERATION_PLAN.md`，清理 `_build`/`_install`/`_staging_*`，打 Tag `v6.4.0` 并推送双远端
