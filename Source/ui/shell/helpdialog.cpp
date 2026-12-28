#include "helpdialog.h"

#include "apptheme.h"
#include "appversion.h"
#include "diagnosticreport.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QTabBar>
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
        .arg(colors, title, introduction, body);
}

QTextBrowser* browser(const QString& html, const QString& objectName, QWidget* parent)
{
    auto* result = new QTextBrowser(parent);
    result->setObjectName(objectName);
    result->setFrameShape(QFrame::NoFrame);
    result->document()->setDocumentMargin(22);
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
             "<li><b>表格比较：</b>支持 CSV、TSV、JSONL、SQLite、HTML 多表与 Excel（.xlsx / .xlsm / .xls / .ods）跨格式比较，支持关键列对齐、列头右键直配规则与数值/时间容差。</li>"
             "<li><b>图像与专项格式：</b>支持常见图像逐像素对比与差异图导出；支持 ZIP / TAR / GZ / 7z / RAR 压缩包下钻比较与 ZIP/TAR 写入同步；支持 EXE/DLL 版本信息、音频媒体标签及 .reg 注册表导出文件与 Windows 本机注册表只读快照对比。</li>"
             "</ul>"
             "<h2>常用操作流程</h2>"
             "<ol>"
             "<li>在主页点击对应对比卡片，或直接将两个文件/文件夹拖入窗口，也可点击 <b>剪贴板比较</b>。</li>"
             "<li>按 <code>F5</code> 开始或重新比较，运行中可按 <code>Esc</code> 随时取消。</li>"
             "<li>按 <code>F7</code> / <code>F8</code> 在差异处之间快速跳转，按 <code>Ctrl+P</code> 打印预览或导出 PDF。</li>"
             "<li>按 <code>Ctrl+K</code> 打开全局命令面板，可随时快速检索任意功能、切换主题或打开已保存的会话。</li>"
             "</ol>"
             "<table class='note-box' cellpadding='12' cellspacing='0' width='100%'><tr><td class='note-cell'><b>大文件提示：</b>二进制比较默认完整扫描并保留前 2000 处差异段；若只需快速判断超大文件是否一致，可在规则中将差异上限设为 1 并开启“达到上限后提前停止”。</td></tr></table>"));
}

QString shortcutsHtml()
{
    return pageHtml(
        text("快捷键速查"),
        text("常用键盘快捷键与命令行调用入口。"),
        text("<h2>常用快捷键</h2><table>"
             "<tr><th width='32%'>快捷键</th><th>功能说明</th></tr>"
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
             "<p>在终端中运行 <code>Compare.exe --cli-help</code> 可查看全部命令行参数。支持 <code>--binary-compare</code>、<code>--folder-compare</code>、<code>--text-compare</code>、<code>--text-merge</code>、<code>--table-compare</code>、<code>--image-compare</code>、<code>--archive-compare</code>、<code>--executable-compare</code>、<code>--media-compare</code>、<code>--registry-compare</code> 等模式；返回码 <code>0</code> 表示相同，<code>1</code> 表示不同，<code>2</code> 表示错误，<code>3</code> 表示已取消。</p>"));
}

QString softwareInformationHtml()
{
    return pageHtml(
        text("关于 Compare 对比大师"),
        text("纯本地运行的 Windows 文件与文件夹对比、合并与同步工具。"),
        text("<table>"
             "<tr><th width='28%'>项目</th><th>详情</th></tr>"
             "<tr><td>软件名称</td><td><b>Compare 对比大师</b></td></tr>"
             "<tr><td>当前版本</td><td><code>%2</code></td></tr>"
             "<tr><td>作者</td><td>%1</td></tr>"
             "<tr><td>运行平台</td><td>Windows 10 / 11（64 位）</td></tr>"
             "<tr><td>构建时间</td><td>%3（北京时间）</td></tr>"
             "</table>"
             "<table class='note-box' cellpadding='12' cellspacing='0' width='100%'><tr><td class='note-cell'><b>隐私说明：</b>Compare 对比大师所有比较与合并操作均在本地完成，不会联网上传您的文件、路径或差异内容。</td></tr></table>")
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
    resize(860, 560);
    setMinimumSize(660, 440);
    setAttribute(Qt::WA_DeleteOnClose);

    auto* navList = new QListWidget(this);
    navList->setObjectName(QStringLiteral("helpNav"));
    navList->setFixedWidth(182);
    navList->setFrameShape(QFrame::NoFrame);
    navList->setIconSize(QSize(16, 16));
    navList->setSpacing(2);
    auto addNavItem = [navList](const QString& label, apptheme::IconId iconId) {
        auto* item = new QListWidgetItem(apptheme::icon(iconId), label, navList);
        item->setSizeHint(QSize(0, 34));
    };
    addNavItem(text("快速上手"), apptheme::IconId::Help);
    addNavItem(text("快捷键速查"), apptheme::IconId::Keyboard);
    addNavItem(text("关于"), apptheme::IconId::Info);

    tabs_->setObjectName(QStringLiteral("helpTabs"));
    tabs_->setDocumentMode(true);
    tabs_->tabBar()->hide();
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
    navList->setCurrentRow(tabIndex);

    connect(navList, &QListWidget::currentRowChanged, tabs_, &QTabWidget::setCurrentIndex);
    connect(tabs_, &QTabWidget::currentChanged, navList, qOverload<int>(&QListWidget::setCurrentRow));

    auto* sep = new QFrame(this);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);

    auto* body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    body->addWidget(navList);
    body->addWidget(sep);
    body->addWidget(tabs_, 1);

    auto* bottomDivider = new QFrame(this);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Plain);

    auto* copyButton = new QPushButton(text("复制软件信息"), this);
    copyButton->setObjectName(QStringLiteral("copySoftwareInformationButton"));
    auto* diagnosticButton = new QPushButton(text("保存诊断报告..."), this);
    diagnosticButton->setObjectName(QStringLiteral("saveDiagnosticReportButton"));
    auto* closeButton = new QPushButton(text("关闭"), this);
    closeButton->setProperty("primaryAction", true);
    closeButton->setDefault(true);

    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(16, 10, 16, 12);
    buttons->setSpacing(8);
    buttons->addWidget(copyButton);
    buttons->addWidget(diagnosticButton);
    buttons->addStretch();
    buttons->addWidget(closeButton);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(body, 1);
    layout->addWidget(bottomDivider);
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
