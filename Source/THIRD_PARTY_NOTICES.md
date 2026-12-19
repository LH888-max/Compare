# 第三方素材说明

## Qt 6.8.3

- 来源：[Qt 6.8.3](https://download.qt.io/archive/qt/6.8/6.8.3/)
- 版权所有：The Qt Company Ltd. 及 Qt 贡献者
- 许可证：本运行包使用开源 Qt 动态库，相关模块按 GNU Lesser General Public License version 3 提供
- 用途：Qt Core、Core5Compat、GUI、Widgets、Quick/QML、QuickWidgets、Network、PrintSupport、SVG、Windows 平台、图片格式、样式和翻译运行库
- 链接方式：动态链接；Qt DLL 和插件作为独立文件随运行包提供
- 修改：本项目未修改随包分发的 Qt DLL 和插件

许可证原文：运行包内为 `licenses/Qt-LGPLv3.txt`。Qt 6.8.3 对应源码可从上述官方归档获取。

## Material Design Icons - `file-compare`

- 来源：[Pictogrammers/MaterialDesign](https://github.com/Templarian/MaterialDesign/blob/master/svg/file-compare.svg)
- 作者：Pictogrammers icon group
- 许可证：Apache License 2.0
- 用途：应用程序图标中的白色“文件对比”符号
- 修改：增加蓝绿渐变圆角背景、边框与阴影，并转换为 Windows 多尺寸 ICO

许可证原文：运行包内为 `licenses/Apache-2.0.txt`，也可查看 [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0)。

## QHexEdit2 - `Chunks` / `UndoStack`

- 来源：[Simsys/qhexedit2](https://github.com/Simsys/qhexedit2)，提交 `5b6b9f3b64805ed3614b9d6960bc4e8209d068e7`
- 版权所有：Winfried Simon，2010–2025
- 许可证：GNU Lesser General Public License 2.1 or later
- 用途：二进制文件的分块覆盖、插入、删除、撤销/重做和流式输出后端
- 本项目修改：增加修改字节计数、保留已打开输出设备、修正范围写入、检测短写、支持空文件插入和单步撤销的等长多字节覆盖；源文件中的修改处有标记

许可证原文：源码包内为 `src/third_party/qhexedit2/LICENSE.txt`，运行包内为 `licenses/QHexEdit2-LGPL-2.1.txt`

## QXlsx

- 来源：[QtExcel/QXlsx](https://github.com/QtExcel/QXlsx)，集成提交 `4e82d6c0726dcc39020cc5491d0de77f787c18ef`
- 许可证：MIT License
- 用途：读取 `.xlsx` 工作簿选定工作表并转换为 Table Compare 使用的 UTF-8 TSV 输入，以及保留多工作表与既有格式的 `.xlsx` 单元格/整行原位写回
- 本项目边界：支持合并单元格双模式（填充/锚点）与公式缓存值/公式文本双模式，不做实时公式重算；XLSX 包限制为 64 MiB，单工作表限制为 1,000,000 个单元格，不支持 `.xls`
- 本项目修改：仅调整 CMake 集成和调用适配，不修改 QXlsx 源码

许可证原文：源码包内为 `src/third_party/qxlsx/LICENSE`，运行包内为 `licenses/QXlsx-MIT.txt`
