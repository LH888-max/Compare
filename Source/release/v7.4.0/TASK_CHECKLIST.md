# v7.4.0 L2 发布验收清单

- [x] v7.4.0-1: `apptheme` 深化 Token（`sidebar`/`segmentedTrack`/`edgeLight`/`edgeShadow`）；新增 `ToggleSwitch`/`SegmentedGroup`/`EmptyStateOverlay` 并登记 CMake；重绘 50 枚 SF Symbols 风格 SVG 图标；`42px` 一体化顶栏 + 悬浮圆角胶囊 Tab + 胶囊搜索；修正 QSS 同优先级问题实现无边框工具栏；去 Fluent `3px` 左侧蓝条与折耳；`15–16px` 纤细概览条；`Segoe UI Variable Text` + 雅黑回退字体层级
- [x] v7.4.0-2: `CmdPalette` `SpotlightItemDelegate` 浮层；`SettingsDialog` macOS 系统设置（独立灰侧栏 + `groupHeader` + `unifiedGroup` + `ToggleSwitch` + 主题/强调色分段器）；`HelpDialog` 现代排版并修复 CSS 模板 `%3`/`%9`；清零全仓 `QGroupBox` 与死 CSS，统一 7 个业务弹窗
- [x] v7.4.0-3: QML 主页 4 文件明暗反转层次（`sidebar` + `surface`），去 12 色彩虹方框墙（4 蓝系核心卡 + 4×2 Unified 细线面板，`1380×860` 一屏完整无裁切），优化副标题防两字孤行，通过 `4/4 qmllint`
- [x] v7.4.0-4: 五大核心工作流（`text`/`folder`/`table`/`binary`/`image`）全面接入 `SegmentedGroup` 与线性 Chevron（清零全部 7 处原生 `Qt::RightArrow`）；统一 `A` 蓝 / `B` 灰徽章；图像 `appleInspector`；文本 `HH:mm:ss` 时间戳；表格 `sourceInfoLabel` `stretchFactor(1)` 防挤压；严格守住 `textcomparedialog.cpp=1199` / `textmergedialog.cpp=1181` / `textcomparewidgets.cpp=1177`
- [x] v7.4.0-5: 四大查看器收官（隐藏归档平铺视图多余 `archiveTreeActionBar`）；三轮浅/深双主题动态 `PerMonitorV2` 实窗截图独立审计 PASS（0 P0）与 BC5 同屏对照；EXIF 图像像素差异真值核验一致（`2,058,629 / 2,160,000 = 95.31%`）
- [x] L2 门禁与封包验收: `gate.ps1 -Mode Full`（`63/63` CTest、`4/4` QmlLint、`401` 文件 `<=1200`、`190/190` 头文件 `<=300`、`22/22` 棘轮 `0/0`、`19/19` 自检）；`RevertCheck`（`apptheme_qss.cpp` 回滚必红 `8` / 恢复 `0`）；空树清洁构建 + `audit_install.ps1`（`213` 文件、`127,749,523` 字节）；clean-PATH `--cli-version`、`27/27` 畸形脏样本零崩溃、`25` 轮实窗启停压测（`avgWsMB=258.9`、`maxWsMB=309.5`、`maxCloseMs=210`、`stderrNonEmpty=0`）；Inno Setup 封包、`FormalAudit` 与双远端同步
