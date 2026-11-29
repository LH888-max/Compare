# A4 Windows 实窗倍率（2026-11-29）

验收单位是候选窗口的实际 device pixel ratio（DPR），不是环境变量的字面值。Qt 6.8 的 [High DPI / QT_SCALE_FACTOR](https://doc.qt.io/qt-6.8/highdpi.html#qt-scale-factor) 将环境倍率与平台原生倍率相乘；读取的是 [QWindow::devicePixelRatio()](https://doc.qt.io/qt-6.8/qwindow.html#devicePixelRatio)，不是截图宽度的猜测。

验证器在独立 pwsh 中先启用 [PerMonitorV2](https://learn.microsoft.com/en-us/dotnet/api/system.windows.forms.application.sethighdpimode)，将一个不可见的 Form 句柄定位在主屏，读取 [DeviceDpi](https://learn.microsoft.com/en-us/dotnet/api/system.windows.forms.control.devicedpi) 和同屏物理工作区，再令子进程的 Qt 倍率为 `目标 DPR × 96 / 原生 DPI`。不改变桌面设置。命令行资料核对见本轮 `dpi_refs.log`；独立 Win32 枚举见 `20261129-180418-164-ScreenMeasure.log`。

本机原生 144 DPI，物理工作区 2560×1368：150% 时可用约 1707×912；200% 时仅 1280×684。200% 的 760×520 和最大化不能替代 1200×720 或整组 1200×760。保留独立窗口实测和每档状态；宿主跳过不是通过。

### 让另一台 Windows 桌面使用同一候选

Qt 6.8 的 [qt.conf 路径规则](https://doc.qt.io/qt-6.8/qt-conf.html#overriding-paths)允许把配置放在应用 EXE 旁，并用绝对 `Prefix` 指向已有的安装目录。现场辅助脚本只在每次测试的新目录中放测试 EXE、匹配的 Qt6Test.dll 和 qt.conf，不改候选安装树。其余 Qt DLL、平台插件、QML 均应来自候选；沿用原来的 verify_runtime.ps1、完整默认用例、干净 PATH 和实际 DPR 断言。测试本身不需要在验收桌面重新编译。

本机[已加载模块采样](file:///D:/software/BinaryFileComparer_Evidence/V4.02_20261129_192657/candidate/20261129-191731-359-FieldModules.log)用 [.NET Process.Modules](https://learn.microsoft.com/en-us/dotnet/api/system.diagnostics.process.modules)读取本轮实际运行的主窗测试进程；记录含 Qt6Test、Qt6Core、Qt6Gui、Qt6Qml、qwindows.dll 和多个 QML 插件的完整路径。该时点未采到来自 C:\Qt 的模块，不能据此推断未接通的第二台机器已经运行过测试。
