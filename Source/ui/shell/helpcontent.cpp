#include "helpcontent.h"

#include "appversion.h"

namespace helpcontent {

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
}

QString hexRgb(const QColor& color)
{
    return color.name(QColor::HexRgb);
}

QString quickStartBody()
{
    return text(
        "<h2>支持的主要对比类型</h2>"
        "<ul>"
        "<li><b>文件夹比较 / 同步 / 三方合并：</b>递归比较目录结构、大小、修改时间与内容，支持安全同步、批量重命名、回收站删除与三方文件夹合并。</li>"
        "<li><b>文本比较与三方合并：</b>自动识别 UTF-8 / UTF-16 / GB18030，支持语法高亮、行内差异高亮、代码折叠、就地编辑、一键采纳差异块与三方冲突合并。</li>"
        "<li><b>二进制 / 十六进制比较：</b>支持超大文件逐字节比较、差异概览跳转、十六进制查找替换、书签与字节编辑。</li>"
        "<li><b>表格比较：</b>支持 CSV、TSV、JSONL、SQLite、HTML 多表与 Excel（.xlsx / .xlsm / .xls / .ods）跨格式比较，支持关键列对齐、列头右键直配规则与数值/时间容差。</li>"
        "<li><b>图像与专项格式：</b>支持常见图像逐像素对比与差异图导出；支持 ZIP / TAR / GZ / 7z / RAR 压缩包下钻比较与 ZIP/TAR 写入同步；支持 EXE/DLL 版本信息、音频媒体标签及 .reg 注册表导出文件与 Windows 本机注册表只读快照对比。</li>"
        "</ul>"
        "<h2>常用操作流程</h2>"
        "<ol>"
        "<li>在主页点击对应对比卡片，或直接将两个文件/文件夹拖入窗口，也可点击 <b>剪贴板比较</b>。</li>"
        "<li>按 <code>F5</code> 开始或重新比较，运行中可按 <code>Esc</code> 随时取消。</li>"
        "<li>按 <code>F7</code> / <code>F8</code> 在差异处之间快速跳转，按 <code>Ctrl+P</code> 打印预览或导出 PDF。</li>"
        "<li>按 <code>Ctrl+K</code> 打开全局命令面板，可随时快速检索任意功能、切换主题或打开已保存的会话。</li>"
        "<li>在任意页面按 <code>F1</code>，可直接打开独立帮助窗口并跳转到当前对比类型的说明章节，可与主窗口并排边看边操作。</li>"
        "</ol>"
        "<table class='note-box' cellpadding='12' cellspacing='0' width='100%'><tr><td class='note-cell'>"
        "<b>开箱即用说明：</b>所有对比类型的规则、缓冲区与大文件处理模式均已按硬件和文件规模自动调优，无需手动配置底层参数；如需调整习惯，可在规则弹窗底部勾选“同时设为以后默认”。"
        "</td></tr></table>");
}

QString folderBody()
{
    return text(
        "<a name='folder'></a>"
        "<h2>文件夹比较</h2>"
        "<ul>"
        "<li><b>默认快速比较：</b>开箱即按文件大小与修改时间比较（默认容差 2 秒并忽略夏令时 1 小时偏差），兼顾速度与 U 盘/跨盘兼容性。</li>"
        "<li><b>内容与版本比较：</b>可在规则中开启按内容比较（按文本/文档/压缩包格式智能识别），或比较程序文件版本与文件属性。</li>"
        "<li><b>高效视图工具：</b>支持仅看差异/仅看相同/平铺视图（忽略目录层级）、高级过滤器（按大小/日期/属性筛选）、右键快捷排除、内联改名（<code>F2</code>）、设为基准文件夹与增量刷新（<code>Shift+F5</code>）。</li>"
        "<li><b>安全文件操作：</b>删除默认优先移入 Windows 回收站，复制/移动到外部文件夹与批量重命名均先预览再执行。</li>"
        "</ul>"
        "<a name='folder_sync'></a>"
        "<h2>文件夹同步</h2>"
        "<ul>"
        "<li>默认采用更安全的<b>更新右侧</b>方向（仅新增或更新较新文件，不会默认删除目标文件）。</li>"
        "<li>支持镜像同步、双向更新与自定义冲突裁决；覆盖重要文件前可开启自动备份，执行前始终显示量化变更预览。</li>"
        "</ul>"
        "<a name='folder_merge'></a>"
        "<h2>三方文件夹合并</h2>"
        "<ul>"
        "<li>在共同基准目录上对比左右两份修改，自动识别单侧变更与双侧冲突。</li>"
        "<li>双击冲突文本文件可直接进入三方文本合并，按 <code>Ctrl+S</code> 保存后自动回填合并状态。</li>"
        "</ul>");
}

QString textBody()
{
    return text(
        "<a name='text'></a>"
        "<h2>文本比较与实时编辑</h2>"
        "<ul>"
        "<li><b>自动识别编码与换行：</b>支持 UTF-8 / UTF-16 / UTF-32 / GB18030 / Shift-JIS / Big5 / EUC-KR 等常见编码，保存时严格保留原文件编码、BOM 与换行符。</li>"
        "<li><b>对齐编辑与一键采纳：</b>直接在左右面板编辑文本，差异桥接与行内高亮自动刷新；可通过沟槽箭头或快捷键将整块差异复制到对侧，完整支持 <code>Ctrl+Z</code> 撤销。</li>"
        "<li><b>可视化重要度与替换规则：</b>在规则弹窗中直接勾选是否忽略注释、字符串、数字、标识符或预处理指令，通过列表增删不重要文本规则与「查找 → 替换为」等价替换项，无需手写复杂符号。</li>"
        "<li><b>超大文件自动分页：</b>打开超过 64 MiB 的超大日志或数据文件时自动切换至低内存分页视图，依然保持流畅滚动、流式查找与逐块采纳写盘。</li>"
        "<li><b>文档与结构化视图：</b>直接只读对比 <code>.docx</code>、<code>.pptx</code>、<code>.odt</code>、<code>.rtf</code>、PDF 文档文本，以及 JSON / YAML / TOML / XML / INI 结构树视图。</li>"
        "</ul>"
        "<a name='text_merge'></a>"
        "<h2>三方文本合并</h2>"
        "<ul>"
        "<li>上方并排显示左侧、基准与右侧三个来源，下方输出窗格带彩色来源标记条，点击沟槽即可切换采纳来源。</li>"
        "<li>支持按差异/冲突快捷键快速跳转，支持选区级局部采纳与多文档 JSON / YAML / XML / TOML / INI 树级结构化合并。</li>"
        "</ul>");
}

QString tableBody()
{
    return text(
        "<a name='table'></a>"
        "<h2>表格比较与多格式支持</h2>"
        "<ul>"
        "<li><b>跨格式直接比较：</b>支持 CSV、TSV、JSONL、SQLite 数据库表、HTML 表格以及 Excel（<code>.xlsx</code> / <code>.xlsm</code> / <code>.xls</code> / <code>.ods</code>），无需手动转换格式。</li>"
        "<li><b>自动对齐与关键列：</b>打开 CSV/TSV 时自动识别分隔符与表头；右键点击列头即可将该列设为关键列、不重要列，或为单列设置数字/日期比较容差。</li>"
        "<li><b>按关键列自动排序对齐：</b>勾选后会自动按关键列排序再配对行，应对插行、删行与乱序数据；也支持关闭排序直接按行号逐行对比。</li>"
        "<li><b>安全编辑与写回：</b>双击单元格即可就地编辑或将单元格/整行采纳到对侧；CSV/TSV 保留原编码写回，<code>.xlsx</code> 保留原有多工作表与样式写回；旧版 <code>.xls</code>、SQLite、HTML 与 ODS 提供安全只读比较。</li>"
        "</ul>");
}

QString binaryAndImageBody()
{
    return text(
        "<a name='binary'></a>"
        "<h2>二进制 / 十六进制比较</h2>"
        "<ul>"
        "<li><b>百 GB 级流式比较：</b>自动按流式分块读取，内存占用保持恒定，可在比较过程中按 <code>Esc</code> 即时取消。</li>"
        "<li><b>视图与规则：</b>支持切换每行显示 8 / 16 / 32 字节、显示或隐藏 ASCII 预览，以及按需指定起止比较范围。</li>"
        "<li><b>编辑、查找与补丁：</b>支持虚拟空隙对齐、通配符掩码十六进制查找替换（如 <code>DE ?? A? ?F</code>）、偏移书签、<code>Alt+Left/Right</code> 偏移历史、选区/差异块左右采纳与 <code>.bfcpatch</code> 补丁导入导出。</li>"
        "</ul>"
        "<a name='image'></a>"
        "<h2>图像比较</h2>"
        "<ul>"
        "<li><b>多种视觉对比模式：</b>支持并排原图、差异强度图、卷帘滑块、洋葱皮叠透、像素异或与自动闪烁模式，使用 <code>Ctrl+滚轮</code> 同步缩放、拖拽同步平移。</li>"
        "<li><b>单侧变换与精准容差：</b>支持单侧独立旋转（90°/180°/270°）与水平/垂直翻转、自动像素对齐、按红/绿/蓝/透明通道对比、人眼感知色差容差及右键吸管忽略指定背景色。</li>"
        "<li><b>元数据与超大图保护：</b>并排查看 EXIF / ICC 元数据差异；打开超高分辨率图像时自动滑窗分条比对并降采样预览，同时保证像素统计精确。</li>"
        "</ul>");
}

QString specialFormatsBody()
{
    return text(
        "<a name='archive'></a>"
        "<h2>压缩包比较</h2>"
        "<ul>"
        "<li>支持 ZIP / ZIP64、TAR / TAR.GZ / TAR.BZ2 / TAR.XZ、7z 与 RAR 树形结构对比及跨格式比较，支持双击子文件直接展开内容对比。</li>"
        "<li>支持加密 ZIP 会话内密码解密比对与安全提取；未加密 ZIP 与 TAR/TAR.GZ 支持跨包复制、删除与添加本地文件，自动拦截非法越界路径。</li>"
        "</ul>"
        "<a name='executable'></a>"
        "<h2>程序文件比较（EXE / DLL）</h2>"
        "<ul>"
        "<li>对比 Windows 可执行文件与动态库的文件头信息、版本资源、导入表、导出表与离线数字签名证书信息（零联网查询）。</li>"
        "</ul>"
        "<a name='media'></a>"
        "<h2>媒体标签与封面比较</h2>"
        "<ul>"
        "<li>对比 MP3、FLAC、WAV、MP4、OGG、Opus 等文件的标题、艺术家、专辑、音轨与技术参数，并排展示内嵌专辑封面差异。</li>"
        "</ul>"
        "<a name='registry'></a>"
        "<h2>注册表比较</h2>"
        "<ul>"
        "<li>支持对比 <code>.reg</code> 导出文件，也支持以严格只读方式打开 Windows 本机注册表分支快照进行比对，并导出 <code>.reg</code> 差异补丁；软件绝不会直接修改本机注册表。</li>"
        "<li>可在规则中切换忽略值大小写、忽略值首尾空白及是否显示相同项。</li>"
        "</ul>");
}

QString shortcutsAndCliBody()
{
    return text(
        "<a name='shortcuts'></a>"
        "<h2>常用快捷键</h2>"
        "<table>"
        "<tr><th width='32%'>快捷键</th><th>功能说明</th></tr>"
        "<tr><td><code>F1</code></td><td>打开离线帮助中心并跳转到当前工作流章节</td></tr>"
        "<tr><td><code>Ctrl+K</code></td><td>打开全局命令面板（搜索功能、会话与主题）</td></tr>"
        "<tr><td><code>F5</code> / <code>Esc</code></td><td>开始或重新比较 / 依次关闭查找栏或取消当前任务</td></tr>"
        "<tr><td><code>F7</code> / <code>F8</code></td><td>跳转到上一处 / 下一处差异或冲突</td></tr>"
        "<tr><td><code>Ctrl+Tab</code> / <code>Ctrl+W</code></td><td>切换 / 关闭当前比较标签页</td></tr>"
        "<tr><td><code>Ctrl+N</code></td><td>打开新的独立比较窗口</td></tr>"
        "<tr><td><code>Ctrl+M</code> / <code>Alt+Up</code></td><td>文件夹子会话切换下一文件 / 返回上级文件夹</td></tr>"
        "<tr><td><code>Ctrl+F</code> / <code>F3</code> / <code>Shift+F3</code></td><td>查找 / 查找下一个 / 查找上一个</td></tr>"
        "<tr><td><code>Ctrl+G</code></td><td>跳转到指定行号或十六进制偏移</td></tr>"
        "<tr><td><code>Ctrl+S</code> / <code>Ctrl+O</code></td><td>保存当前修改或会话 / 打开已保存会话</td></tr>"
        "<tr><td><code>Ctrl+P</code></td><td>打印预览或导出 PDF 报告</td></tr>"
        "<tr><td><code>Ctrl+滚轮</code> / <code>Ctrl+0</code></td><td>缩放字体或画布 / 恢复默认缩放</td></tr>"
        "<tr><td><code>Ctrl+Shift+0…9</code> / <code>Ctrl+0…9</code></td><td>设置 / 跳转到文本编号书签</td></tr>"
        "<tr><td><code>Ctrl+B</code> / <code>Ctrl+Alt+Up/Down</code></td><td>切换 / 跳转到二进制书签</td></tr>"
        "</table>"
        "<a name='cli'></a>"
        "<h2>命令行自动化与外部工具集成</h2>"
        "<p>在终端中运行 <code>Compare.exe --cli-help</code> 可查看全部命令行参数。支持 <code>--binary-compare</code>、<code>--folder-compare</code>、<code>--text-compare</code>、<code>--text-merge</code>、<code>--table-compare</code>、<code>--image-compare</code>、<code>--archive-compare</code>、<code>--executable-compare</code>、<code>--media-compare</code>、<code>--registry-compare</code> 等无界面模式；返回码 <code>0</code> 表示相同，<code>1</code> 表示不同，<code>2</code> 表示错误，<code>3</code> 表示已取消。</p>"
        "<p>在 <b>设置 → 工具集成</b> 中，可一键配置 Windows 资源管理器右键菜单（含 Windows 11 一级右键菜单）、Git 差异与合并工具（<code>git difftool</code> / <code>git mergetool</code>），也可作为 SVN 与 VS Code 外部对比工具直接调用。</p>");
}

QString aboutAndLicensesBody()
{
    return text(
        "<a name='about'></a>"
        "<table>"
        "<tr><th width='28%'>项目</th><th>详情</th></tr>"
        "<tr><td>软件名称</td><td><b>Compare 对比大师</b></td></tr>"
        "<tr><td>当前版本</td><td><code>%2</code></td></tr>"
        "<tr><td>作者</td><td>%1</td></tr>"
        "<tr><td>运行平台</td><td>Windows 10 / 11（64 位）</td></tr>"
        "<tr><td>构建时间</td><td>%3（北京时间）</td></tr>"
        "<tr><td>软件许可证</td><td>GNU General Public License v3.0（GPLv3）</td></tr>"
        "</table>"
        "<table class='note-box' cellpadding='12' cellspacing='0' width='100%'><tr><td class='note-cell'>"
        "<b>隐私说明：</b>Compare 对比大师所有比较与合并操作均在本地完成，不会联网上传您的文件、路径或差异内容。"
        "</td></tr></table>"
        "<a name='licenses'></a>"
        "<h2>软件开源许可（GPLv3）</h2>"
        "<p>Compare 对比大师依据 <b>GNU General Public License v3.0（GPLv3）</b> 开源分发，完整许可证文本随程序附带于安装目录中的 <code>LICENSE</code> 文件。您可以在遵守 GPLv3 条款的前提下自由使用、研究、修改与再分发本软件；本软件按“现状”提供，不附带任何明示或默示担保。</p>"
        "<h2>Qt 6 开源许可（LGPLv3）</h2>"
        "<p>本软件界面基于 <b>Qt 6</b> 构建，以动态链接方式使用开源 Qt 6 动态库（Core、Core5Compat、GUI、Widgets、Network、PrintSupport、SVG 及平台与图像插件），相关动态库遵循 <b>GNU Lesser General Public License v3.0（LGPLv3）</b>，未做修改且随运行包提供 <code>licenses/Qt-LGPLv3.txt</code>。</p>"
        "<h2>第三方开源组件声明（12 个静态编入库与图标素材）</h2>"
        "<table>"
        "<tr><th width='26%'>组件</th><th width='26%'>许可证</th><th>用途</th></tr>"
        "<tr><td><b>QHexEdit2</b></td><td>LGPL-2.1+</td><td>二进制分块编辑、流式写入与块级撤销引擎</td></tr>"
        "<tr><td><b>QXlsx</b></td><td>MIT</td><td><code>.xlsx</code> 多工作表读取与保格式写回</td></tr>"
        "<tr><td><b>xxHash</b> (v0.8.3)</td><td>BSD-2-Clause</td><td>高速内容摘要与行级哈希加速</td></tr>"
        "<tr><td><b>xdiff</b> (libgit2 v1.9.0)</td><td>LGPL-2.1</td><td>Histogram / Myers / Patience 文本差异引擎</td></tr>"
        "<tr><td><b>SQLite</b> (3.55.0)</td><td>Public Domain</td><td>SQLite 数据库多表只读对比</td></tr>"
        "<tr><td><b>toml++</b> (v3.5.2)</td><td>MIT</td><td>TOML 结构化语义解析</td></tr>"
        "<tr><td><b>RapidYAML</b> (v0.16.0)</td><td>MIT</td><td>YAML 1.2 与多文档语义解析</td></tr>"
        "<tr><td><b>yyjson</b> (v0.13.0)</td><td>MIT</td><td>高性能 JSON / JSONL 语义解析</td></tr>"
        "<tr><td><b>Lexbor</b> (v3.0.0)</td><td>Apache-2.0</td><td>HTML5 标准解析与表格提取</td></tr>"
        "<tr><td><b>TagLib</b> (v2.3.2) + <b>utfcpp</b></td><td>LGPL-2.1 / MPL-1.1 / BSL-1.0</td><td>音视频标签与内嵌专辑封面解析</td></tr>"
        "<tr><td><b>libarchive</b> (v3.8.12) + <b>bzip2</b> + <b>xz</b></td><td>BSD-2-Clause / bzip2 / 0BSD</td><td>ZIP / TAR / 7z / RAR 归档解析与安全写入</td></tr>"
        "<tr><td><b>libxls</b> (v1.6.4)</td><td>BSD-2-Clause</td><td>旧版 Excel <code>.xls</code> 多工作表只读解析</td></tr>"
        "<tr><td><b>Material Design Icons</b></td><td>Apache-2.0</td><td>应用图标基础矢量符号素材</td></tr>"
        "</table>"
        "<p>全部第三方开源许可原文均随程序附带于 <code>licenses/</code> 目录与 <code>THIRD_PARTY_NOTICES.md</code>。</p>")
        .arg(text(BINARY_FILE_COMPARER_AUTHOR),
             QString::fromLatin1(BINARY_FILE_COMPARER_VERSION),
             formattedBuildTime());
}

} // namespace

QString formattedBuildTime()
{
    const QString build = QString::fromLatin1(BINARY_FILE_COMPARER_BUILD);
    if (build.size() == 15 && build.at(8) == QLatin1Char('_')) {
        return text("%1-%2-%3 %4:%5:%6")
            .arg(build.mid(0, 4), build.mid(4, 2), build.mid(6, 2),
                 build.mid(9, 2), build.mid(11, 2), build.mid(13, 2));
    }
    return build;
}

QString softwareInformationText()
{
    return text("软件名称：Compare 对比大师\n"
                "主要用途：本地文件与文件夹对比、合并与同步工具。\n"
                "作者：%1\n"
                "适用平台：Windows 10 / 11（64 位）\n"
                "当前版本：%2\n"
                "构建时间：%3（北京时间）\n"
                "开源许可：GNU GPLv3（详情见 LICENSE 与 THIRD_PARTY_NOTICES.md）")
        .arg(text(BINARY_FILE_COMPARER_AUTHOR),
             QString::fromLatin1(BINARY_FILE_COMPARER_VERSION),
             formattedBuildTime());
}

QVector<Chapter> chapters()
{
    return {
        {0, QStringLiteral("quick_start"), QStringLiteral("quickStartHelp"),
         text("快速上手"),
         text("Compare 对比大师是一款专注本地文件与文件夹的差异对比、合并与同步工具。"),
         {text("入门"), text("主页"), text("总览"), text("剪贴板"), text("命令面板"), QStringLiteral("F5"), QStringLiteral("Ctrl+K")},
         apptheme::IconId::Help,
         quickStartBody()},
        {1, QStringLiteral("folder"), QStringLiteral("folderHelp"),
         text("文件夹、同步与合并"),
         text("目录结构比对、安全同步与三方文件夹合并的操作说明。"),
         {text("文件夹"), text("同步"), text("三方合并"), text("回收站"), text("过滤器"), text("平铺"), text("快照")},
         apptheme::IconId::FolderCompare,
         folderBody()},
        {2, QStringLiteral("text"), QStringLiteral("textHelp"),
         text("文本比较与三方合并"),
         text("源码、日志、文档与结构化配置文件的对比和合并指南。"),
         {text("文本"), text("三方合并"), text("编码"), text("不重要"), text("替换"), text("折叠"), text("文档"), QStringLiteral("JSON"), QStringLiteral("YAML"), QStringLiteral("PDF")},
         apptheme::IconId::TextCompare,
         textBody()},
        {3, QStringLiteral("table"), QStringLiteral("tableHelp"),
         text("表格比较"),
         text("CSV、Excel、SQLite 与 HTML 等多格式表格对齐与编辑说明。"),
         {text("表格"), text("关键列"), text("分隔符"), text("容差"), text("次要列"), QStringLiteral("CSV"), QStringLiteral("Excel"), QStringLiteral("XLSX"), QStringLiteral("XLS"), QStringLiteral("SQLite")},
         apptheme::IconId::TableCompare,
         tableBody()},
        {4, QStringLiteral("binary_image"), QStringLiteral("binaryImageHelp"),
         text("二进制与图像比较"),
         text("超大文件十六进制逐字节分析与像素级图像差异检查。"),
         {text("二进制"), text("十六进制"), text("补丁"), text("书签"), text("图像"), text("卷帘"), text("闪烁"), text("通道"), QStringLiteral("EXIF"), QStringLiteral("Hex")},
         apptheme::IconId::Binary,
         binaryAndImageBody()},
        {5, QStringLiteral("special"), QStringLiteral("specialFormatsHelp"),
         text("压缩包、程序、媒体与注册表"),
         text("归档压缩包、EXE/DLL、音视频元数据与只读注册表快照对比。"),
         {text("压缩包"), text("归档"), text("密码"), text("程序"), text("签名"), text("媒体"), text("封面"), text("注册表"), QStringLiteral("ZIP"), QStringLiteral("7z"), QStringLiteral("RAR"), QStringLiteral("EXE"), QStringLiteral("DLL"), QStringLiteral("MP3"), QStringLiteral(".reg")},
         apptheme::IconId::ArchiveCompare,
         specialFormatsBody()},
        {6, QStringLiteral("shortcuts_cli"), QStringLiteral("shortcutsCliHelp"),
         text("快捷键、命令行与集成"),
         text("常用键盘快捷键、无界面命令行参数与右键/Git 集成入口。"),
         {text("快捷键"), text("命令行"), text("返回码"), text("右键"), text("集成"), QStringLiteral("CLI"), QStringLiteral("Git"), QStringLiteral("SVN"), QStringLiteral("VS Code"), QStringLiteral("F1"), QStringLiteral("F7"), QStringLiteral("F8")},
         apptheme::IconId::Keyboard,
         shortcutsAndCliBody()},
        {7, QStringLiteral("about"), QStringLiteral("softwareInformation"),
         text("关于与开源许可"),
         text("纯本地运行的 Windows 文件与文件夹对比、合并与同步工具。"),
         {text("关于"), text("版本"), text("许可"), text("开源"), text("隐私"), text("第三方"), QStringLiteral("GPLv3"), QStringLiteral("LGPLv3"), QStringLiteral("Qt"), QStringLiteral("libarchive"), QStringLiteral("libxls"), QStringLiteral("SQLite")},
         apptheme::IconId::Info,
         aboutAndLicensesBody()}
    };
}

QString renderChapterHtml(const Chapter& chapter, bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QString canvas = hexRgb(tk.canvas);
    const QString surface = hexRgb(tk.surface);
    const QString sunken = hexRgb(tk.sunken);
    const QString border = hexRgb(tk.borderOpaque);
    const QString textPrimary = hexRgb(tk.textPrimary);
    const QString textSecondary = hexRgb(tk.textSecondary);
    const QString accent = hexRgb(tk.accent);
    const QString noteBg = hexRgb(apptheme::blendOver(withAlpha(tk.accent, dark ? 34 : 18), tk.surface));
    const QString noteBorder = hexRgb(apptheme::blendOver(withAlpha(tk.accent, dark ? 76 : 48), tk.surface));

    const QString colors = text(
        "body{background:%1;color:%2;}"
        "a{color:%3;}"
        "h1{color:%2;}h2{color:%2;border-bottom:1px solid %4;}h3{color:%5;}"
        "p.lead{color:%5;}"
        "code{background:%6;color:%2;border:1px solid %4;}"
        "table{background:%9;color:%2;}"
        ".note-box{background:%7;border:1px solid %8;margin-top:14px;}"
        ".note-cell{color:%2;background:%7;border:none;}"
        "td{color:%2;border-bottom:1px solid %4;}"
        "th{color:%5;border-bottom:1px solid %4;}")
        .arg(canvas, textPrimary, accent, border, textSecondary,
             sunken, noteBg, noteBorder, surface);

    return text("<html><head><style>%1"
                "body{font-family:'Segoe UI Variable Text','Microsoft YaHei UI','Segoe UI';font-size:10pt;line-height:1.65;margin:0;}"
                "h1{font-size:18pt;font-weight:600;margin:0 0 6px 0;}"
                "p.lead{font-size:10pt;margin:0 0 18px 0;}"
                "h2{font-size:12pt;font-weight:600;margin:20px 0 10px 0;padding-bottom:6px;}"
                "p{margin:6px 0;} ol,ul{margin-top:6px;margin-bottom:10px;padding-left:20px;} li{margin:5px 0;}"
                "code{font-family:'Cascadia Mono','JetBrains Mono',Consolas,monospace;font-size:9pt;padding:1px 6px;}"
                "table{border-collapse:collapse;width:100%;margin-top:6px;}"
                "th{text-align:left;font-size:9pt;font-weight:600;padding:7px 8px;}"
                "td{padding:8px 8px;vertical-align:top;}"
                "</style></head><body><h1>%2</h1><p class='lead'>%3</p>%4</body></html>")
        .arg(colors, chapter.title, chapter.subtitle, chapter.bodyHtml);
}

WorkflowTarget targetForWorkflow(const QString& workflowId)
{
    const QString id = workflowId.trimmed().toLower();
    if (id == QLatin1String("folder")) return {1, QStringLiteral("folder")};
    if (id == QLatin1String("folder_sync")) return {1, QStringLiteral("folder_sync")};
    if (id == QLatin1String("folder_merge")) return {1, QStringLiteral("folder_merge")};
    if (id == QLatin1String("text") || id == QLatin1String("clipboard")) return {2, QStringLiteral("text")};
    if (id == QLatin1String("text_merge")) return {2, QStringLiteral("text_merge")};
    if (id == QLatin1String("table")) return {3, QStringLiteral("table")};
    if (id == QLatin1String("binary")) return {4, QStringLiteral("binary")};
    if (id == QLatin1String("image") || id == QLatin1String("picture")) return {4, QStringLiteral("image")};
    if (id == QLatin1String("archive")) return {5, QStringLiteral("archive")};
    if (id == QLatin1String("executable")) return {5, QStringLiteral("executable")};
    if (id == QLatin1String("media")) return {5, QStringLiteral("media")};
    if (id == QLatin1String("registry")) return {5, QStringLiteral("registry")};
    if (id == QLatin1String("shortcuts") || id == QLatin1String("cli")) return {6, QStringLiteral("shortcuts")};
    if (id == QLatin1String("about")) return {7, QStringLiteral("about")};
    return {0, QString()};
}

} // namespace helpcontent
