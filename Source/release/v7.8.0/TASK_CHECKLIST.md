# v7.8.0 L2 发布验收清单

- [x] Phase 0 基线锁定：锁定 v7.7.1 5 万文件/侧性能基线（`3.455s` / `54.13 MiB`）与四轨接口契约
- [x] Phase 1 四轨并行开发：
  - Track A：Win32 `FindFirstFileExW` 扫描引擎 + `FolderScanCache` + PE 版本/NTFS 属性/软硬链接维度 + `FolderAdvancedFilterDialog`
  - Track B：`.pptx`/`.odt`/`.rtf` 提取 + DOCX 页眉页脚批注 + PDF 坐标布局重排 + 文本 `Unsorted` 乱序对齐
  - Track C：静态 `libxls v1.6.4`（BSD-2-Clause，0 预编译二进制）`.xls` 只读支持 + 表格不重要列次要差异 + 无键乱序行对齐
  - Track D：纯 `libarchive` 单轨 + Windows CNG 加密 ZIP（ZipCrypto / AES-128/256）解密与提取 + 图像单通道与人眼感知色差容差
- [x] Phase 2 贯通与高压验证：零冲突合入四轨、`formatregistry`/`workflowrouter`/CLI/`scriptengine`/工作区白名单贯通、补齐 63 份官方上游测试集真实样本并捕获修复 PDF `BI/ID/EI` 内联图像缺陷（`66/66` 专项 + `1,518/1,518` 畸形 + `66/66` 配对 + `7/7` 大样本全绿）
- [x] 独立对抗审查清零：独立只读子代理定位 11 项发现（1 Critical + 6 Major + 4 Minor），全部修复并固化单测与增量 ASan 验证
- [x] 门禁与回滚必红：`gate.ps1 -Mode Full -OffscreenTests`（70/70 CTest、4/4 QmlLint、23/23 自检、26 棘轮/下限）、43/43 T1 MSVC ASan、`check_refactor_ledger.ps1 -Mode All`（21/21 清零）与 `RevertCheck` 回滚必红全绿
- [x] L2 清洁发版流水线：同步 5 处版本号为 `v7.8.0`（`20261225_171500`）、清空 `_build`/`_install` 洁净构建 + `audit_install.ps1` + Inno Setup 单文件封包 + `FormalAudit` + 干净 PATH CLI/GUI（100%/150% DPI）与真实样本复验
