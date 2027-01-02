#include "appleprintpreviewdialog.h"
#include "binaryreport.h"
#include "bfc_ui_test_support.h"
#include "binaryreportdialog.h"
#include "folderreport.h"
#include "imagecomparepage.h"
#include "printbus.h"
#include "tablereport.h"
#include "textreport.h"

#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QImage>
#include <QPrintPreviewWidget>
#include <QPrinter>
#include <QPrinterInfo>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QToolButton>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool isValidPdf(const QString& path)
{
    QFile f(path);
    if (!f.exists() || f.size() < 200 || !f.open(QIODevice::ReadOnly)) {
        return false;
    }
    return f.read(5) == "%PDF-";
}

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    QTemporaryDir dir;
    if (!require(dir.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    int failures = 0;

    // 1. Text HTML builder + save + PDF export
    {
        textcompare::TextCompareOptions opts;
        textcompare::TextDifference diff;
        diff.kind = textcompare::Modified;
        diff.lineA = 1;
        diff.lineB = 1;
        diff.textA = QString::fromUtf8("中文旧行 <script>x</script>");
        diff.textB = QString::fromUtf8("中文新行 & 校验");
        const QString html = textcompare::buildTextReportHtml(
            QStringLiteral("left.txt"), QStringLiteral("right.txt"), opts, 1, false, {diff});
        failures += !require(html.contains(QString::fromUtf8("Compare 文本比较报告"))
                                 && html.contains(QStringLiteral("&lt;script&gt;"))
                                 && !html.contains(QStringLiteral("<script>x</script>")),
                             "text HTML report should escape content and contain Chinese header");
        const QString htmlPath = dir.filePath(QStringLiteral("text_report.html"));
        QString err;
        failures += !require(textcompare::saveTextReportHtml(
                                 htmlPath, QStringLiteral("left.txt"), QStringLiteral("right.txt"),
                                 opts, 1, false, {diff}, &err),
                             "saveTextReportHtml should write valid HTML file");

        printbus::PrintJob job;
        job.title = QString::fromUtf8("文本比较报告");
        job.html = html;
        const QString pdfPath = dir.filePath(QStringLiteral("text_report.pdf"));
        failures += !require(printbus::exportPdf(job, pdfPath, &err) && isValidPdf(pdfPath),
                             "printbus should export valid PDF from text HTML report");

        // Custom PrintJobConfig (A3 Portrait + custom margins + grayscale + page range 1..1)
        printbus::PrintJobConfig cfg;
        cfg.pageLayout = QPageLayout(QPageSize(QPageSize::A3), QPageLayout::Portrait,
                                     QMarginsF(18.0, 20.0, 18.0, 20.0), QPageLayout::Millimeter);
        cfg.hasCustomLayout = true;
        cfg.grayScale = true;
        cfg.fromPage = 1;
        cfg.toPage = 1;
        const QString customPdf = dir.filePath(QStringLiteral("text_report_a3_portrait.pdf"));
        failures += !require(printbus::exportPdf(job, customPdf, &err, &cfg) && isValidPdf(customPdf),
                             "printbus should honor custom PrintJobConfig (A3 portrait, grayscale, page range)");
        QFile pdfFile(customPdf);
        if (pdfFile.open(QIODevice::ReadOnly)) {
            const QByteArray bytes = pdfFile.readAll();
            // A3 Portrait MediaBox width/height in points is approx 842 x 1191 (whereas A4 Landscape is 842 x 595)
            failures += !require(bytes.contains("1191") || bytes.contains("1190"),
                                 "exported A3 Portrait PDF should contain A3 portrait page height (~1191pt)");
        }
    }

    // 2. Folder HTML report -> PDF export
    {
        foldercompare::FolderEntry entry;
        entry.relativePath = QString::fromUtf8("子目录/测试.txt");
        entry.status = foldercompare::Different;
        entry.leftSize = 128;
        entry.rightSize = 256;
        const QString html = foldercompare::buildFolderReportHtml(
            QStringLiteral("C:/A"), QStringLiteral("C:/B"), {entry});
        printbus::PrintJob job;
        job.title = QString::fromUtf8("文件夹比较报告");
        job.html = html;
        QString err;
        const QString pdfPath = dir.filePath(QStringLiteral("folder_report.pdf"));
        failures += !require(printbus::exportPdf(job, pdfPath, &err) && isValidPdf(pdfPath),
                             "printbus should export valid PDF from folder HTML report");
    }

    // 3. Table HTML report -> PDF export
    {
        tablecompare::TableCompareOptions opts;
        tablecompare::TableCompareResult res;
        res.ok = true;
        res.progress.differencesFound = 1;
        auto* arena = res.ensureArena();
        tablecompare::TableDifference d;
        d.kind = tablecompare::Modified;
        d.rowA = 2;
        d.rowB = 2;
        d.fieldCountA = 1;
        d.fieldCountB = 1;
        d.keySpan = arena->appendString(QStringLiteral("ID-1"));
        d.changedColumns = {1};
        d.cellsA = arena->appendStrings({QStringLiteral("10.0")}, tablecompare::kMaxGridColumns);
        d.cellsB = arena->appendStrings({QStringLiteral("12.5")}, tablecompare::kMaxGridColumns);
        res.differences.append(d);
        printbus::PrintJob job;
        job.title = QString::fromUtf8("表格比较报告");
        job.html = tablecompare::buildTableReportHtml(
            QStringLiteral("a.csv"), QStringLiteral("b.csv"), opts, res);
        QString err;
        const QString pdfPath = dir.filePath(QStringLiteral("table_report.pdf"));
        failures += !require(printbus::exportPdf(job, pdfPath, &err) && isValidPdf(pdfPath),
                             "printbus should export valid PDF from table HTML report");
    }

    // 4. Binary HTML report + BinaryReportDialog print/PDF buttons
    {
        binaryreport::Data data;
        data.status = binaryreport::CompletedDifferent;
        data.leftPath = QStringLiteral("a.bin");
        data.rightPath = QStringLiteral("b.bin");
        data.sizeA = 64;
        data.sizeB = 64;
        data.totalBytes = 64;
        data.bytesCompared = 64;
        bincompare::DifferenceRange r;
        r.offsetA = 8;
        r.offsetB = 8;
        r.lengthA = 2;
        r.lengthB = 2;
        r.sampleA = {0xAA, 0xBB};
        r.sampleB = {0xCC, 0xDD};
        data.differences.append(r);

        printbus::PrintJob job;
        job.title = QString::fromUtf8("二进制差异报告");
        job.html = binaryreport::buildHtml(data);
        QString err;
        const QString pdfPath = dir.filePath(QStringLiteral("binary_report.pdf"));
        failures += !require(printbus::exportPdf(job, pdfPath, &err) && isValidPdf(pdfPath),
                             "printbus should export valid PDF from binary HTML report");

        BinaryReportDialog dlg(data);
        QPushButton* previewBtn = dlg.findChild<QPushButton*>(QStringLiteral("printPreviewButton"));
        QPushButton* pdfBtn = dlg.findChild<QPushButton*>(QStringLiteral("exportPdfButton"));
        failures += !require(previewBtn && pdfBtn && previewBtn->isEnabled() && pdfBtn->isEnabled(),
                             "BinaryReportDialog should expose enabled print preview and PDF export buttons");
    }

    // 5. Image compare job -> PDF export + Chinese error validation
    {
        QImage imgA(120, 80, QImage::Format_ARGB32);
        imgA.fill(qRgba(20, 40, 60, 255));
        QImage imgB = imgA;
        imgB.setPixel(10, 10, qRgba(220, 40, 60, 255));
        QImage diffImg(120, 80, QImage::Format_ARGB32);
        diffImg.fill(qRgba(10, 10, 10, 255));
        diffImg.setPixel(10, 10, qRgba(255, 45, 45, 255));

        printbus::PrintJob job;
        job.title = QString::fromUtf8("图像像素比较报告");
        job.leftImage = imgA;
        job.rightImage = imgB;
        job.diffImage = diffImg;
        job.imageSummary = QString::fromUtf8("差异像素 1 / 9600");
        QString err;
        const QString pdfPath = dir.filePath(QStringLiteral("image_report.pdf"));
        failures += !require(printbus::exportPdf(job, pdfPath, &err) && isValidPdf(pdfPath),
                             "printbus should export valid PDF for image compare job");

        // Error paths should return clear Chinese messages
        printbus::PrintJob emptyJob;
        QString emptyErr;
        failures += !require(!printbus::exportPdf(emptyJob, pdfPath, &emptyErr)
                                 && emptyErr.contains(QString::fromUtf8("没有可打印")),
                             "empty print job should return Chinese error");
        QString missingDirErr;
        const QString badPath = dir.filePath(QStringLiteral("no_such_dir/out.pdf"));
        failures += !require(!printbus::exportPdf(job, badPath, &missingDirErr)
                                 && missingDirErr.contains(QString::fromUtf8("目录不存在")),
                             "missing output directory should return Chinese error");
    }

    // 6. ApplePrintPreviewDialog UI contract, toolbar controls & paintRequested
    {
        auto printer = printbus::createPreviewPrinter(false);
        printbus::configurePrinter(printer.get(), true);
        ApplePrintPreviewDialog dlg(printer.get());
        int paintCalls = 0;
        QObject::connect(&dlg, &ApplePrintPreviewDialog::paintRequested, [&paintCalls](QPrinter* p) {
            ++paintCalls;
            printbus::PrintJob j;
            j.title = QString::fromUtf8("测试打印");
            j.html = QStringLiteral("<html><body><h1>Hello</h1></body></html>");
            printbus::paintJob(j, p);
        });
        auto* exportBtn = dlg.findChild<QPushButton*>(QStringLiteral("printPreviewExportPdfBtn"));
        auto* printBtn = dlg.findChild<QPushButton*>(QStringLiteral("printPreviewPrintBtn"));
        auto* zoomCombo = dlg.findChild<QComboBox*>(QStringLiteral("printPreviewZoomCombo"));
        auto* portraitBtn = dlg.findChild<QToolButton*>(QStringLiteral("printPreviewPortraitBtn"));
        auto* inspector = dlg.findChild<QWidget*>(QStringLiteral("applePrintInspector"));
        auto* paperCombo = dlg.findChild<QComboBox*>(QStringLiteral("printInspectorPaperSizeCombo"));
        auto* sysPropsBtn = dlg.findChild<QPushButton*>(QStringLiteral("printPreviewSystemPropsBtn"));
        auto* toggleBtn = dlg.findChild<QPushButton*>(QStringLiteral("printPreviewPageSetupBtn"));
        failures += !require(dlg.previewWidget() != nullptr && printBtn != nullptr
                                 && printBtn->property("primaryAction").toBool()
                                 && zoomCombo != nullptr && zoomCombo->count() >= 6
                                 && portraitBtn != nullptr && exportBtn != nullptr && !exportBtn->isVisible()
                                 && inspector != nullptr && paperCombo != nullptr && paperCombo->count() >= 4
                                 && sysPropsBtn != nullptr && toggleBtn != nullptr && toggleBtn->isCheckable(),
                             "ApplePrintPreviewDialog should expose Apple toolbar and right-side print inspector controls");
        bool pdfTriggered = false;
        dlg.setExportPdfHandler([&pdfTriggered]() { pdfTriggered = true; });
        dlg.show();
        QCoreApplication::processEvents();
        failures += !require(exportBtn->isVisible() && inspector->isVisible() && paintCalls >= 1,
                             "ApplePrintPreviewDialog should show Export PDF button, print inspector, and render preview");
        // Verify changing paper size, margins, grayscale and page range in inspector syncs to PrintJobConfig & PDF
        const int a3Idx = paperCombo->findData(static_cast<int>(QPageSize::A3));
        auto* colorCombo = dlg.findChild<QComboBox*>(QStringLiteral("printInspectorColorCombo"));
        auto* topMargin = dlg.findChild<QDoubleSpinBox*>(QStringLiteral("printInspectorMarginTopSpin"));
        auto* rangeCombo = dlg.findChild<QComboBox*>(QStringLiteral("printInspectorRangeCombo"));
        auto* fromSpin = dlg.findChild<QSpinBox*>(QStringLiteral("printInspectorFromPageSpin"));
        auto* toSpin = dlg.findChild<QSpinBox*>(QStringLiteral("printInspectorToPageSpin"));
        failures += !require(colorCombo != nullptr && topMargin != nullptr
                                 && rangeCombo != nullptr && fromSpin != nullptr && toSpin != nullptr,
                             "ApplePrintPreviewDialog should expose color, margin, and page range inspector controls");
        if (a3Idx >= 0 && colorCombo && topMargin && rangeCombo) {
            portraitBtn->click();
            paperCombo->setCurrentIndex(a3Idx);
            topMargin->setValue(22.5);
            const int grayIdx = colorCombo->findData(static_cast<int>(QPrinter::GrayScale));
            if (grayIdx >= 0) colorCombo->setCurrentIndex(grayIdx);
            const int rangeIdx = rangeCombo->findData(static_cast<int>(QPrinter::PageRange));
            if (rangeIdx >= 0) rangeCombo->setCurrentIndex(rangeIdx);
            QCoreApplication::processEvents();
            dlg.syncExportOptionsToPrinter();
            failures += !require(printer->pageLayout().pageSize().id() == QPageSize::A3
                                     && printer->pageLayout().orientation() == QPageLayout::Portrait
                                     && printer->colorMode() == QPrinter::GrayScale
                                     && printer->printRange() == QPrinter::PageRange
                                     && qAbs(printer->pageLayout().margins(QPageLayout::Millimeter).top() - 22.5) < 0.2,
                                 "syncExportOptionsToPrinter must transfer paper, orientation, margins, color, and page range");
        }
        toggleBtn->setChecked(false);
        QCoreApplication::processEvents();
        failures += !require(!inspector->isVisible(),
                             "Unchecking print settings button should collapse right-side print inspector");
        exportBtn->click();
        failures += !require(pdfTriggered, "Export PDF handler should fire on click");
        failures += !require(!dlg.windowTitle().contains(QStringLiteral("Compare")),
                             "ApplePrintPreviewDialog title must not duplicate Compare suffix");
    }

    if (failures == 0) {
        std::cout << "All print bus tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
