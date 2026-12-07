# v6.0.0 正式发布与验收清单

- [x] **v6.0.0-0**：全库三路遗留审计与清理、12 个 `QThread` 析构安全、Hex 紧凑 16 列排版与全局 `Ctrl+滚轮` 缩放、快捷键与差异调色盘接通、SemVer 2.0 统一（提交 `0109b3b`）
- [x] **v6.0.0-1**：JSON / XML / INI 结构化配置预处理比较 + 自动识别 + 畸形安全回退（提交 `e4fce08`）
- [x] **v6.0.0-2**：两方文本直发合并输出 + 空基准两方合并引擎 + 源窗格选区级局部采纳（提交 `7bd8c88`）
- [x] **v6.0.0-3**：主窗几何记忆与多屏安全校验、文本比较差异调色盘、GPLv3 `LICENSE`、`CONTRIBUTING.md`、GitHub Actions Windows CI（提交 `da72f38`）
- [x] **v6.0.0-4**：本机 4 GB 非稀疏流式（`6.56 s` / `624.6 MiB/s` / `258.4 MiB` 峰值 / `36 ms` 取消）与 5 万文件/侧目录树（快速 `5.14 s` / `9,738 files/s`，精确 `11.54 s` / `4,334 files/s` / `9 ms` 取消）实测刷新 `PERFORMANCE_BASELINE.md`
- [x] **L2 清洁构建**：空树 `Toolchain → Configure (4.7s, A5 6 层守卫) → Release Build (348/348)`
- [x] **自动化测试**：全量 CTest `48/48` 通过（`120.51s`）
- [x] **QML 静态检查 & 安装审计**：`QmlLint` 通过，`Install` 产出 `211` 文件（`123,548,268` 字节），`audit_install.ps1` 零违规
- [x] **100% / 150% 实窗回归**：主窗 `UiTest` 各 `54/54` 通过（`101.14s` / `83.04s`，`stderr=empty`），文本比较与合并 `WidgetTest` 100%/150% 全部通过（`stderr=empty`）
- [x] **正式封包与审计**：`package_release.ps1`（`Stage → Publish → FormalAudit`，零 ZIP）与最终目录 clean-PATH CLI/GUI 实窗验证
- [x] **发布收官与远端同步**：更新 `LATEST.txt`、两份 README、`ITERATION_PLAN.md`，清理 `_build`/`_install`/`_staging_*`，打 Tag `v6.0.0` 并推送 GitHub 与 Gitee 双远端
