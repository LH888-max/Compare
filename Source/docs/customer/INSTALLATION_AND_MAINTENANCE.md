# 安装、升级、回退与卸载

## 适用版本

本文适用于 Compare V4.02 的 Windows x64 便携目录版。软件作者为李昊。旧版如随 ZIP 交付，请使用该版自带说明。

## 系统与空间要求

- 仅提供 Windows x64 可执行程序；x86、Windows on ARM 原生 ARM64、Linux 和 macOS 均未提供正式包。
- 当前自动化、离屏 GUI 和打包工作流只证明本开发机 Windows x64 环境通过，正式 Windows 版本兼容矩阵仍未完成。首次交付到新系统时必须先执行本文件的冒烟测试。
- 复制前请按实际文件夹大小预留空间；升级并保留回退版本时需要两个完整运行目录。
- 二进制比较使用有界流式缓冲，不要求内存接近文件大小。默认每侧缓冲 64 MiB，但图像解码、三方文本合并和双栏文本编辑有各自的有界整体内存要求。
- CSV/TSV 和注册表外部排序的临时空间可能达到或超过两侧输入总大小。
- 修改、全部替换或文件夹复制会先创建临时文件；目标磁盘必须能够再容纳一个接近输出文件大小的临时副本。

## 首次安装

1. 从交付方取得完整的 `Compare` 文件夹；如提供了 `BUILD_INFO.txt`，可核对其中的 Compare.exe SHA-256。
2. 将整个文件夹复制到新目录，例如 `D:\Tools\Compare_V4.02`。本版不提供也不需要 ZIP。
3. 保持 `platforms`、`imageformats`、Qt DLL、VC++ 运行库和 `licenses` 等内容与 EXE 的相对位置不变。
4. 双击 `Compare.exe`。若 Windows 阻止未知来源程序，只在确认哈希和交付来源后按组织安全流程放行。
5. 打开“帮助 → 关于 Compare”，核对版本、构建号、作者李昊和 Windows x64。
6. 用两个很小的已知文件分别执行一次“相同”和“不同”比较，再导出一次报告。
7. 需要客户大文件证据时，先按 `docs/customer/CUSTOMER_300GB_TEST_GUIDE.md` 用小文件验证 `CompareLargeFileValidation.exe` 和 `validation` 脚本；不要直接从未验证的命令开始处理客户目标文件。

## 可选的资源管理器右键菜单

V3.65 起可为当前用户安装文件和文件夹的经典右键菜单，无需管理员权限。在完整的 Compare 目录中使用 PowerShell 7：

```powershell
pwsh -NoProfile -File .\tools\manage_explorer_integration.ps1 -Action Install -ExecutablePath .\Compare.exe
pwsh -NoProfile -File .\tools\manage_explorer_integration.ps1 -Action Audit -ExecutablePath .\Compare.exe
```

安装后先右键一个项目选择“Compare：选择为左侧”，再右键同类型的另一个项目选择“Compare：与已选左侧比较”。文件只能与文件比较，文件夹只能与文件夹比较。Windows 11 中经典命令位于“显示更多选项”；本版不包含新式顶层菜单。

脚本只写入 `HKEY_CURRENT_USER\Software\Classes` 下 Compare 自有的四个 verb，不安装驱动、服务或 COM DLL。所有脚本错误和应用阻塞提示均为中文。

## 便携运行边界

- 默认便携运行不安装驱动、服务、浏览器组件或 COM 扩展；只有用户主动运行上述 PowerShell 7 脚本时才增加当前用户经典右键菜单。
- Compare 使用当前用户 `QSettings` 保存主题、窗口、工作区和已选择左侧项目等配置；不会写入机器级注册表。
- `.reg` 功能只读取用户选择的注册表导出文件，不连接或修改本机注册表。
- 报告、会话、诊断报告和修改后的文件只在用户明确选择保存或复制后写入。

## 升级

1. 不要覆盖正在使用的旧目录；把新版本的完整文件夹复制到带版本号的新目录。
2. 校验新版本哈希并执行首次安装中的冒烟测试。
3. 旧 `.bfcsession` 只能作为路径与参数入口；载入后必须重新比较，不能把旧结果当作新版本验证。
4. 确认新版本满足需求后再更新桌面快捷方式。至少保留上一正式版本，直到客户测试结束。
5. 若已启用右键菜单，在新目录完成冒烟测试后重新执行 `Install` 和 `Audit`；这会把 Compare 自有命令安全更新到新 `Compare.exe` 路径。

## 回退

1. 关闭新版本及其所有比较子窗口，确认没有后台比较、复制、替换或保存任务。
2. 重新运行上一正式版本目录中的 EXE；不要把两个版本的 DLL 混在同一目录。
3. 用同一小型冒烟数据复核相同/不同结果。
4. 若问题只在新版本出现，按 `SUPPORT_AND_FEEDBACK.md` 提交两个版本号、诊断报告和最小复现数据说明。
5. 若要连同右键菜单回退，在旧目录重新执行资源管理器脚本的 `Install` 和 `Audit`，确认命令已指向旧版 EXE。

## 卸载

1. 关闭软件并确认没有正在写入的目标文件。
2. 若已启用右键菜单，删除运行目录前执行 `pwsh -NoProfile -File .\tools\manage_explorer_integration.ps1 -Action Uninstall`。脚本只删除 Compare 自有四个 verb，保留其他菜单项。
3. 删除对应的便携运行目录和用户自行创建的快捷方式。
4. 按用户自己的数据保留策略处理报告、会话、诊断报告和测试数据；软件不会替用户自动删除这些文件。
5. 外部排序正常结束时会清理自己的临时目录；异常断电或强制结束后，应在用户指定的排序临时位置检查名称以 `Compare_` 开头的遗留目录，确认没有任务运行后再人工处理。
