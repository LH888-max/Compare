# Compare 对比大师 v9.3.0 更新日志

构建号：`20270102_150000` · 发布日期：2027-01-02

## 架构减法与历史包袱清零（Batch 0）
- 移除旧版静态右键菜单与 `--shell-*` 兼容链路（`explorerintegration.{h,cpp}` 及旧 `KeyValueStore` 包装）、历史配置迁移夹具（`test_config_migration` 及 8 个冻结文件）与二进制补丁 v1 兼容分支。
- 删除 `TextDetailBar` / `HexInspectorBar` 隐藏兼容镜像，收敛 `apptheme_qss.cpp` 4 重主按钮选择器为单一 `[primaryAction="true"]`，清零全仓零调用死符号、不可达图标别名与陈旧发版归档。

## 商业门面、安装器、深浅色、双语与全软件说人话（Batch 1）
- 升级 `Compare.iss`（`ShowLanguageDialog=no`、中英双语产品名、卸载可选保留或清除个人设置与会话）与 `AppxManifest.xml`（补齐 `en-US` 本地化资源）。
- 清零全仓 22 处失效样式属性、3 个裸内联弹窗与最后 3 处裸 `QCheckBox`；`ApplePrintPreviewDialog` 新增右侧 Apple 打印 Inspector 消灭深色模式纯白原生打印窗；`ToastWidget` 支持自动换行与关键告警持久化页内横幅。
- 根治浅色 / 深色 / 跟随系统动态切换（监听 Win32 `WM_DWMCOLORIZATIONCOLORCHANGED`、消除深色模式首帧闪白、全组件 `PaletteChange` 动态刷新）；默认语言改为 `"auto"`（跟随系统），全软件文案与三段式报错去黑话；新增表格删行二次确认防呆与首次启动极简 1 屏引导（`OnboardingDialog`）。

## 高频核心工作流 BC5 体验断点补齐（Batch 2）
- **统一实时文件/目录监听（`FileWatchService`）**：基于 Win32 `ReadDirectoryChangesW` + `OVERLAPPED` + IOCP + 防抖（目录树单句柄、空闲 0% CPU、关标签确定释放），贯通文本、三方合并、表格、二进制、图像与文件夹对比页的 `ExternalChangeBanner`，支持「无未保存改动时可选自动静默重载 / 有未保存改动时横幅提醒」双模式。
- **表格比较商业级体验升级**：所有改格、复制、增行与删行改为内存脏缓冲（`TableDirtyBuffer`，超 200 步撤销自动折算基底零丢弃 + 标签 `•` 脏标记 + `Ctrl+Z/Y` 含行删改撤回 + `Ctrl+S` CSV/XLSX 批量原子写盘 + 统一三选一未保存守护）；`TableCellDelegate` 与底部详情栏复用 `compareInlineText` 实现格内字符级差异高亮；`TableGridView` 支持点击列头虚拟化排序。
- **单侧只读锁与文本/二进制/图像微操**：文本、三方合并、二进制路径栏新增共享单侧只读锁；`TextMergePage` 接入底部 `TextDetailBar`；文本新增可视化书签列表浮层（`Alt+F2`）；`HexSearchBar` 补齐 `UTF-16LE` / `UTF-16BE` / 忽略大小写 / 两侧 `A+B` 查找，`HexInspectorBar` 补齐 `u64` / Windows `FILETIME` / `GUID`；图像新增独立 `ImageRegionController` 支持交互式「仅比选区 / 忽略遮罩 / 异尺寸缩放对齐」。

## 双语收口、离线帮助与独立对抗复审（Batch 3）
- 完成全仓 `5,800/5,800` 中英双语同步与 `sync_i18n.py --check` 零漏译校验；同步更新 14 份中英离线 `F1` 帮助文档、`CODE_MAP.md` 与 `TOOLS_GUIDE.md`。
- 前置独立对抗审查发现并全量清零 4 P0 + 7 P1（含 Inno Setup 6.7.3 卸载弹窗脚本修复、表格脏缓冲超限基底折算与双侧部分保存快照回收、全工作流只读锁旁路封堵、二进制两侧查找连续步进、表格排序态插入防覆盖表头、`ExternalChangeBanner` 实时通知忽略持久化与图像负偏移 ROI 坐标对齐），二次复审签收 **PASS（0 P0 / 0 P1）**。
