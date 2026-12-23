# v7.5.0 L2 发布验收清单

- [x] Round 1–4 实窗像素级对抗 QA 与 BC5 双边对照：动态 `PerMonitorV2` 读取本机屏幕（`2560×1440`、`WorkingArea=2560×1368`、`150% DPI`），覆盖主页/文本/文件夹/表格/图片/归档/命令面板/设置页浅深双主题，全部 P0/P1/P2 视觉硬伤 100% 清零并复拍验真
- [x] 底座与图标精修：`apptheme_icons` 新增 8 枚 SF Symbols 图标（共 58 枚）并修复 `QIcon::Selected` 纯白反色；`apptheme_qss` 根治滚动条白角块、双层框线、`:focus` 残留灰底与活动 Tab 黑线；`SessionTabBar` 修复空栏 `+` 号断层；`ResponsiveCommandBar` 100%/150%/200% DPI 适配与分隔符优先折叠；`PairedResultView` 接入 `EmptyStateOverlay` 并消除中缝冗余滚条
- [x] QML 主页重构：修正浅/深主题画布与浮卡明暗反转（`#F5F5F7`/`#FFFFFF` 与 `#1C1C1E`/`#2C2C2E`），4 核心卡升级 `114px` 呼吸浮卡与底影；DropZone 右侧新增 `快速命令 Ctrl+K` 主 CTA；会话轨升级 `44px` 双行条目；详情卡精简为单行底栏；`4/4 qmllint` 零警告
- [x] 业务页与查看器精修：文本语法高亮保留、`TextDiffGutter` 柔和桥接与深色左侧概览条白边彻底根治；文件夹路径栏 50%/50% 对齐 `⇄` 脊柱；表格 `ScrollPerItem` 根治首行裁切残影与滚条补偿消除右列切边；图片全量线性图标与 `16×16` 拾色块；归档消除 300px 右侧死白墙与列粘连；全站统一 `A`/`B` 徽章与 `IconId::Rules`
- [x] L2 门禁与封包验收：`gate.ps1 -Mode Full -OffscreenTests`（`63/63` CTest、`4/4` QmlLint、`401` 文件 `<=1200`、`190/190` 头文件 `<=300`、`22/22` 棘轮 `0/0`、`19/19` 自检）；`RevertCheck`（`textcomparewidgets.cpp` 回滚必红 `8` / 恢复 `0`）；空树清洁构建 + 实窗 `63/63` CTest + `audit_install.ps1`（`213` 文件、`127,786,899` 字节）；Inno Setup 单文件封包、`FormalAudit`、clean-PATH 验证、清理构建目录与双远端 Git 推送
