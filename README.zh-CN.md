<div align="center">

# Compare 对比大师

**极致轻量、纯本地离线运行的 Windows 10/11 (x64) 文件、文件夹、文本、表格、二进制、图像、归档、PE、媒体与注册表对比、三方合并与同步工具。**

[English](README.md) | **简体中文**

[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Platform: Windows 10/11 x64](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0078D6.svg)](#安装与运行)
[![Built with C++20 & Qt 6](https://img.shields.io/badge/Built%20with-C%2B%2B20%20%2B%20Qt%206%20Widgets-41CD52.svg)](#从源码构建)
[![Offline & Zero Telemetry](https://img.shields.io/badge/Privacy-100%25%20%E7%BA%AF%E6%9C%AC%E5%9C%B0%20%C2%B7%20%E9%9B%B6%E9%81%A5%E6%B5%8B-16A34A.svg)](SECURITY.md)

![Compare 浅色与深色双拼主图](docs/screenshots/hero-light-dark.png)

*150% DPI 原生 Apple 浅色/深色界面 · 纯 Qt Widgets 栈（零 QML/QtQuick/D3D 冗余 · 便携包约 45 MiB · 单文件安装包约 16 MiB）*

</div>

---

## 核心特色

**Compare 对比大师** 采用 **C++20 + 纯源码静态 C 开源库 + Qt 6 Widgets** 打造，以 **Beyond Compare 5（BC5）零配置高效工作流** 为基准并向上延伸代差能力，100% 开源（GPLv3）、100% 纯本地离线运行：

- **100% 纯本地、零后台联网与零遥测**：无需账号、无云端上传、无统计上报，全部比对、合并、同步、报告导出与离线 `F1` 帮助中心均在您的本机完成。
- **超大体量零爆内存（代差引擎）**：
  - **百 GB 流式二进制/十六进制对比编辑**：64 位偏移与有界分页缓存（4 GB 非稀疏实测 `907.8 MiB/s`、恒定 `258 MiB` 峰值内存），支持虚拟空隙对齐编辑、通配符掩码搜索（`DE ?? A? ?F`）与流式 `.bfcpatch` 二进制补丁。
  - **超 64 MiB 分页虚拟文本对比与流式原子写盘**：`QGlyphRun` 分页双栏画布 + `PagedTextPatch` 逐差异块采纳、256 步撤销/重做与零重编码流式原子落盘，100% 保留原 BOM、编码与换行符。
  - **50 万行电子表格对比**：紧凑 UTF-8 `TableTextArena`（50 万 × 6 CSV 仅占 ~97 MiB、`0.065 ms/帧`），512 列零截断、可视化列规则面板（键列/忽略/不重要/列映射/单列类型与容差）、孤立行跨侧插入/删除、无损 CSV/TSV 与保留多工作表样式的原位 `.xlsx` 写回（同时支持只读 `.xls`/`.ods`/`.html`/`.jsonl`/`.sqlite`）。
  - **树级三方结构化语义合并**：键序无关、免疫格式化噪音的 **JSON / YAML（含多文档 `---`）/ XML / TOML / INI** 树级三方合并，以及 Myers/Patience 行合并、彩色来源归属沟槽与完整 `git mergetool` 支持。
  - **原生 Win32 多线程文件夹对比与同步**：`FindFirstFileExW` 并发枚举（5 万文件/侧 `0.32s`，17.3 万文件 Linux 内核源码树 `3.54s`），支持平铺（Flatten）、与…对齐（Align With）、仅对选中项按内容比较、可逐项勾选取消的完整文件夹同步预览与单遍三方文件夹合并。
- **专业 Windows 终端与双语生态**：
  - **`Compare.com` 控制台转发器**：Windows `PATHEXT` 自动优先 `.COM > .EXE`，终端执行 `compare` 同步继承 stdout/stderr、响应 `Ctrl+C` 并透传退出码（`0`/`1`/`2`/`3`），GUI 启动即释放终端，`--merge`/`--wait` 阻塞等待。
  - **全链路中英双语（`简体中文` / `English`）**：覆盖 GUI、内核报错、CLI、`Compare.com`、右键扩展、HTML 报告、双语安装包与内嵌 **4 卷 · 22 主题离线 `F1` 帮助中心**（支持弹窗级 `F1` 上下文直达与一键无损重启切换语言）。
  - **真零写注册表便携模式**：便携包内置 `portable.flag`（放置于 `Compare.exe` 同级目录即自动启用，配置写入 `Compare.ini` 与 `data/`，绝不写入注册表）。

---

## 实机界面一览（150% DPI 真实样本）

<table>
  <tr>
    <td width="50%">
      <img src="docs/screenshots/folder-compare.png" alt="文件夹对比与同步" />
      <p align="center"><b>文件夹对比与同步</b> — BC5 中央状态脊柱、规则比对、平铺、与…对齐与完整动作同步预览</p>
    </td>
    <td width="50%">
      <img src="docs/screenshots/text-merge.png" alt="三方文本合并" />
      <p align="center"><b>三方文本合并</b> — Myers/Patience + 树级结构化合并、彩色来源沟槽与差异/冲突双轨导航</p>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="docs/screenshots/table-compare.png" alt="电子表格对比" />
      <p align="center"><b>表格对比</b> — 512 列电子表格网格、可视化列规则、孤立行合并与原位 <code>.xlsx</code> 写回</p>
    </td>
    <td width="50%">
      <img src="docs/screenshots/binary-hex.png" alt="二进制十六进制对比" />
      <p align="center"><b>二进制 / 十六进制对比</b> — 64 位流式对比编辑、虚拟空隙对齐、掩码搜索与数值解码栏</p>
    </td>
  </tr>
  <tr>
    <td colspan="2">
      <img src="docs/screenshots/image-compare.png" alt="图像对比" />
      <p align="center"><b>图像对比</b> — 多尺度自动对齐、CIE76 感知色差与 R/G/B/A 单通道差异、卷帘/闪烁、EXIF/ICC 与 324 MP WIC 流式解码</p>
    </td>
  </tr>
</table>

---

## 客观竞品对比

以下基于各软件当前公开能力进行客观对比：

| 能力项 | **Compare 对比大师 (v9.0.0)** | Beyond Compare 5 | WinMerge | Meld | KDiff3 |
| --- | :---: | :---: | :---: | :---: | :---: |
| **许可与费用** | **GPLv3（免费开源）** | 商业付费 | GPLv2（免费） | GPLv2（免费） | GPLv2（免费） |
| **支持平台** | Windows 10/11 x64 | Win / macOS / Linux | Windows | Linux / Win / macOS | Win / macOS / Linux |
| **远程协议（FTP/SFTP/云盘）** | 不做 *（专注纯本地）* | 支持 | 不支持 | 本地 VCS 视图 | 不支持 |
| **文件夹对比、同步与三方合并** | 支持（5 万文件/侧 `0.32s`） | 支持 | 对比 + 三方 | 对比 | 对比 + 三方 |
| **文本对比与三方合并** | 支持（含 `>64 MiB` 分页编辑） | 支持 | 支持 | 支持 | 支持 |
| **树级三方结构化合并（JSON/YAML/XML/TOML/INI）** | **原生内置** | 不支持 *（文本规则）* | 不支持 | 不支持 | 不支持 |
| **电子表格对比（CSV/XLSX/XLS/ODS/SQLite）** | **支持（50 万行 Arena + `.xlsx` 写回）** | 支持（CSV/Excel） | CSV/TSV | 不支持 | 不支持 |
| **百 GB 流式二进制/十六进制编辑** | **支持（有界内存 + `.bfcpatch`）** | 支持 | 基础二进制 | 不支持 | 不支持 |
| **图像对比（感知色差 / 单通道 / 324 MP）** | **支持（WIC 流式 + EXIF/ICC）** | 支持 | 支持 | 不支持 | 不支持 |
| **归档（ZIP/AES/TAR/7z/RAR/ZSTD/LZ4）** | **支持（可写 ZIP/TAR + CNG AES）** | 支持 | 需 7-Zip 插件 | 不支持 | 不支持 |
| **PE 版本、媒体内嵌封面与只读注册表** | **三项原生内置** | 版本 + 注册表 | 不支持 | 不支持 | 不支持 |
| **终端转发器（`Compare.com`）与 `@script.txt`** | **支持** | 支持（`BComp.com`） | CLI | CLI | CLI |
| **Win11 一级右键菜单（Sparse MSIX）** | **支持（设置页一键开启）** | 支持 | 支持 | 不支持 | 不支持 |
| **全链路中英双语 + 离线 `F1` 帮助中心** | **支持（4 卷 · 22 主题）** | 支持 | 支持 | 支持 | 支持 |

---

## 11 大纯本地工作流

| 工作流 | 核心能力 |
| --- | --- |
| **文件夹比较** | Win32 原生多线程枚举、50 万级扫描缓存、BC5 状态脊柱、忽略目录结构（平铺）、与…对齐、仅对选中项按内容比较、PE 版本 / NTFS 属性 / 软链接比对、大小/日期/属性高级过滤、`.bfcsnap` 快照、归档原地展开、级联 HTML 与目录 `.patch` 报告 |
| **文件夹同步与三方合并** | 可筛选并逐项勾选取消任意复制/删除/冲突项的完整动作预览、覆盖前版本化备份、单遍三方文件夹合并、双击冲突直开三方文本合并且保存自动回传状态 |
| **文本比较** | 双栏代码缩略图（Minimap）、20px 可点击元信息胶囊、视口裁剪差异连接桥、14 语言词法高亮与注释规则、10 项工程不重要规则预设、乱序对齐、Unified Diff `.patch` 导出应用、扩展编码（UTF-8/16/32、GB18030、Shift-JIS、Big5、EUC-KR、ISO-8859-1、无损 Windows-1252）、`.docx`/`.pptx`/`.odt`/`.rtf`/PDF 只读提取、`>64 MiB` 分页虚拟编辑写盘 |
| **三方文本合并** | Myers / Patience 与 `zdiff3` 智能消解、树级结构化语义合并（JSON/YAML/XML/TOML/INI）、输出窗格彩色来源归属条、独立「上一处/下一处差异」与「上一处/下一处冲突」导航、不重要文本与等价替换规则、完整 `Ctrl+Z` 撤销栈 |
| **表格比较** | 512 列虚拟电子表格网格（`TableTextArena`）、可视化列规则面板（键列/忽略/不重要/列映射/单列类型与容差）、孤立行跨侧插入与删除、无键乱序对齐、无损 CSV/TSV 与保留多工作表样式的原位 `.xlsx` 写回、只读 `.xls`（静态 `libxls`）/ `.ods` / `.html` / `.jsonl` / `.sqlite` |
| **二进制 / 十六进制** | 64 位偏移、百 GB 有界流式比对编辑、虚拟空隙对齐、通配符掩码搜索（`DE ?? A? ?F`）、`Alt+Left`/`Alt+Right` 偏移历史、流式 `.bfcpatch` 导出应用与底部数值解码栏 |
| **图像比较** | 多尺度自动对齐、EXIF/ICC 差异面板、单侧旋转/翻转、卷帘滑块、洋葱皮、自动闪烁（Flicker）、R/G/B/A 单通道与 CIE76 感知容差、324 MP WIC 分条流式解码 |
| **归档比较** | 纯源码静态 `libarchive` 单轨支持 `ZIP/ZIP64`、`TAR/GZ/BZ2/XZ/ZST`、`ZSTD`、`LZ4`、`7z`、`RAR`；Windows CNG 解密加密 ZIP（ZipCrypto / WinZip AES-128/256）；原子可写 ZIP 与 TAR/TAR.GZ 并严防 ZipSlip |
| **PE / 版本比较** | EXE/DLL 的 PE 头、版本资源、导入表、深度导出表（序号/转发目标/全表 SHA-256）与离线只读 Authenticode 签名证书详情 |
| **媒体标签比较** | 静态 `TagLib` 解析 MP3（支持 Xing/VBRI VBR）、FLAC、MP4、OGG、Opus、WAV 标签，并支持 ID3v2/FLAC/MP4 内嵌封面并排差异对比 |
| **注册表比较** | `.reg` 导出文件比对（兼容含换行 `REG_SZ`）+ Windows 本机注册表严格只读（`KEY_READ`）快照比对（`reg://`）与 `.reg` 补丁导出 |

---

## 安装与运行

前往 [**GitHub Releases**](https://github.com/LH888-max/Compare/releases/latest) 获取最新正式版：

### 1. Windows 安装程序（推荐）
直接运行 **`Compare_<version>_Setup_x64.exe`**：
- 完整 **简体中文 / English 双语安装与卸载向导**，所选语言自动同步写入应用默认语言。
- 默认按当前用户安装（免管理员与 UAC，亦支持切换所有用户安装），支持自动检测旧版并安全升级（保留个人会话与工作区）。
- 可选勾选：**添加到用户环境变量 `PATH`**（终端直接运行 `compare`）、**资源管理器右键菜单**、**`.bfcsession`/`.bfcworkspace` 关联** 以及 **`App Paths`**（`Win+R` 输入 `compare` 直启）。

### 2. 绿色便携包（真零写注册表）
解压 **`Compare_<version>_Portable_x64.zip`** 到任意目录或 U 盘，直接运行 `Compare.exe` 或 `Compare.com`：
- 包内已自带 **`portable.flag`**，配置（`Compare.ini`）与会话数据（`data/`）全部留在当前目录，**绝不写入 Windows 注册表**。
- 删除 `portable.flag` 即可恢复使用当前用户注册表存储配置。

### 3. 包管理器清单模板（Winget / Scoop）
仓库内置标准包管理器清单模板：
- **Winget**：[Source/packaging/winget/](Source/packaging/winget/LiHao.Compare.yaml)（`LiHao.Compare`）
- **Scoop**：[Source/packaging/scoop/compare.json](Source/packaging/scoop/compare.json)（通过 `Compare.com` 暴露 `compare` 终端命令并持久化 `portable.flag` / `Compare.ini` / `data/`）

### Windows SmartScreen 提示与 SHA-256 校验说明
由于 **Compare** 是独立开源软件、暂未购买昂贵的商业 EV 代码签名证书，首次运行新版本安装包时 Windows Defender SmartScreen 可能会弹出「Windows 已保护你的电脑」提示。每个官方 GitHub Release 均由 GitHub Actions（`.github/workflows/release.yml`）直接自动编译并随附 **`SHA256SUMS.txt`**，运行前可在 PowerShell 中核验哈希：

```powershell
Get-FileHash .\Compare_v9.0.0_Setup_x64.exe -Algorithm SHA256
# 与 GitHub Release 页面上的 SHA256SUMS.txt 逐字符核对一致
```

核对哈希一致后，点击 SmartScreen 窗口的 **「更多信息」→「仍要运行」** 即可安装（也可按下方步骤自行从源码编译）。

---

## 命令行（`Compare.com`）、Git 与脚本集成

借助 **`Compare.com`** 控制台转发器，在 PowerShell、CMD 或 Git Bash 中直接输入 `compare` 即可获得原生终端体验：

```powershell
# 查看版本与帮助
compare --version
compare --help

# 自动识别类型并在 GUI 中打开对比（立即释放终端）
compare left.py right.py
compare dir_v1 dir_v2

# 纯命令行静默比对并导出报告（退出码：0=相同，1=有差异，2=错误，3=已取消）
compare --text-compare a.cpp b.cpp --report-html diff.html
compare --folder-compare dir_a dir_b --compare-rules --report-json result.json

# 执行批处理脚本
compare @sync_script.txt

# 三方合并（阻塞等待保存关闭并透传退出码）
compare --merge --wait left.py right.py base.py --merge-output merged.py
```

在 **设置 → 工具集成** 中可一键配置 Git `difftool`/`mergetool`、TortoiseGit、SVN、VS Code 及 Windows 11 一级右键菜单。

---

## 从源码构建

### 环境要求
- **Windows 10 / 11 x64**
- **Visual Studio 2022**（`MSVC v143` C++20 x64 工具集）
- **Qt 6.8.x**（`msvc2022_64` — Core / Gui / Widgets / Network / Svg / PrintSupport / Core5Compat / Test）
- **CMake 3.25+**、**Ninja**、**PowerShell 7（`pwsh`）**、**Python 3.10+**

### 构建与测试

```powershell
# 开发期最小受影响增量编测
pwsh -NoProfile -File Source\tools\dev.ps1 -Affected -Compact

# 与 CI 对齐的完整离屏门禁（守卫 + 账单 + 构建 + 全量 CTest）
pwsh -NoProfile -File Source\tools\gate.ps1 -Mode Full -OffscreenTests

# 中英双语静态零漏译检查
python Source\tools\sync_i18n.py --check
```

更多开发与贡献说明请见 [CONTRIBUTING.md](CONTRIBUTING.md) 与 [Source/README.md](Source/README.md)。

---

## 安全承诺与相关文档

- **数据零损坏红线**：删除默认走回收站并二次确认；所有写盘经 `AtomicDocumentWriter` 外部修改快照校验与原编码/换行原子提交；归档提取严防路径穿越与压缩炸弹；注册表对比严格 `KEY_READ` 只读。
- **本机性能基线**：基于真实 GB 级公开样本实测，详见 [PERFORMANCE_BASELINE.md](Source/docs/PERFORMANCE_BASELINE.md)。
- **文档索引**：
  - [完整更新日志](CHANGELOG.md) · [迭代路线图](ITERATION_PLAN.md)
  - [安全策略（SECURITY.md）](SECURITY.md) · [贡献指南（CONTRIBUTING.md）](CONTRIBUTING.md)
  - [第三方开源组件声明](Source/THIRD_PARTY_NOTICES.md) · [GPLv3 许可证](LICENSE)
  - 软件内随时按 **`F1`** 打开内置 **双语离线帮助中心**（4 卷 · 22 实操主题）
