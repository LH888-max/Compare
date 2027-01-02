#include "printbus.h"
#include "appleprintpreviewdialog.h"
#include "apptheme_tokens.h"
#include "atomicdocumentwriter.h"
#include "i18n.h"

#include <QAbstractTextDocumentLayout>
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
#include <QPainterPath>
#include <QPdfWriter>
#include <QPrinter>
#include <QPrinterInfo>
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
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF page = pageRectPx;
    const qreal safeDpi = qMax(72.0, dpi);
    const qreal margin = safeDpi * 0.25;
    const qreal cardRadius = safeDpi * 0.085;
    const qreal innerRadius = safeDpi * 0.055;
    const qreal strokeW = qMax(1.0, safeDpi / 150.0);
    QRectF content = page.adjusted(margin, margin, -margin, -margin);

    const QString uiFontFamily = i18n::isEnglish()
        ? QStringLiteral("Segoe UI")
        : QStringLiteral("Microsoft YaHei UI");
    const apptheme::Tokens tk = apptheme::tokens(false);
    const QColor cardBorder = apptheme::blendOver(tk.borderStrong, tk.surface);
    const QColor hairline = apptheme::blendOver(tk.border, tk.surface);

    // Header summary card aligned with htmlreport2.cpp Apple card surface.
    QFont titleFont(uiFontFamily);
    titleFont.setPointSize(14);
    titleFont.setBold(true);
    QFont bodyFont(uiFontFamily);
    bodyFont.setPointSize(9);
    QFont captionFont(uiFontFamily);
    captionFont.setPointSize(9);
    captionFont.setBold(true);

    painter.setFont(titleFont);
    const qreal titleH = painter.fontMetrics().height() * 1.3;
    painter.setFont(bodyFont);
    const qreal summaryH = job.imageSummary.trimmed().isEmpty()
        ? 0.0
        : painter.fontMetrics().height() * 2.3;
    const qreal headerPadX = safeDpi * 0.14;
    const qreal headerPadY = safeDpi * 0.10;
    const qreal headerH = headerPadY * 2.0 + titleH + (summaryH > 0.0 ? (summaryH + safeDpi * 0.03) : 0.0);
    const QRectF headerCard(content.left(), content.top(), content.width(), headerH);

    painter.setPen(QPen(cardBorder, strokeW));
    painter.setBrush(tk.surface);
    painter.drawRoundedRect(headerCard, cardRadius, cardRadius);

    // Subtle accent bar on left edge of header card
    const qreal barW = qMax(3.0, safeDpi * 0.03);
    const QRectF accentBar(headerCard.left() + headerPadX * 0.45,
                           headerCard.top() + headerPadY * 0.85,
                           barW,
                           headerCard.height() - headerPadY * 1.7);
    painter.setPen(Qt::NoPen);
    painter.setBrush(tk.accent);
    painter.drawRoundedRect(accentBar, barW * 0.5, barW * 0.5);

    const qreal textLeft = headerCard.left() + headerPadX + barW * 1.6;
    const qreal textW = qMax(40.0, headerCard.right() - headerPadX - textLeft);
    painter.setFont(titleFont);
    painter.setPen(tk.textPrimary);
    painter.drawText(QRectF(textLeft, headerCard.top() + headerPadY, textW, titleH),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     job.title.isEmpty() ? i18n::tr("Compare 图像比较报告") : job.title);

    if (summaryH > 0.0) {
        painter.setFont(bodyFont);
        painter.setPen(tk.textSecondary);
        painter.drawText(QRectF(textLeft, headerCard.top() + headerPadY + titleH + safeDpi * 0.02,
                                textW, summaryH),
                         Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                         job.imageSummary);
    }

    const qreal footerH = painter.fontMetrics().height() * 1.4;
    const qreal gridTop = headerCard.bottom() + safeDpi * 0.14;
    const qreal gridH = qMax(100.0, content.bottom() - footerH - safeDpi * 0.08 - gridTop);
    const qreal gap = safeDpi * 0.14;
    const qreal cellW = (content.width() - gap * 2.0) / 3.0;
    painter.setFont(captionFont);
    const qreal captionBarH = painter.fontMetrics().height() * 1.75;

    const struct Panel {
        QString label;
        QImage image;
        QColor badgeTone;
    } panels[3] = {
        {i18n::tr("左侧图像 A"), job.leftImage, tk.accent},
        {i18n::tr("右侧图像 B"), job.rightImage, tk.success},
        {i18n::tr("差异图"), job.diffImage, tk.danger}
    };

    for (int i = 0; i < 3; ++i) {
        const qreal x = content.left() + i * (cellW + gap);
        const QRectF box(x, gridTop, cellW, gridH);

        // Soft rounded card shell
        QPainterPath cardPath;
        cardPath.addRoundedRect(box, cardRadius, cardRadius);
        painter.save();
        painter.setClipPath(cardPath);
        painter.fillRect(box, tk.surface);

        // Card header strip
        const QRectF headerStrip(box.left(), box.top(), box.width(), captionBarH);
        painter.fillRect(headerStrip, tk.canvas);
        painter.setPen(QPen(hairline, strokeW));
        painter.drawLine(QPointF(box.left(), headerStrip.bottom()),
                         QPointF(box.right(), headerStrip.bottom()));

        // Colored status dot + caption
        const qreal dotR = qMax(3.0, safeDpi * 0.028);
        const qreal pad = safeDpi * 0.09;
        painter.setPen(Qt::NoPen);
        painter.setBrush(panels[i].badgeTone);
        painter.drawEllipse(QPointF(box.left() + pad + dotR, headerStrip.center().y()), dotR, dotR);

        painter.setFont(captionFont);
        painter.setPen(tk.textPrimary);
        painter.drawText(QRectF(box.left() + pad + dotR * 2.0 + safeDpi * 0.05,
                                headerStrip.top(),
                                box.width() - pad * 2.0 - dotR * 2.0 - safeDpi * 0.05,
                                headerStrip.height()),
                         Qt::AlignLeft | Qt::AlignVCenter, panels[i].label);

        // Rounded image well
        const QRectF imgWell(box.left() + pad,
                             headerStrip.bottom() + pad,
                             qMax(10.0, box.width() - pad * 2.0),
                             qMax(10.0, box.bottom() - headerStrip.bottom() - pad * 2.0));
        QPainterPath wellPath;
        wellPath.addRoundedRect(imgWell, innerRadius, innerRadius);
        painter.fillPath(wellPath, tk.canvas);

        if (panels[i].image.isNull()) {
            painter.setFont(bodyFont);
            painter.setPen(tk.textSecondary);
            painter.drawText(imgWell, Qt::AlignCenter, i18n::tr("无图像"));
        } else {
            const qreal inset = safeDpi * 0.04;
            const QRectF imgArea = imgWell.adjusted(inset, inset, -inset, -inset);
            const QSizeF scaled = QSizeF(panels[i].image.size())
                .scaled(imgArea.size(), Qt::KeepAspectRatio);
            const QRectF target(
                imgArea.left() + (imgArea.width() - scaled.width()) / 2.0,
                imgArea.top() + (imgArea.height() - scaled.height()) / 2.0,
                scaled.width(), scaled.height());
            painter.save();
            painter.setClipPath(wellPath);
            painter.drawImage(target, panels[i].image);
            painter.restore();
        }
        painter.restore();

        // Crisp rounded card stroke over clipped content
        painter.setPen(QPen(cardBorder, strokeW));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(cardPath);
    }

    // Subtle report footer aligned with HTML report
    painter.setFont(bodyFont);
    painter.setPen(tk.textSecondary);
    painter.drawText(QRectF(content.left(), content.bottom() - footerH, content.width(), footerH),
                     Qt::AlignRight | Qt::AlignVCenter,
                     QStringLiteral("Compare · %1")
                         .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
}

void paintImageJob(const printbus::PrintJob& job, QPrinter* printer)
{
    paintImageToDevice(job, printer, printer->pageRect(QPrinter::DevicePixel),
                       static_cast<qreal>(printer->resolution()));
}

} // namespace

namespace printbus {

std::unique_ptr<QPrinter> createPreviewPrinter(bool highResolution)
{
    const QPrinter::PrinterMode mode = highResolution
        ? QPrinter::HighResolution
        : QPrinter::ScreenResolution;
    // Prefer pure-software local Windows virtual printers so preview NEVER blocks
    // on an offline default physical/network printer ("Waiting for printer connection...").
    static const QStringList kVirtualPrinters = {
        QStringLiteral("Microsoft Print to PDF"),
        QStringLiteral("Microsoft XPS Document Writer"),
        QStringLiteral("OneNote (Desktop)"),
        QStringLiteral("OneNote for Windows 10")
    };
    for (const QString& name : kVirtualPrinters) {
        const QPrinterInfo info = QPrinterInfo::printerInfo(name);
        if (!info.isNull()) {
            auto printer = std::make_unique<QPrinter>(info, mode);
            printer->setOutputFormat(QPrinter::PdfFormat);
            return printer;
        }
    }
    auto printer = std::make_unique<QPrinter>(mode);
    printer->setOutputFormat(QPrinter::PdfFormat);
    return printer;
}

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
    const bool grayScale = (printer->colorMode() == QPrinter::GrayScale);
    if (!job.leftImage.isNull() || !job.rightImage.isNull() || !job.diffImage.isNull()) {
        if (!grayScale) {
            paintImageJob(job, printer);
            return;
        }
        PrintJob renderJob = job;
        if (!renderJob.leftImage.isNull()) renderJob.leftImage = renderJob.leftImage.convertToFormat(QImage::Format_Grayscale8);
        if (!renderJob.rightImage.isNull()) renderJob.rightImage = renderJob.rightImage.convertToFormat(QImage::Format_Grayscale8);
        if (!renderJob.diffImage.isNull()) renderJob.diffImage = renderJob.diffImage.convertToFormat(QImage::Format_Grayscale8);
        paintImageJob(renderJob, printer);
        return;
    }
    QTextDocument doc;
    doc.setDefaultFont(QFont(i18n::isEnglish() ? QStringLiteral("Segoe UI") : QStringLiteral("Microsoft YaHei UI"), 9));
    QString html = sanitizeHtmlForPrint(job.html);
    if (grayScale) {
        const QString grayCss = QStringLiteral("<style>* { color: #222222 !important; border-color: #888888 !important; }</style>");
        const int headClose = html.indexOf(QLatin1String("</head>"), 0, Qt::CaseInsensitive);
        if (headClose >= 0) {
            html.insert(headClose, grayCss);
        } else {
            html.prepend(grayCss);
        }
    }
    doc.setHtml(html);
    doc.setPageSize(printer->pageRect(QPrinter::Point).size());
    doc.print(printer);
}

bool exportPdf(const PrintJob& job,
               const QString& pdfPath,
               QString* error,
               const PrintJobConfig* config)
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
        if (config && config->hasCustomLayout && config->pageLayout.isValid()) {
            writer.setPageLayout(config->pageLayout);
        } else {
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setPageOrientation(job.landscape ? QPageLayout::Landscape : QPageLayout::Portrait);
            writer.setPageMargins(QMarginsF(10.0, 10.0, 10.0, 10.0), QPageLayout::Millimeter);
        }
        writer.setResolution(150);
        const bool grayScale = config && config->grayScale;
        if (!job.leftImage.isNull() || !job.rightImage.isNull() || !job.diffImage.isNull()) {
            PrintJob renderJob = job;
            if (grayScale) {
                if (!renderJob.leftImage.isNull()) renderJob.leftImage = renderJob.leftImage.convertToFormat(QImage::Format_Grayscale8);
                if (!renderJob.rightImage.isNull()) renderJob.rightImage = renderJob.rightImage.convertToFormat(QImage::Format_Grayscale8);
                if (!renderJob.diffImage.isNull()) renderJob.diffImage = renderJob.diffImage.convertToFormat(QImage::Format_Grayscale8);
            }
            const QRectF pagePx = writer.pageLayout().paintRectPixels(writer.resolution());
            paintImageToDevice(renderJob, &writer, pagePx, static_cast<qreal>(writer.resolution()));
        } else {
            QTextDocument doc;
            doc.setDefaultFont(QFont(
                i18n::isEnglish() ? QStringLiteral("Segoe UI") : QStringLiteral("Microsoft YaHei UI"),
                9));
            QString html = sanitizeHtmlForPrint(job.html);
            if (grayScale) {
                const QString grayCss = QStringLiteral("<style>* { color: #222222 !important; border-color: #888888 !important; }</style>");
                const int headClose = html.indexOf(QLatin1String("</head>"), 0, Qt::CaseInsensitive);
                if (headClose >= 0) {
                    html.insert(headClose, grayCss);
                } else {
                    html.prepend(grayCss);
                }
            }
            doc.setHtml(html);
            const QSizeF pagePt = writer.pageLayout().paintRectPoints().size();
            doc.setPageSize(pagePt);
            const int totalPages = qMax(1, doc.pageCount());
            const bool hasRange = config && config->fromPage > 0 && config->toPage >= config->fromPage;
            if (!hasRange || (config->fromPage <= 1 && config->toPage >= totalPages)) {
                doc.print(&writer);
            } else {
                const int firstPage = qBound(1, config->fromPage, totalPages);
                const int lastPage = qBound(firstPage, config->toPage, totalPages);
                QPainter painter(&writer);
                if (painter.isActive()) {
                    const qreal scale = static_cast<qreal>(writer.resolution()) / 72.0;
                    painter.scale(scale, scale);
                    const QRectF bodyRect(0.0, 0.0, pagePt.width(), pagePt.height());
                    for (int p = firstPage; p <= lastPage; ++p) {
                        if (p > firstPage) {
                            writer.newPage();
                        }
                        painter.save();
                        painter.translate(0.0, -static_cast<qreal>(p - 1) * pagePt.height());
                        const QRectF clipRect(0.0, static_cast<qreal>(p - 1) * pagePt.height(),
                                              bodyRect.width(), bodyRect.height());
                        painter.setClipRect(clipRect);
                        QAbstractTextDocumentLayout::PaintContext ctx;
                        ctx.clip = clipRect;
                        doc.documentLayout()->draw(&painter, ctx);
                        painter.restore();
                    }
                }
            }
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
    auto printer = createPreviewPrinter(true);
    configurePrinter(printer.get(), job.landscape);
    ApplePrintPreviewDialog dialog(printer.get(), parent);
    const QString cleanTitle = job.title.trimmed();
    dialog.setWindowTitle(cleanTitle.isEmpty()
                              ? i18n::tr("打印预览")
                              : (i18n::tr("打印预览 — ") + cleanTitle));
    dialog.setExportPdfHandler([&dialog, &printer, job]() {
        dialog.syncExportOptionsToPrinter();
        PrintJobConfig cfg;
        if (printer) {
            cfg.pageLayout = printer->pageLayout();
            cfg.hasCustomLayout = cfg.pageLayout.isValid();
            cfg.grayScale = (printer->colorMode() == QPrinter::GrayScale);
            if (printer->printRange() == QPrinter::PageRange) {
                cfg.fromPage = printer->fromPage();
                cfg.toPage = printer->toPage();
            }
        }
        promptExportPdf(&dialog, job, nullptr, &cfg);
    });
    QObject::connect(&dialog, &ApplePrintPreviewDialog::paintRequested,
                     [job](QPrinter* target) { paintJob(job, target); });
    dialog.exec();
}

bool promptExportPdf(QWidget* parent,
                     const PrintJob& job,
                     QString* savedPath,
                     const PrintJobConfig* config)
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
    if (!exportPdf(job, path, &error, config)) {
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
    const QColor borderRgb = apptheme::blendOver(tk.border, tk.surface);
    const QColor strongBorderRgb = apptheme::blendOver(tk.borderStrong, tk.surface);
    const QString cssFont = i18n::isEnglish()
        ? QStringLiteral("'Segoe UI Variable Text','Segoe UI',sans-serif")
        : QStringLiteral("'Microsoft YaHei UI','Segoe UI',sans-serif");
    QString html;
    html += QStringLiteral("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><style>"
                           "body{font-family:%6;font-size:10pt;color:%1;margin:16px;background:%7;}"
                           "h1{font-size:14pt;margin:0 0 10px 0;color:%1;font-weight:600;}"
                           ".meta{font-size:9pt;color:%5;background:%4;border:1px solid %8;border-radius:8px;padding:8px 12px;margin-bottom:12px;}"
                           "table{border-collapse:collapse;width:100%;margin-top:8px;border:1px solid %8;}"
                           "th,td{border-bottom:1px solid %2;padding:6px 8px;text-align:left;vertical-align:top;}"
                           "th{background:%3;color:%5;font-weight:600;border-bottom:1px solid %8;}"
                           "tr:nth-child(even) td{background:%4;}"
                           "</style></head><body><h1>")
                .arg(apptheme::toCssRgba(tk.textPrimary),
                     apptheme::toCssRgba(borderRgb),
                     apptheme::toCssRgba(tk.canvas),
                     apptheme::toCssRgba(tk.altRow),
                     apptheme::toCssRgba(tk.textSecondary),
                     cssFont,
                     apptheme::toCssRgba(tk.surface),
                     apptheme::toCssRgba(strongBorderRgb))
        + esc(title) + QStringLiteral("</h1><div class=\"meta\">");
    for (const auto& kv : summary) {
        html += QStringLiteral("<div><b>") + esc(kv.first)
            + (i18n::isEnglish() ? QStringLiteral(": </b>") : QStringLiteral("：</b>"))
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
