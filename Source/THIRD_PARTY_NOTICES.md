# 第三方开源组件与素材说明

## Qt 6.8.3

- 来源：[Qt 6.8.3](https://download.qt.io/archive/qt/6.8/6.8.3/)
- 版权所有：The Qt Company Ltd. 及 Qt 贡献者
- 许可证：本运行包使用开源 Qt 动态库，相关模块按 GNU Lesser General Public License version 3 提供
- 用途：Qt Core、Core5Compat、GUI、Widgets、Network、PrintSupport、SVG、Windows 平台、图片格式、样式和翻译动态库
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

许可证原文：源码包内为 `src/third_party/qhexedit2/LICENSE.txt`，运行包内为 `licenses/QHexEdit2-LGPL-2.1.txt`。

## QXlsx

- 来源：[QtExcel/QXlsx](https://github.com/QtExcel/QXlsx)，集成提交 `4e82d6c0726dcc39020cc5491d0de77f787c18ef`
- 许可证：MIT License
- 用途：读取 `.xlsx` 工作簿选定工作表并转换为 Table Compare 使用的 UTF-8 TSV 输入，以及保留多工作表与既有格式的 `.xlsx` 单元格/整行原位写回
- 本项目边界：支持合并单元格双模式（填充/锚点）与公式缓存值/公式文本双模式，不做实时公式重算；XLSX 包限制为 64 MiB，单工作表限制为 1,000,000 个单元格；旧版 `.xls`（BIFF5/BIFF8）由下方静态编入的 `libxls` 提供只读对比
- 本项目修改：调整 CMake 集成与调用适配，并强化 `xlsxzipreader.cpp`/`xlsxzipreader_p.h` 为 64 KiB 分块真流式解压与单文件/总解压字节上限安全防护，抵御伪造 ZIP 头的压缩炸弹攻击

许可证原文：源码包内为 `src/third_party/qxlsx/LICENSE`，运行包内为 `licenses/QXlsx-MIT.txt`。

## xxHash (`v0.8.3`)

- 来源：[Cyan4973/xxHash](https://github.com/Cyan4973/xxHash)
- 许可证：BSD-2-Clause License
- 链接方式：纯源码静态编入（`bfc_xxhash`）
- 用途：文件夹快速内容摘要与行级高频哈希加速

许可证原文：源码包内为 `src/third_party/xxhash/LICENSE`，运行包内为 `licenses/xxHash-BSD-2-Clause.txt`。

## xdiff（取自 libgit2 `v1.9.0`）

- 来源：[libgit2/libgit2](https://github.com/libgit2/libgit2)（`deps/xdiff`）
- 许可证：GNU Lesser General Public License 2.1 or later（LGPL-2.1）
- 链接方式：纯源码静态编入（`bfc_xdiff`）
- 用途：工业级文本差异对齐引擎（Histogram + 缩进启发式 / Myers / Patience）

许可证原文：源码包内为 `src/third_party/xdiff/LICENSE`，运行包内为 `licenses/xdiff-LGPL-2.1.txt`。

## SQLite (`3.55.0` Amalgamation)

- 来源：[SQLite Official](https://www.sqlite.org/)
- 许可证：Public Domain（SQLite Blessing）
- 链接方式：纯源码静态编入（`bfc_sqlite`，零外部 `winsqlite3.dll` 依赖）
- 用途：SQLite 数据库（`.db`/`.sqlite`/`.sqlite3`）多表只读直开与表结构/数据对比

许可证原文：源码包内为 `src/third_party/sqlite/LICENSE`，运行包内为 `licenses/SQLite-Public-Domain.txt`。

## toml++ (`v3.5.2`)

- 来源：[marzer/tomlplusplus](https://github.com/marzer/tomlplusplus)
- 许可证：MIT License
- 链接方式：纯源码静态编入（`bfc_tomlplusplus`）
- 用途：结构化文本语义解析（TOML v1.0.0 标准兼容）

许可证原文：源码包内为 `src/third_party/tomlplusplus/LICENSE`，运行包内为 `licenses/tomlplusplus-MIT.txt`。

## RapidYAML (`ryml` `v0.16.0`)

- 来源：[biojppm/rapidyaml](https://github.com/biojppm/rapidyaml)
- 许可证：MIT License
- 链接方式：纯源码静态编入（`bfc_ryml`）
- 用途：结构化文本语义解析（YAML 1.2 锚点/别名/多文档解析）

许可证原文：源码包内为 `src/third_party/ryml/LICENSE`，运行包内为 `licenses/ryml-MIT.txt`。

## yyjson (`v0.13.0`)

- 来源：[ibireme/yyjson](https://github.com/ibireme/yyjson)
- 许可证：MIT License
- 链接方式：纯源码静态编入（`bfc_yyjson`）
- 用途：高性能 JSON / JSONL 语义解析与精确 64 位整数/浮点保真处理

许可证原文：源码包内为 `src/third_party/yyjson/LICENSE`，运行包内为 `licenses/yyjson-MIT.txt`。

## Lexbor (`v3.0.0`)

- 来源：[lexbor/lexbor](https://github.com/lexbor/lexbor)
- 许可证：Apache License 2.0
- 链接方式：纯源码静态编入（`bfc_lexbor`）
- 用途：WHATWG HTML5 标准 DOM 解析与表格提取

许可证原文：源码包内为 `src/third_party/lexbor/LICENSE`，运行包内为 `licenses/Lexbor-Apache-2.0.txt`。

## TagLib (`v2.3.2`) + utfcpp (`v4.0.6`)

- 来源：[taglib/taglib](https://github.com/taglib/taglib) · [nemtrif/utfcpp](https://github.com/nemtrif/utfcpp)
- 许可证：TagLib 采用 GNU Lesser General Public License 2.1（LGPL-2.1）与 Mozilla Public License 1.1（MPL-1.1）双许可；utfcpp 采用 Boost Software License 1.0（BSL-1.0）
- 链接方式：纯源码静态编入（`bfc_taglib`）
- 用途：MP3 / FLAC / WAV / Ogg Vorbis / Opus / WMA / AIFF / APE / WavPack 音视频元数据标签与内嵌封面解析

许可证原文：源码包内为 `src/third_party/taglib/LICENSE`、`COPYING.LGPL`、`COPYING.MPL` 及 `3rdparty/utfcpp/LICENSE`；运行包内为 `licenses/TagLib-LICENSE.txt`、`licenses/TagLib-LGPL-2.1.txt`、`licenses/TagLib-MPL-1.1.txt`、`licenses/utfcpp-BSL-1.0.txt`。

## libarchive (`v3.8.12`) + bzip2 (`1.0.8`) + xz / liblzma (`v5.8.5`) + Zstandard (`v1.5.7`) + LZ4 (`v1.10.0`)

- 来源：[libarchive/libarchive](https://github.com/libarchive/libarchive) · [bzip2](https://sourceware.org/bzip2/) · [tukaani-project/xz](https://github.com/tukaani-project/xz) · [facebook/zstd](https://github.com/facebook/zstd) · [lz4/lz4](https://github.com/lz4/lz4)
- 许可证：libarchive 采用 BSD-2-Clause License；bzip2 采用 bzip2 License（BSD 风格）；xz / liblzma 采用 0BSD / Public Domain；Zstandard (zstd) 采用 BSD-3-Clause License；LZ4 采用 BSD-2-Clause License
- 链接方式：纯源码静态编入（`archive_static`、`bfc_bzip2`、`liblzma`、`bfc_zstd`、`bfc_lz4`，零外部 `tar.exe` 依赖）
- 用途：ZIP / ZIP64（含 Zstd-ZIP 与 Windows CNG ZipCrypto / WinZip AES-128/256 加密包只读解密）/ TAR / TAR.GZ / TAR.BZ2 / TAR.XZ / TAR.ZST / ZST / LZ4 / 7z / RAR / GZ 跨格式单轨流式归档对比、安全提取与 TAR/TAR.GZ 写入

许可证原文：源码包内为 `src/third_party/libarchive/LICENSE`、`deps/bzip2/LICENSE`、`deps/xz/COPYING.0BSD`、`deps/zstd/LICENSE`、`deps/lz4/LICENSE`；运行包内为 `licenses/libarchive-BSD-2-Clause.txt`、`licenses/bzip2-LICENSE.txt`、`licenses/xz-0BSD.txt`、`licenses/zstd-BSD-3-Clause.txt`、`licenses/lz4-BSD-2-Clause.txt`。

## libxls (`v1.6.4`)

- 来源：[libxls/libxls](https://github.com/libxls/libxls)，发布标签 `v1.6.4`（提交 `34c7cc6da1c005c1385992c73529546b66838c78`）
- 许可证：BSD-2-Clause License
- 链接方式：纯源码静态编入（`bfc_libxls`，仅链接至 `bfc_infrastructure`，零 `libiconv` 与零外部 DLL 依赖）
- 用途：读取旧版 Excel `.xls`（BIFF5/BIFF8）多工作表、日期序列号/数字格式、合并单元格与 CP936/UTF-16LE 文本，提供只读表格对比
- 本项目修改：新增 `config.h` 与 `src/win_codepage.c` 以使用 Win32 `MultiByteToWideChar`/`WideCharToMultiByte` 原生转码替代 `libiconv`，并在 `xls_makeTable` 增加单工作表 1,000,000 单元格安全上限守卫以防畸形文件内存爆仓

许可证原文：源码包内为 `src/third_party/libxls/LICENSE`，运行包内为 `licenses/libxls-BSD-2-Clause.txt`。
