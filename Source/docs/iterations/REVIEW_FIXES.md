# 全源码审查缺陷修复

基线为 V4.03 维护源码，随下一大版本交付。范围为审查报告 D-001 至 D-010，工作表绝对坐标语义 I-001 留待产品决定。

**结论**　10 项修复通过本机验证。Release 构建、完整 CTest 47/47 和 QML lint 全部成功。正式发布指针为 V4.02_20261129_192657。

| 审查项 | 实现与回归断言 |
| --- | --- |
| D-001 文件夹同步 | 生成预览时记录目标的存在状态、大小、修改时间和文件标识。确认、恢复和复制提交前核对。预览时缺失的目标用同目录临时文件原子改名创建。回归覆盖预览后新增、复制中同大小替换、移动失败保留源文件。旧恢复记录如果缺少覆写依据，会要求重新比较和预览。 |
| D-002 CLI 改写输入 | 报告、合并输出和 PNG 差异图在写入前核对全部输入，覆盖相对路径、硬链接及已比较的目录成员。冲突返回中文错误和退出码 2。 |
| D-003 三方合并编辑丢失 | 重新合并可选保存、放弃或取消，手工解决冲突也计入未保存修改。旧结果保留到新任务成功，失败或中途取消后仍可编辑保存。 |
| D-004 XLSX 日期系统 | 跨 1900/1904 纪元按日历值比较，时刻与累计时长分别处理。用同日、相差 1,462 天、1904 年首日、36 小时时长和普通数值作对照。 |
| D-005 文件夹读取错误 | 单个文件独占导致读取失败时，CLI 返回 error / 2，仍可取得其余条目的差异和部分报告。 |
| D-006 注册表默认值 | 导出文件中的无名默认值与名称为 @ 的值分别比较，也允许两种值在同一个键下共存。 |
| D-007 图像空白角 | 相同颜色的 2×1 与 1×2 图片共有 3 个有效像素，2 个不同。两图均未覆盖的角保持背景色；差异图内存上限仍按整张画布计算。 |
| D-008 CSV / TSV 签名 | 只在文件起点消费 UTF-8 BOM。带引号的首字段正确拆分，报告偏移含签名字节，比较选项保留数据字段中的 U+FEFF。 |
| D-009 文本结果模型 | 在一对模型重置信号之间替换或清空行。实窗断言比较完成时行数从 0 到 6，再比较时从 6 到 0。 |
| D-010 CTest 跳过 | 用实际生成的主窗测试登记复跑 200% 宿主受限条件，核对 CTest 原始输出及 JUnit 的跳过数。 |

| 阶段 | 实际结果 |
| --- | --- |
| 审查基线 | 脚本 Baseline 退出 0，346 个文件的 SHA-256 全部匹配原始审查。 |
| 工具链 | 项目脚本 Toolchain 退出 0，PowerShell 7.6.9、MSVC 19.44、Qt 6.8.3。 |
| 全新配置 | Configure 退出 0，Ninja Release 构建目录成功生成。 |
| 首次构建 | Build 退出 1，已定位并修正 Windows SDK 宏与操作枚举的冲突。待重新构建。 |
| 修正后构建 | [Release Build](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/214919-371-Build.log) 退出 0，全部程序和测试链接成功，Ninja 头依赖检查通过。 |
| 首轮专项 | 受影响 CTest 14/14，原审查 13 个实际 CLI 场景通过，均退出 0。实际 200% 桌面空间不足时 CTest 的 JUnit 记录 1 跳过、0 失败。见同一证据目录的 Affected、Cli、HostSkip 日志。 |
| 附加实窗 | Windows 100% 三方合并的未保存保护通过，既有小窗面积两项断言失败（退出 1）。已从实窗层单独排查。 |
| 边界回归 | 215907-489-Build.log 退出 0。1904 年第一天、时刻、36 小时时长、普通日期等五组再次实比均相同。100% 三方合并与文件夹窗口分别退出 0（220018、220030 日志）。文本比较实窗的模型通知断言通过，原有主题颜色断言待复核。 |
| 最终构建和专项 | [Release 构建](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/220756-887-Build.log) 及 [14 个受影响套件](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/221021-474-Affected.log) 均退出 0。 |
| 最终运行 | Windows 100% 的[文本比较](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/220954-162-TextWindow.log)、[三方合并](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/220958-313-MergeWindow.log)、[文件夹同步](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/221001-518-FolderWindow.log) 各退出 0，stderr 为空。另修复了小窗留白与按预览底色选关键字颜色两项实窗问题。 |
| 最终数据对照 | [13 个 CLI 进程结果](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/221021-458-Cli.log)、[五组 Excel 日期与时长](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/date-edges-final.log)、[三种字段内 BOM 选项](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/bom-edge-final.log)的断言均通过。200% 另行复现的实窗受限场景在 [JUnit](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/skip/result.xml) 中记录 1 项跳过。 |
| 完整 CTest | [Test](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/221053-049-Test.log) 退出 0，47/47 通过，0 失败，150.58 秒。 |
| QML 与收尾 | [QML lint](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/221408-684-QmlLint.log) 退出 0。[CTest 明细](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/CTest-detail.log) 核实主窗 Windows 100% 实跑 48 项，零失败、零跳过。已保存[文件指纹和正式指针](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/source-verification.json)并[清理本轮构建树](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/Clean.log)，两步均退出 0。 |

实现核对使用 Qt 6.8.3 源码中的 QTemporaryFile 原子改名与不覆盖模式、QAbstractItemModel 的重置通知契约、CTest 的 SKIP_REGULAR_EXPRESSION。Excel 适配层读取单元格格式与工作簿纪元，避开随附 QXlsx 按数值小于 1 推断时刻的问题。[Qt 临时文件实现](https://github.com/qt/qtbase/blob/v6.8.3/src/corelib/io/qtemporaryfile.cpp) · [Qt 模型](https://doc.qt.io/qt-6.8/qabstractitemmodel.html#beginResetModel) · [CTest 跳过条件](https://cmake.org/cmake/help/latest/prop_test/SKIP_REGULAR_EXPRESSION.html) · [Excel 日期系统](https://support.microsoft.com/en-us/office/date-systems-in-excel-e7fe7167-48a9-4b96-bb53-5612a800b487) · [Open XML 数字格式编号](https://learn.microsoft.com/en-us/dotnet/api/documentformat.openxml.spreadsheet.numberingformat)

[修复阶段日志](D:/software/BinaryFileComparer_Evidence/ReviewFixes_20261129_work/) · [原始复现记录](D:/software/BinaryFileComparer_Evidence/QtSourceReview_20261129_210226_074/REVIEW.md)
