#include "helpdialog.h"

#include "apptheme.h"
#include "appversion.h"
#include "diagnosticreport.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPushButton>
#include <QMessageBox>
#include <QScrollBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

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

QString pageHtml(const QString& title, const QString& introduction, const QString& body)
{
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QString canvas = hexRgb(tk.canvas);
    const QString surface = hexRgb(tk.surface);
    const QString sunken = hexRgb(tk.sunken);
    const QString border = hexRgb(tk.borderOpaque);
    const QString textPrimary = hexRgb(tk.textPrimary);
    const QString textSecondary = hexRgb(tk.textSecondary);
    const QString accent = hexRgb(tk.accent);
    const QString noteBg = hexRgb(apptheme::blendOver(withAlpha(tk.accent, dark ? 42 : 24), tk.surface));
    const QString warnBg = hexRgb(apptheme::blendOver(withAlpha(tk.warning, dark ? 46 : 32), tk.surface));
    const QString warnBorder = hexRgb(tk.warning);

    const QString colors = text(
        "body{background:%1;color:%2;}"
        "h1{color:%2;}h2{color:%3;border-color:%4;}h3{color:%5;}"
        "code{background:%6;color:%2;}"
        ".note{background:%7;color:%2;border-color:%3;}"
        ".warn{background:%8;color:%2;border-color:%9;}"
        "table,td{background:%10;color:%2;border-color:%4;}"
        "th{background:%6;color:%2;border-color:%4;}")
        .arg(canvas, textPrimary, accent, border, textSecondary,
             sunken, noteBg, warnBg, warnBorder, surface);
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
    setProperty("bfcThemeAware", true);
    setWindowTitle(text("帮助与关于 - Compare 对比大师"));
    resize(820, 560);
    setMinimumSize(640, 440);
    setAttribute(Qt::WA_DeleteOnClose);

    tabs_->setObjectName(QStringLiteral("helpTabs"));
    quickStartBrowser_ = browser(quickStartHtml(), QStringLiteral("quickStartHelp"), tabs_);
    shortcutsBrowser_ = browser(shortcutsHtml(), QStringLiteral("shortcutsCliHelp"), tabs_);
    aboutBrowser_ = browser(softwareInformationHtml(), QStringLiteral("softwareInformation"), tabs_);
    tabs_->addTab(quickStartBrowser_, text("快速上手"));
    tabs_->addTab(shortcutsBrowser_, text("快捷键速查"));
    tabs_->addTab(aboutBrowser_, text("关于"));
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

void HelpDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        refreshContent();
    }
}

void HelpDialog::refreshContent()
{
    const auto updateBrowser = [](QTextBrowser* target, const QString& html) {
        if (!target) return;
        const int scrollPos = target->verticalScrollBar() ? target->verticalScrollBar()->value() : 0;
        target->setHtml(html);
        if (target->verticalScrollBar()) target->verticalScrollBar()->setValue(scrollPos);
    };
    updateBrowser(quickStartBrowser_, quickStartHtml());
    updateBrowser(shortcutsBrowser_, shortcutsHtml());
    updateBrowser(aboutBrowser_, softwareInformationHtml());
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
