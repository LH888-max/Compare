#include "helpdialog.h"

#include "apptheme.h"
#include "appversion.h"
#include "diagnosticreport.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPushButton>
#include <QMessageBox>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString pageHtml(const QString& title, const QString& introduction, const QString& body)
{
    const QString colors = apptheme::isDark()
        ? text("body{background:#1e222a;color:#e6edf3;}"
               "h1{color:#f0f6fc;}h2{color:#60cdff;border-color:#2d3440;}h3{color:#cbd5e1;}"
               "code{background:#28303d;color:#e6edf3;}"
               ".note{background:#1c2b3d;color:#d8ecff;border-color:#4cc2ff;}"
               ".warn{background:#332814;color:#fde68a;border-color:#eab308;}"
               "table,td{background:#1e222a;color:#e6edf3;border-color:#303846;}"
               "th{background:#242a35;color:#e6edf3;border-color:#303846;}")
        : text("body{background:#ffffff;color:#20252b;}"
               "h1{color:#153a5b;}h2{color:#1d5683;border-color:#d8e1e8;}h3{color:#263f54;}"
               "code{background:#eef2f5;color:#20252b;}"
               ".note{background:#eef6fc;color:#20252b;border-color:#2f80b7;}"
               ".warn{background:#fff6df;color:#20252b;border-color:#d79416;}"
               "table,td{background:#ffffff;color:#20252b;border-color:#ccd6df;}"
               "th{background:#edf3f7;color:#20252b;border-color:#ccd6df;}");
    return text("<html><head><style>%1"
                "body{font-family:'Microsoft YaHei UI','Segoe UI';font-size:10pt;line-height:1.55;margin:18px;}"
                "h1{font-size:19pt;margin:0 0 8px 0;}"
                "h2{font-size:13pt;margin:20px 0 6px 0;border-bottom:1px solid;padding-bottom:4px;}"
                "h3{font-size:11pt;margin:15px 0 4px 0;}"
                "p{margin:5px 0;} ol,ul{margin-top:4px;margin-bottom:8px;} li{margin:3px 0;}"
                "code{font-family:'Cascadia Mono','JetBrains Mono',Consolas,monospace;padding:1px 4px;}"
                ".note,.warn{border-left:4px solid;padding:8px 10px;margin:10px 0;white-space:normal;}"
                "table{border-collapse:collapse;width:100%;table-layout:fixed;}td,th{border:1px solid;padding:6px;vertical-align:top;white-space:normal;}"
                "th{text-align:left;}"
                "</style></head><body><h1>%2</h1><p>%3</p>%4</body></html>")
        .arg(colors, title, introduction, body);
}

QTextBrowser* browser(const QString& html, const QString& objectName, QWidget* parent)
{
    QTextBrowser* result = new QTextBrowser(parent);
    result->setObjectName(objectName);
    result->setHtml(html);
    result->setOpenExternalLinks(false);
    return result;
}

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

QString quickStartHtml()
{
    return pageHtml(
        text("快速开始"),
        text("从选择文件到定位差异的最短操作流程。"),
        text("<h2>第一次比较两个文件</h2>"
             "<ol><li>在主窗口点击 <b>打开左侧</b>，选择文件 A。</li>"
             "<li>点击 <b>打开右侧</b>，选择文件 B。</li>"
             "<li>完整比较时保持 A 起始、B 起始和长度为 <code>0</code>，块大小保持默认 <code>64 MB</code>。</li>"
             "<li>点击 <b>开始比对</b> 或按 <code>F5</code>。执行中可按 <code>Esc</code> 取消。</li>"
             "<li>完成后查看状态栏的结果、耗时、速度和差异数量。</li>"
             "<li>点击左侧差异概览中的色块，或按 <code>F7/F8</code>，在差异之间移动。</li>"
             "<li>需要留档时选择 <b>文件 → 导出差异报告</b>。</li></ol>"
             "<div class='note'><b>超大文件建议：</b>普通比较保持默认自动模式：完整扫描输入范围，并有界保留前 2000 个差异段。只想快速判断是否不同，可在参数中把保留上限设为 1，并启用“达到保留上限后提前停止”。</div>"
             "<h2>如何打开其他比较功能</h2>"
             "<p>优先打开主窗口的 <b>会话 → 新建会话</b> 菜单，按类型进入二进制、文件夹、文本、三方文本合并、三方文件夹合并、图像、ZIP/ZIP64、CSV/TSV、EXE/DLL、媒体标签和注册表导出比较。工具栏 <b>工作台</b> 仍可回到会话主页；文件菜单保留兼容入口。功能会在主窗口中打开，不会反复弹出大型窗口；再次选择同一功能会恢复上次状态。每个工作区都按“选择输入 → 设置规则 → 开始 → 查看/筛选结果 → 导出”的顺序操作。</p>"
             "<h2>结果怎么看</h2>"
             "<ul><li><b>相同：</b>所选范围内没有检测到差异。</li>"
             "<li><b>不同：</b>差异概览和双栏视图标出当前保留的差异段。</li>"
             "<li><b>达到保留上限：</b>状态会明确说明是已完整扫描但只保留前 N 处，还是为了快速判断而提前停止、后续范围尚未扫描。</li>"
              "<li><b>读取失败或文件变化：</b>不要把结果当作完整比较，先确认文件仍存在、可读且比较期间没有被其他程序修改。</li></ul>"));
}

QString featuresHtml()
{
    return pageHtml(
        text("全部功能与操作方法"),
        text("以下按软件中的实际入口逐项说明每个功能如何使用。"),
        text("<h2>1. 二进制 / 十六进制比较</h2>"
             "<p><b>入口：</b>主窗口。<b>操作：</b>选择左右文件后即可点击“开始比对”。默认自动模式完整扫描并有界保留差异；“规则”只覆盖两侧起始偏移、比较长度、块大小、保留上限和快速提前停止，“格式”只控制每行显示 1–256 字节，不提供内容转换或完整文件格式表达式。长度为 0 表示比较到较短剩余范围末尾。左侧概览定位全局差异，双栏显示当前窗口的十六进制与字符内容。</p>"
             "<h3>差异导航与指定偏移</h3><p>用“上一处/下一处”或 F7/F8 移动；用 Ctrl+G 输入十进制或 0x 十六进制偏移；点击差异概览色块可直接跳转。勾选“仅显示差异”可折叠大段相同区域。</p>"
             "<h3>搜索、替换与书签</h3><p>按 Ctrl+F，选择左侧或右侧并输入十六进制字节、带通配符的字节模式或 UTF-8 文本；F3/Shift+F3 查找下一个/上一个。找到后可替换当前匹配或全部匹配。Ctrl+B 切换当前位置书签，Ctrl+Alt+Up/Down 在书签间移动。替换和编辑会修改文件，保存前请保留备份。</p>"
             "<h3>字节编辑</h3><p>在十六进制栏选择字节后直接输入两位十六进制值，或从“编辑”菜单插入 00、删除当前字节、撤销和重做。任一编辑会立即废止旧差异；左右当前内容合计不超过 4 MiB 时，停止输入 350 ms 后会用临时快照动态重比且不修改原文件。超限时先保存修改，再按 F5 重新比较。选择“保存左侧字节修改”或“保存右侧字节修改”后才写入文件；保存采用临时文件替换，并会拒绝覆盖已被外部改变的文件。</p>"
             "<h3>会话与报告</h3><p>Ctrl+S 将路径、范围、参数和书签保存为 .bfcsession；Ctrl+O 恢复。Ctrl+Shift+E 将当前二进制结果导出为 UTF-8 CSV。报告只包含当前保留的差异段，达到上限时应结合报告中的状态判断完整性。</p>"

             "<h2>2. 递归文件夹比较</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较文件夹，或 Ctrl+Shift+D。<b>操作：</b>选择左右根目录；需要时填写用分号分隔的包含/排除通配符；选择精确内容比较或仅按大小；可启用修改时间和容差；点击开始。结果可筛选相同、不同、仅左、仅右和错误。双击共同文件回到十六进制比较。选中结果后可明确复制到另一侧，或预览同步建议；覆盖前程序会再次确认。当前版本的文件夹同步在此页面内打开预览，尚不是独立同步会话。可导出 CSV 文件夹报告。</p>"

             "<h2>3. 流式文本比较与双栏编辑</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较文本，或 Ctrl+Shift+T。<b>操作：</b>选择两侧 UTF-8 文本；按需启用忽略空白/大小写，设置重同步前瞻和差异上限；开始后查看修改、仅左和仅右记录。双击差异可回主窗口查看对应字节，或打开双栏编辑器。主窗格支持 0–9 编号书签：Ctrl+Shift+数字切换当前比较行书签，Ctrl+数字转到书签；过滤隐藏目标行时会切回全部。编辑器支持同步滚动、查找替换、采用左侧/右侧差异及分别保存。任一编辑都会使旧差异失效，保存后需重新比较。可导出文本 CSV 报告。</p>"

             "<h2>4. 三方文本合并</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 三方合并文本，或 Ctrl+Shift+G。<b>操作：</b>依次选择基准版、左侧修改版、右侧修改版；开始合并后查看自动合并和冲突统计；在结果编辑区处理冲突标记，再选择输出路径保存。此功能会整体载入有界 UTF-8 文本，不适合上百 GB 文件。</p>"

             "<h2>5. 图像像素比较</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较图像，或 Ctrl+Shift+I。<b>操作：</b>选择两张 Qt 可解码图像，设置 0–255 通道容差并决定是否比较 Alpha；开始后查看左右预览、红色差异图、差异像素数、最大通道差和差异边界。可用 F7/F8 在差异区域间移动，并同步放大、缩小、适应窗口、左/右转 90°及水平/垂直翻转三块预览。“保存差异图”原子写入原始 PNG，不包含黄色当前区域框。预览变换不会修改像素比较结论、差异图数据或输入文件。容差 0 表示逐通道精确比较。</p>"

             "<h2>6. ZIP / ZIP64 压缩包比较</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较 ZIP/ZIP64，或 Ctrl+Shift+Z。<b>操作：</b>选择两个 ZIP；决定是否把 DOS 时间戳计入判断；开始后按条目路径查看仅左、仅右和属性/内容指纹不同。可原子导出本次成功比较的全部条目 JSON，界面显示筛选不会改变报告范围。默认依据未压缩大小和 CRC32，不会解压并逐字节比较条目，也不支持跨卷 ZIP。</p>"

             "<h2>7. CSV / TSV 表格比较</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较 CSV/TSV 表格，或 Ctrl+Shift+B。<b>操作：</b>选择文件和分隔符；设置是否有表头、关键列、附加关键列、忽略列、空白/大小写、数字和时间容差。无序数据可启用按复合关键列外部排序，并设置排序内存和临时目录；临时空间可能达到或超过输入总大小。开始后筛选差异，查看记录号、关键值、变化列和预览，并导出 CSV 报告。</p>"

             "<h2>8. EXE / DLL 版本信息比较</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较 EXE/DLL 版本信息，或 Ctrl+Shift+V。<b>操作：</b>选择两个 Windows PE 文件并开始；逐项查看文件版本、产品版本、公司、说明、产品名、原始文件名、版权和 PE 头属性是否相同；可只显示不同项并导出 CSV 报告。此功能比较元数据，不比较完整程序字节。</p>"

             "<h2>9. 音频媒体标签比较</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较音频媒体标签，或 Ctrl+Shift+M。<b>操作：</b>选择两侧 MP3、FLAC、WAV/RF64、Ogg Vorbis/Opus 或 MP4/M4A 文件；开始后查看标签、流信息和封面/未知块哈希，可只显示不同字段并导出 CSV。它不会比较音频波形或完整编码数据。</p>"

             "<h2>10. .reg 注册表导出比较</h2>"
             "<p><b>入口：</b>会话 → 新建会话 → 比较 .reg 注册表导出，或 Ctrl+Shift+R。<b>操作：</b>先用 Windows 注册表编辑器导出两份 .reg 文件，再在本软件选择左右文件；设置外部排序内存和临时目录后开始。结果按规范化的键和值比较，可筛选并导出 CSV。软件不会连接、读取或修改当前系统注册表。</p>"

              "<h2>11. 左右互换、取消和重新加载</h2>"
              "<p>Ctrl+Shift+S 互换主窗口左右文件及对应起始偏移；F5 使用当前参数开始或重新执行比较；Esc 只取消正在运行的后台任务，空闲时不会关闭嵌入工作流。失败后开始按钮显示“重试”，修正输入或规则后可按 F5 再试。比较期间不要移动、覆盖或继续写入输入文件。</p>"));
}

QString shortcutsHtml()
{
    return pageHtml(
        text("快捷键与命令行"),
        text("常用键盘操作以及适合批处理、计划任务和 CI 的无界面入口。"),
        text("<h2>快捷键</h2><table>"
             "<tr><th>快捷键</th><th>功能</th></tr>"
             "<tr><td>F5 / Esc</td><td>开始或重新比较 / 仅在任务运行时取消</td></tr>"
             "<tr><td>F7 / F8</td><td>上一处 / 下一处差异、冲突或图像区域</td></tr>"
             "<tr><td>Ctrl+G</td><td>跳转到偏移</td></tr>"
             "<tr><td>Ctrl+F、F3、Shift+F3</td><td>查找、下一个、上一个</td></tr>"
             "<tr><td>Ctrl+B、Ctrl+Alt+Up/Down</td><td>切换书签、上一/下一书签</td></tr>"
             "<tr><td>Ctrl+Shift+0…9、Ctrl+0…9</td><td>切换 / 转到文本编号书签</td></tr>"
             "<tr><td>Ctrl+S / Ctrl+O</td><td>保存当前修改或会话 / 载入比较会话</td></tr>"
             "<tr><td>Ctrl+Shift+D/T/G/I/Z/B/V/M/R</td><td>文件夹 / 文本 / 三方合并 / 图像 / ZIP / 表格 / EXE-DLL / 媒体 / 注册表比较</td></tr>"
             "<tr><td>Ctrl+Shift+S / Ctrl+Shift+E</td><td>左右互换 / 导出二进制差异报告</td></tr></table>"
             "<h2>各工作流导出范围</h2><table>"
             "<tr><th>工作流</th><th>导出内容</th></tr>"
             "<tr><td>二进制</td><td>当前有界保留的差异及完整性状态</td></tr>"
             "<tr><td>文件夹</td><td>当前筛选后可见的结果</td></tr>"
             "<tr><td>文本</td><td>当前有界保留的差异及完整性状态</td></tr>"
             "<tr><td>三方合并</td><td>当前可编辑合并结果，原子写入一个目标文件</td></tr>"
             "<tr><td>图像</td><td>原始 PNG 差异图，不含黄色导航框</td></tr>"
             "<tr><td>ZIP/ZIP64</td><td>本次成功比较的全部条目，不受显示筛选影响</td></tr>"
             "<tr><td>表格</td><td>当前有界保留的差异及完整性状态</td></tr>"
             "<tr><td>EXE/DLL</td><td>全部已读取的版本和 PE 字段</td></tr>"
             "<tr><td>媒体</td><td>全部已读取的媒体标签和流字段</td></tr>"
             "<tr><td>注册表</td><td>当前有界保留的差异</td></tr></table>"
             "<h2>命令行使用</h2>"
             "<p>在命令提示符或 PowerShell 中进入 EXE 所在目录。先运行 <code>Compare.exe --cli-help</code> 查看当前版本全部参数，运行 <code>--cli-version</code> 查看版本。</p>"
             "<h3>二进制比较</h3><p><code>Compare.exe --binary-compare &quot;D:\\data\\left.bin&quot; &quot;D:\\data\\right.bin&quot; --buffer-mib 64 --max-differences 2000 --report &quot;D:\\reports\\binary.csv&quot;</code></p>"
             "<h3>其他模式</h3><ul>"
             "<li><code>--folder-compare 左目录 右目录</code>：递归文件夹比较。</li>"
             "<li><code>--text-compare 左文本 右文本</code>：流式文本比较。</li>"
             "<li><code>--text-merge 基准 左 右 --merge-output 输出</code>：三方文本合并。</li>"
             "<li><code>--table-compare 左表 右表</code>：CSV/TSV、UTF-8 HTML 单表或 XLSX 工作表比较；XLSX 可用 <code>--xlsx-sheet 名称</code> 指定工作表。</li>"
             "<li><code>--image-compare 左图 右图</code>：图像像素比较。</li>"
             "<li><code>--archive-compare 左ZIP 右ZIP</code>：ZIP/ZIP64 目录比较。</li>"
             "<li><code>--executable-compare 左EXE 右EXE</code>：PE 版本信息比较。</li>"
             "<li><code>--media-compare 左媒体 右媒体</code>：媒体标签比较。</li>"
             "<li><code>--registry-compare 左reg 右reg</code>：注册表导出比较。</li></ul>"
             "<p>标准输出为单行 JSON；<code>--progress</code> 把进度写到标准错误；<code>--report</code> 原子生成相应 CSV 报告。退出码 0 表示相同，1 表示不同，2 表示参数或读写错误，3 表示取消。</p>"
              "<div class='note'>命令行参数较多且会随版本演进，脚本应以本机 <code>--cli-help</code> 的输出为准。</div>"));
}

QString limitsHtml()
{
    return pageHtml(
        text("超大文件建议与已知限制"),
        text("如何在上百 GB 文件上控制时间、内存和结果规模，并正确理解当前验证边界。"),
        text("<h2>推荐设置</h2><ul>"
             "<li>一般二进制比较保持默认 64 MiB 缓冲。更大的缓冲不保证更快，应在目标磁盘和真实文件上重复测量。</li>"
             "<li>普通比较：保持默认自动模式，完整扫描输入范围并只保留有限结果。</li>"
             "<li>只判断是否不同：在高级参数中把保留上限设为 1，并启用达到上限后提前停止。</li>"
             "<li>只在确认差异数量可控时启用“显示全部差异段”，否则可能大量占用内存并拖慢界面。</li>"
             "<li>比较期间避免杀毒扫描、备份、同步或其他高磁盘负载；确保输入文件不会继续写入。</li></ul>"
             "<h2>耗时如何理解</h2><p>精确比较必须读取两侧数据。比较 300 GB 范围意味着通常要读取约 600 GB 的输入数据，速度主要受两侧文件所在磁盘、缓存状态和文件差异分布影响。大部分相同时，程序可用大块 memcmp 快速跳过；密集差异需要更多逐字节处理。</p>"
             "<h2>已经验证与尚未验证</h2>"
             "<p>当前已有用户报告：V2.0 对约 250 GB 文件执行十六进制比较耗时约 7–8 分钟；因缺少完整硬件、场景、日志、峰值内存和复核信息，这只是初步记录。V2.3 已完成本机 512 MiB、多缓冲配对基准和自动测试。</p>"
             "<div class='warn'><b>尚未完成真实 300 GB 客户硬件验证。</b>本软件采用 64 位偏移、流式读取和有界差异设计，但这不等同于已证明所有 300 GB 文件、磁盘和差异场景都达到某个固定速度。</div>"
             "<h2>重要限制</h2><ul>"
             "<li>文本流式比较面向 UTF-8；三方合并和双栏文本编辑是有界内存功能，不具备上百 GB 整体编辑能力。</li>"
             "<li>图像必须完整解码到像素内存，流式二进制内存保证不适用于超大压缩图像。</li>"
             "<li>ZIP 使用大小和 CRC32 判断条目内容，不逐条解压验证，且不支持跨卷 ZIP。</li>"
             "<li>表格和注册表外部排序可能占用达到或超过两侧输入总大小的临时磁盘空间。</li>"
             "<li>EXE/DLL 功能只比较 Windows PE 元数据；媒体功能只比较支持格式的标签和有界元数据。</li>"
              "<li>任何报告都应结合“是否达到差异上限、是否停止、是否失败”一起解释。</li></ul>"));
}

QString softwareInformationHtml()
{
    return pageHtml(
        text("软件信息"),
        text("帮助用户确认当前软件是什么、能做什么，以及是否适用于本机。"),
        text("<table>"
             "<tr><th>软件名称</th><td>Compare</td></tr>"
             "<tr><th>主要用途</th><td>比较二进制文件、文件夹、文本、图像、压缩包、表格及常见文件元数据，定位差异并导出报告。</td></tr>"
             "<tr><th>作者</th><td>%1</td></tr>"
             "<tr><th>适用平台</th><td>Windows 10 / 11 64 位</td></tr>"
             "<tr><th>当前版本</th><td>%2</td></tr>"
             "<tr><th>编译时间</th><td>%3（北京时间）</td></tr>"
             "</table>"
             "<p class='note'>Compare 在本机读取用户选择的文件，不会自动上传文件、文件路径或差异内容。需要了解具体功能时，请查看“全部功能”标签页。</p>")
            .arg(text(BINARY_FILE_COMPARER_AUTHOR))
            .arg(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION))
            .arg(formattedBuildTime()));
}

} // namespace

HelpDialog::HelpDialog(Page page, QWidget* parent)
    : QDialog(parent),
      tabs_(new QTabWidget(this))
{
    setObjectName(QStringLiteral("helpDialog"));
    setWindowTitle(text("Compare 帮助与软件信息"));
    resize(860, 600);
    setMinimumSize(680, 460);
    setAttribute(Qt::WA_DeleteOnClose);

    tabs_->setObjectName(QStringLiteral("helpTabs"));
    tabs_->addTab(browser(quickStartHtml(), QStringLiteral("quickStartHelp"), tabs_), text("快速开始"));
    tabs_->addTab(browser(featuresHtml(), QStringLiteral("featuresHelp"), tabs_), text("全部功能"));
    tabs_->addTab(browser(shortcutsHtml(), QStringLiteral("shortcutsCliHelp"), tabs_), text("快捷键与 CLI"));
    tabs_->addTab(browser(limitsHtml(), QStringLiteral("largeFilesHelp"), tabs_), text("大文件与限制"));
    tabs_->addTab(browser(softwareInformationHtml(), QStringLiteral("softwareInformation"), tabs_), text("软件信息"));
    tabs_->setCurrentIndex(static_cast<int>(page));

    QPushButton* copyButton = new QPushButton(text("复制软件信息"), this);
    copyButton->setObjectName(QStringLiteral("copySoftwareInformationButton"));
    QPushButton* diagnosticButton = new QPushButton(text("保存诊断报告..."), this);
    diagnosticButton->setObjectName(QStringLiteral("saveDiagnosticReportButton"));
    QPushButton* closeButton = new QPushButton(text("关闭"), this);
    closeButton->setDefault(true);

    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(copyButton);
    buttons->addWidget(diagnosticButton);
    buttons->addStretch();
    buttons->addWidget(closeButton);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addWidget(tabs_, 1);
    layout->addLayout(buttons);

    connect(copyButton, &QPushButton::clicked, this, &HelpDialog::copySoftwareInformation);
    connect(diagnosticButton, &QPushButton::clicked, this, &HelpDialog::saveDiagnosticReport);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
}

QString HelpDialog::softwareInformationText()
{
    return text("软件名称：Compare\n"
                "主要用途：比较二进制文件、文件夹、文本、图像、压缩包、表格及常见文件元数据，定位差异并导出报告。\n"
                "作者：%1\n"
                "适用平台：Windows 10 / 11 64 位\n"
                "当前版本：%2\n"
                "编译时间：%3（北京时间）")
        .arg(text(BINARY_FILE_COMPARER_AUTHOR))
        .arg(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION))
        .arg(formattedBuildTime());
}

void HelpDialog::copySoftwareInformation()
{
    QGuiApplication::clipboard()->setText(softwareInformationText());
}

void HelpDialog::saveDiagnosticReport()
{
    const QString suggested = text("Compare_Diagnostic_%1.txt")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QString path = QFileDialog::getSaveFileName(
        this, text("保存诊断报告"), suggested, text("文本文件 (*.txt)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!diagnostics::saveReport(path, &error)) {
        QMessageBox::warning(this, text("保存失败"), error);
        return;
    }
    QMessageBox::information(this, text("保存完成"), text("诊断报告已保存。"));
}
