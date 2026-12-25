# v7.6.0 L2 发布验收清单

- [x] 弹出菜单与全站浮层重构：新增 `AppleProxyStyle`（实心蓝胶囊选中、纯白反白文本与图标、右对齐快捷键、1.5px 细箭头），`DialogFrameEventFilter` 接管全站 Win11 DWM 弹窗圆角、二级子菜单 `+6px` 间距、`QMessageBox`/`QInputDialog`/编辑器右键全中文化与自动主 CTA、Apple `QCalendarWidget`（单色箭头 + 柔和周末红 + `AppleCalendarDayDelegate` 圆角胶囊）
- [x] Plan A 顶栏菜单与全仓去旧规范：主页 7 项扁平可用菜单、工作页无助记符分类菜单且自动隐藏未激活父文件夹子导航项；清零全仓 Win95 `(S)(F)(E)(R)(V)(T)(H)(N)` 助记符、双箭头与粗黑三角；修复 `apptheme_icons.cpp` 选中态 SVG 重复 `fill` 导致 `?`/`i` 图标消失；深色主 CTA 纯白文字且满足 WCAG ≥ 4.5:1
- [x] 全工作页与全业务弹窗精修：修复设置 Tab 2/3/4 表格行高与裁剪、规则预设列表行高与深色复选框、补丁应用列宽、二进制报告 64 位偏移列、帮助页提示框与键盘图标、多标签溢出 `<`/`>` 滚动箭头、`QSplitter` 1px 发丝线、深色 `Toast` 与分段器对比度，以及 `TextMerge`/`FolderMerge`/`FolderSyncPanel`/`Registry`/`HexSearchBar`/`HexInspectorBar`/`TextFindBar`
- [x] 全表面真实桌面交互与 3 轮对抗视觉 QA：实时 `PerMonitorV2` 屏幕（`2560×1440`、`WorkingArea=2560×1368`、`150% DPI`）实跑 40/40 交互硬断言（菜单级联、分割条拖拽、窗口三档缩放、`Ctrl+滚轮` 放大缩小、日历与下拉展开、浅/深双主题热切）与 90 张浅/深双主题零遮挡截图，最终 0 P0 / 0 P1 全部过关
- [x] L2 门禁与正式发版：`gate.ps1 -Mode Full -OffscreenTests`（`63/63` CTest、`4/4` QmlLint、`403` 文件 `<=1200`、`191/191` 头文件 `<=300`、`22/22` 棘轮 `0/0`、`19/19` 自检、`Tests_QtAssertion_Floor=3307>=2847`、`Tests_RequireAssertion_Floor=2353>=1674`）；`RevertCheck`（`apptheme.cpp` 回滚必红 `8` / 恢复 `0`）；空树清洁构建 + 实窗 `63/63` CTest + `audit_install.ps1`（`213` 文件、`127,829,907` 字节）；Inno Setup 单文件封包、`FormalAudit`、clean-PATH 与 27/27 脏样本冒烟验证、清理构建目录与双远端推送
