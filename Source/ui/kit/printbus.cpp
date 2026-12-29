#include "printbus.h"
#include "appleprintpreviewdialog.h"
#include "apptheme.h"
#include "atomicdocumentwriter.h"
#include "i18n.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPageLayout>
#include <QPageSize>
#include <QPagedPaintDevice>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QRegularExpression>
#include <QTextDocument>

namespace {


QString sanitizeHtmlForPrint(const QString& raw)
{
    QString cleaned = raw;
    static const QRegularExpression scriptRe(
        QStringLiteral("<script\\b[^>]*>.*?</script>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression filterDivRe(
        QStringLiteral("<div\\s+class=['\"]filters['\"][^>]*>.*?</div>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    cleaned.remove(scriptRe);
    cleaned.remove(filterDivRe);
    return cleaned;
}

void paintImageToDevice(const printbus::PrintJob& job,
                        QPagedPaintDevice* device,
                        const QRectF& pageRectPx,
                        qreal dpi)
{
    QPainter painter(device);
    if (!painter.isActive()) {
        return;
    }
    const QRectF page = pageRectPx;
    const qreal safeDpi = qMax(72.0, dpi);
    const qreal margin = safeDpi * 0.25;
    QRectF content = page.adjusted(margin, margin, -margin, -margin);

    const QString uiFontFamily = i18n::isEnglish()
        ? QStringLiteral("Segoe UI")
        : QStringLiteral("Microsoft YaHei UI");
    const apptheme::Tokens tk = apptheme::tokens(false);
    QFont titleFont(uiFontFamily);
    titleFont.setPointSize(14);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(tk.textPrimary);
    const qreal titleH = painter.fontMetrics().height() * 1.4;
    painter.drawText(QRectF(content.left(), content.top(), content.width(), titleH),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     job.title.isEmpty() ? i18n::tr("Compare 图像比较报告") : job.title);

    QFont bodyFont(uiFontFamily);
    bodyFont.setPointSize(9);
    painter.setFont(bodyFont);
    painter.setPen(tk.textSecondary);
    const qreal summaryH = painter.fontMetrics().height() * 2.4;
    painter.drawText(QRectF(content.left(), content.top() + titleH, content.width(), summaryH),
                     Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                     job.imageSummary);

    const qreal gridTop = content.top() + titleH + summaryH + safeDpi * 0.12;
    const qreal gridH = qMax(100.0, content.bottom() - gridTop);
    const qreal gap = safeDpi * 0.15;
    const qreal cellW = (content.width() - gap * 2.0) / 3.0;
    const qreal captionH = painter.fontMetrics().height() * 1.4;

    const struct Panel {
        QString label;
        QImage image;
    } panels[3] = {
        {i18n::tr("左侧图像 A"), job.leftImage},
        {i18n::tr("右侧图像 B"), job.rightImage},
        {i18n::tr("差异图"), job.diffImage}
    };

    for (int i = 0; i < 3; ++i) {
        const qreal x = content.left() + i * (cellW + gap);
        const QRectF box(x, gridTop, cellW, gridH);
        painter.setPen(QPen(tk.borderOpaque, 1.0));
        painter.setBrush(tk.canvas);
        painter.drawRect(box);

        painter.setPen(tk.textPrimary);
        painter.drawText(QRectF(box.left() + 6, box.top() + 4, box.width() - 12, captionH),
                         Qt::AlignLeft | Qt::AlignVCenter, panels[i].label);

        const QRectF imgArea(box.left() + 8, box.top() + captionH + 6,
                             qMax(10.0, box.width() - 16),
                             qMax(10.0, box.height() - captionH - 14));
        if (panels[i].image.isNull()) {
            painter.setPen(tk.textSecondary);
            painter.drawText(imgArea, Qt::AlignCenter, i18n::tr("无图像"));
        } else {
            const QSizeF scaled = QSizeF(panels[i].image.size())
                .scaled(imgArea.size(), Qt::KeepAspectRatio);
            const QRectF target(
                imgArea.left() + (imgArea.width() - scaled.width()) / 2.0,
                imgArea.top() + (imgArea.height() - scaled.height()) / 2.0,
                scaled.width(), scaled.height());
            painter.drawImage(target, panels[i].image);
        }
    }
}

void paintImageJob(const printbus::PrintJob& job, QPrinter* printer)
{
    paintImageToDevice(job, printer, printer->pageRect(QPrinter::DevicePixel),
                       static_cast<qreal>(printer->resolution()));
}

} // namespace

namespace printbus {

void configurePrinter(QPrinter* printer, bool landscape)
{
    if (!printer) return;
    printer->setPageSize(QPageSize(QPageSize::A4));
    printer->setPageOrientation(landscape ? QPageLayout::Landscape : QPageLayout::Portrait);
    printer->setPageMargins(QMarginsF(10.0, 10.0, 10.0, 10.0), QPageLayout::Millimeter);
}

void paintJob(const PrintJob& job, QPrinter* printer)
{
    if (!printer) return;
    if (!job.leftImage.isNull() || !job.rightImage.isNull() || !job.diffImage.isNull()) {
        paintImageJob(job, printer);
        return;
    }
    QTextDocument doc;
    doc.setDefaultFont(QFont(i18n::isEnglish() ? QStringLiteral("Segoe UI") : QStringLiteral("Microsoft YaHei UI"), 9));
    doc.setHtml(sanitizeHtmlForPrint(job.html));
    doc.setPageSize(printer->pageRect(QPrinter::Point).size());
    doc.print(printer);
}

bool exportPdf(const PrintJob& job, const QString& pdfPath, QString* error)
{
    const QString trimmed = pdfPath.trimmed();
    if (trimmed.isEmpty()) {
        if (error) *error = i18n::tr("PDF 输出路径不能为空。");
        return false;
    }
    const bool hasContent = !job.html.trimmed().isEmpty()
        || !job.leftImage.isNull() || !job.rightImage.isNull() || !job.diffImage.isNull();
    if (!hasContent) {
        if (error) *error = i18n::tr("当前没有可打印或导出的比较结果。");
        return false;
    }
    const QFileInfo fi(trimmed);
    if (!fi.dir().exists()) {
        if (error) *error = i18n::tr("PDF 输出目录不存在：") + QDir::toNativeSeparators(fi.dir().path());
        return false;
    }

    const QString tempPath = trimmed + QStringLiteral(".compare-pdf-%1-%2.tmp")
        .arg(QCoreApplication::applicationPid())
        .arg(QDateTime::currentMSecsSinceEpoch());
    QFile::remove(tempPath);
    {
        QPdfWriter writer(tempPath);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setPageOrientation(job.landscape ? QPageLayout::Landscape : QPageLayout::Portrait);
        writer.setPageMargins(QMarginsF(10.0, 10.0, 10.0, 10.0), QPageLayout::Millimeter);
        writer.setResolution(150);
        if (!job.leftImage.isNull() || !job.rightImage.isNull() || !job.diffImage.isNull()) {
            const QRectF pagePx = writer.pageLayout().paintRectPixels(writer.resolution());
            paintImageToDevice(job, &writer, pagePx, static_cast<qreal>(writer.resolution()));
        } else {
            QTextDocument doc;
            doc.setDefaultFont(QFont(
                i18n::isEnglish() ? QStringLiteral("Segoe UI") : QStringLiteral("Microsoft YaHei UI"),
                9));
            doc.setHtml(sanitizeHtmlForPrint(job.html));
            doc.setPageSize(writer.pageLayout().paintRectPoints().size());
            doc.print(&writer);
        }
    }

    QFile check(tempPath);
    if (!check.exists() || check.size() < 16 || !check.open(QIODevice::ReadOnly)) {
        QFile::remove(tempPath);
        if (error) *error = i18n::tr("无法写入 PDF 文件，请检查目录权限或文件是否被占用。");
        return false;
    }
    const QByteArray head = check.read(5);
    check.close();
    if (head != "%PDF-") {
        QFile::remove(tempPath);
        if (error) *error = i18n::tr("生成的 PDF 文件头异常，导出未成功。");
        return false;
    }
    const bool committed = atomicwriter::writeStream(
        trimmed,
        [&tempPath](QIODevice& target, QString* writerErr) {
            QFile tempIn(tempPath);
            if (!tempIn.open(QIODevice::ReadOnly)) {
                if (writerErr) *writerErr = i18n::tr("无法读取临时 PDF 文件。");
                return false;
            }
            while (!tempIn.atEnd()) {
                const QByteArray chunk = tempIn.read(256 * 1024);
                if (chunk.isEmpty() || target.write(chunk) != chunk.size()) {
                    tempIn.close();
                    if (writerErr) *writerErr = i18n::tr("写入目标 PDF 文件失败。");
                    return false;
                }
            }
            tempIn.close();
            return true;
        },
        nullptr,
        error);
    QFile::remove(tempPath);
    return committed;
}

void preview(QWidget* parent, const PrintJob& job)
{
    const bool hasContent = !job.html.trimmed().isEmpty()
        || !job.leftImage.isNull() || !job.rightImage.isNull() || !job.diffImage.isNull();
    if (!hasContent) {
        QMessageBox::information(parent, i18n::tr("打印预览"), i18n::tr("当前没有可打印的比较结果，请先完成比较。"));
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    configurePrinter(&printer, job.landscape);
    ApplePrintPreviewDialog dialog(&printer, parent);
    const QString cleanTitle = job.title.trimmed();
    dialog.setWindowTitle(cleanTitle.isEmpty()
                              ? i18n::tr("打印预览")
                              : (i18n::tr("打印预览 — ") + cleanTitle));
    dialog.setExportPdfHandler([&dialog, job]() {
        promptExportPdf(&dialog, job);
    });
    QObject::connect(&dialog, &ApplePrintPreviewDialog::paintRequested,
                     [job](QPrinter* target) { paintJob(job, target); });
    dialog.exec();
}

bool promptExportPdf(QWidget* parent, const PrintJob& job, QString* savedPath)
{
    const bool hasContent = !job.html.trimmed().isEmpty()
        || !job.leftImage.isNull() || !job.rightImage.isNull() || !job.diffImage.isNull();
    if (!hasContent) {
        QMessageBox::information(parent, i18n::tr("导出 PDF"), i18n::tr("当前没有可导出的比较结果，请先完成比较。"));
        return false;
    }
    const QString suggested = job.suggestedPdfName.isEmpty()
        ? QStringLiteral("Compare_Report.pdf") : job.suggestedPdfName;
    QString path = QFileDialog::getSaveFileName(
        parent, i18n::tr("导出 PDF 报告"), suggested, i18n::tr("PDF 文档 (*.pdf)"));
    if (path.isEmpty()) {
        return false;
    }
    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
        path += QStringLiteral(".pdf");
    }
    QString error;
    if (!exportPdf(job, path, &error)) {
        QMessageBox::warning(parent, i18n::tr("导出 PDF 失败"), error);
        return false;
    }
    if (savedPath) *savedPath = path;
    return true;
}

QString buildTableHtml(const QString& title,
                       const QVector<QPair<QString, QString>>& summary,
                       const QStringList& headers,
                       const QVector<QStringList>& rows)
{
    const auto esc = [](const QString& s) {
        QString out;
        out.reserve(s.size() + 8);
        for (QChar ch : s) {
            if (ch == QLatin1Char('&')) out += QLatin1String("&amp;");
            else if (ch == QLatin1Char('<')) out += QLatin1String("&lt;");
            else if (ch == QLatin1Char('>')) out += QLatin1String("&gt;");
            else if (ch == QLatin1Char('"')) out += QLatin1String("&quot;");
            else out += ch;
        }
        return out;
    };
    const apptheme::Tokens tk = apptheme::tokens(false);
    const QColor borderRgb = apptheme::blendOver(tk.borderStrong, tk.surface);
    const QString cssFont = i18n::isEnglish()
        ? QStringLiteral("'Segoe UI Variable Text','Segoe UI',sans-serif")
        : QStringLiteral("'Microsoft YaHei UI','Segoe UI',sans-serif");
    QString html;
    html += QStringLiteral("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><style>"
                           "body{font-family:%6;font-size:10pt;color:%1;margin:16px;}"
                           "h1{font-size:14pt;margin:0 0 8px 0;color:%1;}"
                           "table{border-collapse:collapse;width:100%;margin-top:10px;}"
                           "th,td{border:1px solid %2;padding:4px 7px;text-align:left;vertical-align:top;}"
                           "th{background:%3;font-weight:600;}"
                           "tr:nth-child(even) td{background:%4;}"
                           ".meta{font-size:9pt;color:%5;margin-bottom:8px;}"
                           "</style></head><body><h1>")
                .arg(apptheme::toCssRgba(tk.textPrimary),
                     apptheme::toCssRgba(borderRgb),
                     apptheme::toCssRgba(tk.sunken),
                     apptheme::toCssRgba(tk.canvas),
                     apptheme::toCssRgba(tk.textSecondary),
                     cssFont)
        + esc(title) + QStringLiteral("</h1><div class=\"meta\">");
    for (const auto& kv : summary) {
        html += QStringLiteral("<div><b>") + esc(kv.first) + QStringLiteral("：</b>")
            + esc(kv.second) + QStringLiteral("</div>");
    }
    html += QStringLiteral("</div><table><thead><tr>");
    for (const QString& h : headers) {
        html += QStringLiteral("<th>") + esc(h) + QStringLiteral("</th>");
    }
    html += QStringLiteral("</tr></thead><tbody>");
    const int maxRows = qMin(rows.size(), 2000);
    for (int i = 0; i < maxRows; ++i) {
        html += QStringLiteral("<tr>");
        for (const QString& cell : rows.at(i)) {
            html += QStringLiteral("<td>") + esc(cell) + QStringLiteral("</td>");
        }
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</tbody></table></body></html>");
    return html;
}

} // namespace printbus
