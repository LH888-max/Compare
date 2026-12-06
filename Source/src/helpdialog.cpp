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
        text("快速上手"),
        text("Compare 对比大师是一款专注本地文件与文件夹的差异对比、合并与同步工具。"),
        text("<h2>支持的主要对比类型</h2>"
             "<ul>"
             "<li><b>文件夹比较 / 同步 / 三方合并：</b>递归比较目录结构、大小、修改时间与内容，支持安全同步、批量重命名、回收站删除与三方文件夹合并。</li>"
             "<li><b>文本比较与三方合并：</b>自动识别 UTF-8 / UTF-16 / GB18030，支持语法高亮、行内差异高亮、代码折叠、就地编辑、一键采纳差异块与三方冲突合并。</li>"
             "<li><b>二进制 / 十六进制比较：</b>支持超大文件逐字节比较、差异概览跳转、十六进制查找替换、书签与字节编辑。</li>"
             "<li><b>表格比较：</b>支持 CSV、TSV、HTML 多表与 Excel（.xlsx）工作表及跨格式比较，支持关键列对齐与数值/时间容差。</li>"
             "<li><b>图像与专项格式：</b>支持常见图像逐像素对比与差异图导出；支持 ZIP / TAR / GZ / 7z / RAR 压缩包下钻比较；支持 EXE/DLL 版本信息、音频媒体标签及 .reg 注册表导出文件对比。</li>"
             "</ul>"
             "<h2>常用操作流程</h2>"
             "<ol>"
             "<li>在主页点击对应对比卡片，或直接将两个文件/文件夹拖入窗口，也可点击 <b>剪贴板比较</b>。</li>"
             "<li>按 <code>F5</code> 开始或重新比较，运行中可按 <code>Esc</code> 随时取消。</li>"
             "<li>按 <code>F7 / F8</code> 在差异处之间快速跳转，按 <code>Ctrl+P</code> 打印预览或导出 PDF，或导出 HTML / CSV 差异报告。</li>"
             "<li>按 <code>Ctrl+K</code> 打开全局命令面板，可随时快速检索任意功能、切换主题或打开已保存的会话。</li>"
             "</ol>"
             "<div class='note'><b>大文件提示：</b>二进制比较默认完整扫描并保留前 2000 处差异段；若只需快速判断超大文件是否一致，可在规则中将差异上限设为 1 并开启“达到上限后提前停止”。</div>"));
}

QString shortcutsHtml()
{
    return pageHtml(
        text("快捷键速查"),
        text("常用键盘快捷键与命令行调用入口。"),
        text("<h2>常用快捷键</h2><table>"
             "<tr><th>快捷键</th><th>功能说明</th></tr>"
             "<tr><td><code>Ctrl+K</code></td><td>打开全局命令面板（搜索功能、会话与主题）</td></tr>"
             "<tr><td><code>F5</code> / <code>Esc</code></td><td>开始或重新比较 / 取消当前运行任务</td></tr>"
             "<tr><td><code>F7</code> / <code>F8</code></td><td>跳转到上一处 / 下一处差异或冲突</td></tr>"
             "<tr><td><code>Ctrl+Tab</code> / <code>Ctrl+W</code></td><td>切换 / 关闭当前比较标签页</td></tr>"
             "<tr><td><code>Ctrl+M</code> / <code>Alt+Up</code></td><td>文件夹子会话切换下一文件 / 返回上级文件夹</td></tr>"
             "<tr><td><code>Ctrl+F</code> / <code>F3</code> / <code>Shift+F3</code></td><td>查找 / 查找下一个 / 查找上一个</td></tr>"
             "<tr><td><code>Ctrl+G</code></td><td>跳转到指定行号或十六进制偏移</td></tr>"
             "<tr><td><code>Ctrl+S</code> / <code>Ctrl+O</code></td><td>保存当前修改或会话 / 打开已保存会话</td></tr>"
             "<tr><td><code>Ctrl+P</code></td><td>打印预览或导出 PDF 报告</td></tr>"
             "<tr><td><code>Ctrl+Shift+0…9</code> / <code>Ctrl+0…9</code></td><td>设置 / 跳转到文本编号书签</td></tr>"
             "<tr><td><code>Ctrl+B</code> / <code>Ctrl+Alt+Up/Down</code></td><td>切换 / 跳转到二进制书签</td></tr>"
             "<tr><td><code>Alt</code></td><td>临时呼出或收起顶部经典菜单栏</td></tr>"
             "</table>"
             "<h2>命令行自动化</h2>"
             "<p>在终端中进入安装目录后，可运行 <code>Compare.exe --cli-help</code> 查看全部命令行参数。支持 <code>--binary-compare</code>、<code>--folder-compare</code>、<code>--text-compare</code>、<code>--text-merge</code>、<code>--table-compare</code>、<code>--image-compare</code>、<code>--archive-compare</code>、<code>--executable-compare</code>、<code>--media-compare</code>、<code>--registry-compare</code> 等模式；返回码 <code>0</code> 表示相同，<code>1</code> 表示不同，<code>2</code> 表示错误，<code>3</code> 表示已取消。</p>"));
}

QString softwareInformationHtml()
{
    return pageHtml(
        text("关于 Compare 对比大师"),
        text("纯本地运行的 Windows 文件与文件夹对比、合并与同步工具。"),
        text("<table>"
             "<tr><th>软件名称</th><td>Compare 对比大师</td></tr>"
             "<tr><th>当前版本</th><td>%2</td></tr>"
             "<tr><th>作者</th><td>%1</td></tr>"
             "<tr><th>运行平台</th><td>Windows 10 / 11（64 位）</td></tr>"
             "<tr><th>构建时间</th><td>%3（北京时间）</td></tr>"
             "</table>"
             "<p class='note'><b>隐私说明：</b>Compare 对比大师所有比较与合并操作均在本地完成，不会联网上传您的文件、路径或差异内容。</p>")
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
    setWindowTitle(text("帮助与关于 - Compare 对比大师"));
    resize(820, 560);
    setMinimumSize(640, 440);
    setAttribute(Qt::WA_DeleteOnClose);

    tabs_->setObjectName(QStringLiteral("helpTabs"));
    tabs_->addTab(browser(quickStartHtml(), QStringLiteral("quickStartHelp"), tabs_), text("快速上手"));
    tabs_->addTab(browser(shortcutsHtml(), QStringLiteral("shortcutsCliHelp"), tabs_), text("快捷键速查"));
    tabs_->addTab(browser(softwareInformationHtml(), QStringLiteral("softwareInformation"), tabs_), text("关于"));
    int tabIndex = 0;
    if (page == ShortcutsAndCliPage) tabIndex = 1;
    else if (page == SoftwareInformationPage) tabIndex = 2;
    tabs_->setCurrentIndex(tabIndex);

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
    return text("软件名称：Compare 对比大师\n"
                "主要用途：本地文件与文件夹对比、合并与同步工具。\n"
                "作者：%1\n"
                "适用平台：Windows 10 / 11（64 位）\n"
                "当前版本：%2\n"
                "构建时间：%3（北京时间）")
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
