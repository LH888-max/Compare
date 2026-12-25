#include "tablehelpers.h"
#include "apptheme.h"
#include "tablegridview.h"
#include "tableresultmodel.h"

#include "htmltableparser.h"
#include "jsonl_table_adapter.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "sqlite_table_adapter.h"
#include "textcodec.h"
#include "toggleswitch.h"
#include "xls_table_adapter.h"
#include "xlsx_table_adapter.h"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableView>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace tableui {
namespace {

bool looksNumericOrDateCell(const QString& raw)
{
    const QString t = raw.trimmed();
    if (t.isEmpty()) return true;
    QString stripped = t;
    stripped.remove(QLatin1Char(','));
    if (stripped.startsWith(QLatin1Char('$')) || stripped.startsWith(QChar(0x00A5))
        || stripped.startsWith(QChar(0xFFE5)) || stripped.startsWith(QChar(0x20AC))) {
        stripped.remove(0, 1);
    }
    if (stripped.endsWith(QLatin1Char('%'))) stripped.chop(1);
    bool ok = false;
    QLocale::c().toDouble(stripped, &ok);
    if (ok) return true;
    if (QDate::fromString(t, Qt::ISODate).isValid()) return true;
    if (QDateTime::fromString(t, Qt::ISODate).isValid()) return true;
    return false;
}

QVector<QStringList> readFirstRowsDelimited(const QString& path, char delim, int maxRows)
{
    QVector<QStringList> rows;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return rows;
    const QByteArray sample = file.read(65536);
    if (sample.isEmpty()) return rows;
    QString decoded;
    if (!textcodec::decodeBytes(sample, &decoded)) {
        decoded = textcodec::decodePreview(sample, false);
    }
    QStringList current;
    QString field;
    bool inQuotes = false;
    const qsizetype n = decoded.size();
    for (qsizetype i = 0; i < n && rows.size() < maxRows; ++i) {
        const QChar ch = decoded.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < n && decoded.at(i + 1) == QLatin1Char('"')) {
                    field.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.append(ch);
            }
            continue;
        }
        if (ch == QLatin1Char('"') && field.isEmpty()) {
            inQuotes = true;
        } else if (ch == QLatin1Char(delim)) {
            current.append(field.trimmed());
            field.clear();
        } else if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) {
            if (ch == QLatin1Char('\r') && i + 1 < n && decoded.at(i + 1) == QLatin1Char('\n')) ++i;
            current.append(field.trimmed());
            field.clear();
            bool anyNonEmpty = false;
            for (const QString& c : current) {
                if (!c.isEmpty()) { anyNonEmpty = true; break; }
            }
            if (anyNonEmpty) rows.append(current);
            current.clear();
        } else {
            field.append(ch);
        }
    }
    if (rows.size() < maxRows && (!field.isEmpty() || !current.isEmpty())) {
        current.append(field.trimmed());
        rows.append(current);
    }
    return rows;
}

int nonEmptyCount(const QStringList& row)
{
    int count = 0;
    for (const QString& cell : row) {
        if (!cell.trimmed().isEmpty()) ++count;
    }
    return count;
}

} // namespace

QString sourceInfo(const QString& leftPath,
                   const QString& rightPath,
                   const tablecompare::TableCompareOptions& options,
                   const tablecompare::TableCompareResult& result)
{
    Q_UNUSED(result);
    const QString leftName = QFileInfo(leftPath).fileName();
    const QString rightName = QFileInfo(rightPath).fileName();
    auto sizeText = [](qint64 bytes) {
        if (bytes < 1024) return text("%1 字节").arg(bytes);
        if (bytes < 1024ll * 1024ll) return QStringLiteral("%1 KB").arg(QString::number(bytes / 1024.0, 'f', 1));
        return QStringLiteral("%1 MB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
    };
    const QString sizes = sizeText(QFileInfo(leftPath).size()) + text(" / ") + sizeText(QFileInfo(rightPath).size());
    if (xlsxcompare::isSpreadsheetPath(leftPath) || xlsxcompare::isSpreadsheetPath(rightPath)) {
        const bool leftSqlite = sqlitecompare::isSqlitePath(leftPath);
        const bool rightSqlite = sqlitecompare::isSqlitePath(rightPath);
        const QString kindLabel = (leftSqlite && rightSqlite) ? text("数据库")
            : (leftSqlite || rightSqlite) ? text("数据库/工作簿")
            : text("工作簿");
        const QString leftSheet = options.leftSheetMissing ? text("缺失")
            : !options.leftSheetName.isEmpty() ? options.leftSheetName : options.xlsxSheetName;
        const QString rightSheet = options.rightSheetMissing ? text("缺失")
            : !options.rightSheetName.isEmpty() ? options.rightSheetName : options.xlsxSheetName;
        const QString lText = leftSheet.isEmpty() ? text("未选择") : leftSheet;
        const QString rText = rightSheet.isEmpty() ? text("未选择") : rightSheet;
        if (lText == rText) {
            return text("%1 %2 / %3（%4） · %5")
                .arg(kindLabel, leftName, rightName, lText, sizes);
        }
        return text("%1 %2（%3） / %4（%5） · %6")
            .arg(kindLabel, leftName, lText, rightName, rText, sizes);
    }
    if (jsonlcompare::isJsonlPath(leftPath) || jsonlcompare::isJsonlPath(rightPath)) {
        return text("JSONL 表格 %1 / %2 · %3").arg(leftName, rightName, sizes);
    }
    if (htmltable::isHtmlPath(leftPath) || htmltable::isHtmlPath(rightPath)) {
        return text("网页表格 %1 / %2 · %3").arg(leftName, rightName, sizes);
    }
    auto encoding = [](const QString& path) {
        textcodec::Encoding enc = textcodec::Encoding::Utf8;
        return textcodec::detectFileEncoding(path, &enc) ? textcodec::encodingName(enc) : text("未知编码");
    };
    auto delimiter = [&options](const QString& path, bool right) {
        if (xlsxcompare::isSpreadsheetPath(path)) return text("工作表");
        char d = right && options.delimiterB != 0 ? options.delimiterB : options.delimiter;
        if (d == '\0') d = ',';
        const QString sep = QString::fromLatin1(&d, 1);
        if (sep == QLatin1String("\t")) return text("制表符");
        if (sep == QLatin1String(",")) return text("逗号");
        if (sep == QLatin1String(";")) return text("分号");
        if (sep == QLatin1String("|")) return text("竖线");
        return sep;
    };
    return text("%1（%2，%3） / %4（%5，%6） · %7")
        .arg(leftName, encoding(leftPath), delimiter(leftPath, false),
             rightName, encoding(rightPath), delimiter(rightPath, true), sizes);
}

QString editHintText(const QString& leftPath,
                     const QString& rightPath,
                     bool leftEditable,
                     bool rightEditable,
                     bool fixedWidth)
{
    if (fixedWidth) {
        return text("当前为固定宽度视图（只读）");
    }
    if (leftEditable && rightEditable) {
        const bool leftXlsx = xlsxcompare::isXlsxPath(leftPath);
        const bool rightXlsx = xlsxcompare::isXlsxPath(rightPath);
        if (leftXlsx && rightXlsx) return text("双击单元格可直接编辑（XLSX）");
        if (!leftXlsx && !rightXlsx) return text("双击单元格可直接编辑（CSV / TSV）");
        return text("双击单元格可直接编辑（CSV / TSV / XLSX）");
    }
    if (leftEditable != rightEditable) {
        return leftEditable
            ? text("双击可编辑左侧单元格（右侧只读）")
            : text("双击可编辑右侧单元格（左侧只读）");
    }
    if (sqlitecompare::isSqlitePath(leftPath) || sqlitecompare::isSqlitePath(rightPath)) {
        return text("当前为 SQLite 数据库视图（只读）");
    }
    if (jsonlcompare::isJsonlPath(leftPath) || jsonlcompare::isJsonlPath(rightPath)) {
        return text("当前为 JSONL 表格视图（只读）");
    }
    if (htmltable::isHtmlPath(leftPath) || htmltable::isHtmlPath(rightPath)) {
        return text("当前为网页表格视图（只读）");
    }
    if (xlscompare::isXlsPath(leftPath) || xlscompare::isXlsPath(rightPath)) {
        return text("当前为 XLS（BIFF8）工作簿视图（只读，不支持原位写回）");
    }
    if (xlsxcompare::isSpreadsheetPath(leftPath) || xlsxcompare::isSpreadsheetPath(rightPath)) {
        return text("当前为只读电子表格格式（仅支持查看）");
    }
    return text("当前表格为只读视图");
}

QIcon sheetTabStatusIcon(bool hasRun, bool failed, bool differs, bool dark)
{
    if (!hasRun) return QIcon();
    const qreal dpr = qGuiApp ? qMax<qreal>(1.0, qGuiApp->devicePixelRatio()) : 1.0;
    const int px = qMax(10, qRound(10.0 * dpr));
    QPixmap pm(px, px);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (failed) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(tk.warning);
        painter.drawEllipse(QRectF(1.0, 1.0, 8.0, 8.0));
        painter.setPen(QPen(Qt::white, 1.3, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(5.0, 2.7), QPointF(5.0, 5.4));
        painter.drawPoint(QPointF(5.0, 7.1));
    } else if (differs) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(tk.danger);
        painter.drawEllipse(QRectF(1.5, 1.5, 7.0, 7.0));
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(tk.success);
        painter.drawEllipse(QRectF(2.5, 2.5, 5.0, 5.0));
    }
    return QIcon(pm);
}

int appendSheetTab(QTabBar* tabs,
                   const QString& label,
                   const QString& tip,
                   bool hasRun,
                   bool failed,
                   bool differs,
                   bool dark)
{
    if (!tabs) return -1;
    const QIcon icon = sheetTabStatusIcon(hasRun, failed, differs, dark);
    const int idx = icon.isNull() ? tabs->addTab(label) : tabs->addTab(icon, label);
    tabs->setTabToolTip(idx, tip);
    tabs->setTabData(idx, failed ? QStringLiteral("failed")
        : differs ? QStringLiteral("diff")
        : hasRun ? QStringLiteral("equal")
        : QStringLiteral("pending"));
    return idx;
}

bool detectSmartHasHeader(const QString& leftPath,
                          char delimiter,
                          const QString& leftSheet,
                          int leftHtmlTable)
{
    const QFileInfo info(leftPath);
    if (!info.exists() || !info.isFile() || info.size() == 0) return true;

    QVector<QStringList> rows;
    if (xlsxcompare::isSpreadsheetPath(leftPath)) {
        if (info.size() > 512ll * 1024ll) return true;
        QString err;
        int r0 = 1, c0 = 1;
        if (!xlsxcompare::sheetDimensionOrigin(leftPath, leftSheet, &r0, &c0, &err)) return true;
        xlsxcompare::ReadOptions opts;
        opts.mergeMode = xlsxcompare::MergeMode::TopLeft;
        for (int dr = 0; dr < 3; ++dr) {
            QStringList r;
            if (xlsxcompare::readRowFromXlsx(leftPath, leftSheet, r0 + dr, 32, &r, &err, opts)
                && nonEmptyCount(r) > 0) {
                rows.append(r);
            }
        }
    } else if (jsonlcompare::isJsonlPath(leftPath)) {
        return true;
    } else if (htmltable::isHtmlPath(leftPath)) {
        if (info.size() > 256ll * 1024ll) return true;
        QTemporaryDir dir;
        if (!dir.isValid()) return true;
        const QString tsv = dir.filePath(QStringLiteral("probe.tsv"));
        htmltable::ParseOptions opts;
        opts.tableIndex = leftHtmlTable;
        opts.expandMerged = false;
        if (htmltable::convertToTabSeparated(leftPath, tsv, true, nullptr, opts)) {
            rows = readFirstRowsDelimited(tsv, '\t', 3);
        }
    } else {
        rows = readFirstRowsDelimited(leftPath, delimiter, 3);
    }

    if (rows.size() < 2) return true;
    const QStringList& first = rows.at(0);
    const QStringList& second = rows.at(1);
    const int nonEmpty1 = nonEmptyCount(first);
    const int nonEmpty2 = nonEmptyCount(second);

    // Single-cell merged banner/title above a multi-column table -> not column headers
    if (nonEmpty1 == 1 && nonEmpty2 >= 3) {
        return false;
    }
    // Purely numeric/date first row -> raw data without header
    if (nonEmpty1 >= 2) {
        bool allNumericOrDate = true;
        for (const QString& cell : first) {
            if (!looksNumericOrDateCell(cell)) {
                allNumericOrDate = false;
                break;
            }
        }
        if (allNumericOrDate) return false;
    }
    return true;
}

void syncNavigationBar(TableGridView* gridView,
                       PairedResultView* pairedResults,
                       bool gridMode,
                       quint64 totalDifferencesFound,
                       bool hasResult)
{
    if (!pairedResults) return;
    if (!gridMode || !gridView) {
        pairedResults->refreshNavigation();
        return;
    }
    const QList<int> diffs = gridView->differenceRows();
    const bool hasDiffs = !diffs.isEmpty();
    if (pairedResults->previousButton()) pairedResults->previousButton()->setEnabled(hasDiffs);
    if (pairedResults->nextButton()) pairedResults->nextButton()->setEnabled(hasDiffs);
    QLabel* label = pairedResults->positionLabel();
    if (!label) return;
    if (!hasDiffs) {
        label->setText(hasResult ? text("没有差异") : text("尚未开始比较"));
        return;
    }
    const int cur = gridView->currentRow();
    const int pos = diffs.indexOf(cur);
    const QString shownCount = QString::number(diffs.size());
    const QString suffix = (totalDifferencesFound > static_cast<quint64>(diffs.size()))
        ? text("（总 %1）").arg(totalDifferencesFound)
        : QString();
    label->setText(pos >= 0
        ? text("差异 %1 / %2%3").arg(pos + 1).arg(shownCount, suffix)
        : text("共 %1 处差异%2").arg(shownCount, suffix));
}

void wireNavigationButtons(QObject* owner,
                           TableGridView* gridView,
                           PairedResultView* pairedResults,
                           const bool* gridModePtr)
{
    if (!owner || !gridView || !pairedResults || !gridModePtr) return;
    if (QPushButton* prev = pairedResults->previousButton()) {
        prev->disconnect(pairedResults);
        QObject::connect(prev, &QPushButton::clicked, owner, [gridView, pairedResults, gridModePtr]() {
            if (*gridModePtr) gridView->selectPreviousDifference();
            else QMetaObject::invokeMethod(pairedResults, "selectPreviousDifference");
        });
    }
    if (QPushButton* next = pairedResults->nextButton()) {
        next->disconnect(pairedResults);
        QObject::connect(next, &QPushButton::clicked, owner, [gridView, pairedResults, gridModePtr]() {
            if (*gridModePtr) gridView->selectNextDifference();
            else QMetaObject::invokeMethod(pairedResults, "selectNextDifference");
        });
    }
}

TableSheetCoordinator::OptionsControls TableControls::toOptionsControls() const
{
    return {leftEdit, rightEdit, xlsxSheetCombo, rightSheetCombo, mergeModeCombo, formulaModeCombo,
            delimiterCombo, fixedWidthsEdit, headerCheck, alignColumnsCheck, keyColumnSpin,
            additionalKeyColumnsEdit, whitespaceCheck, caseCheck, ignoredColumnsEdit,
            unimportantColumnsEdit, columnMappingEdit, columnRulesEdit, numericToleranceSpin,
            dateTimeToleranceSpin, sortCheck, alignUnsortedCheck, sortMemorySpin, sortTemporaryEdit,
            lookaheadSpin, recordSizeSpin, maxDifferencesSpin, stopAtMaxCheck};
}

void buildTableUi(QWidget* page,
                  const QString& leftPath,
                  const QString& rightPath,
                  TableResultModel* model,
                  const workflowux::AppMenus& menus,
                  TableControls* c)
{
    c->leftEdit = new QLineEdit(leftPath, page);
    c->rightEdit = new QLineEdit(rightPath, page);
    c->leftButton = new QPushButton(text("浏览..."), page);
    c->rightButton = new QPushButton(text("浏览..."), page);
    c->xlsxSheetCombo = new QComboBox(page);
    c->rightSheetCombo = new QComboBox(page);
    c->mergeModeCombo = new QComboBox(page);
    c->formulaModeCombo = new QComboBox(page);
    c->delimiterCombo = new QComboBox(page);
    c->headerCheck = new ToggleSwitch(text("首行为表头"), page);
    c->alignColumnsCheck = new ToggleSwitch(text("按表头名称对齐列"), page);
    c->keyColumnSpin = new QSpinBox(page);
    c->additionalKeyColumnsEdit = new QLineEdit(page);
    c->whitespaceCheck = new ToggleSwitch(text("忽略空白差异"), page);
    c->caseCheck = new ToggleSwitch(text("忽略大小写"), page);
    c->ignoredColumnsEdit = new QLineEdit(page);
    c->unimportantColumnsEdit = new QLineEdit(page);
    c->columnMappingEdit = new QLineEdit(page);
    c->columnRulesEdit = new QLineEdit(page);
    c->numericToleranceSpin = new QDoubleSpinBox(page);
    c->dateTimeToleranceSpin = new QSpinBox(page);
    c->sortCheck = new ToggleSwitch(text("按关键列外部排序"), page);
    c->alignUnsortedCheck = new ToggleSwitch(text("无主键智能行对齐"), page);
    c->sortMemorySpin = new QSpinBox(page);
    c->sortTemporaryEdit = new QLineEdit(page);
    c->sortTemporaryButton = new QPushButton(text("浏览..."), page);
    c->lookaheadSpin = new QSpinBox(page);
    c->recordSizeSpin = new QSpinBox(page);
    c->maxDifferencesSpin = new QSpinBox(page);
    c->stopAtMaxCheck = new ToggleSwitch(text("达到保留上限后提前停止"), page);
    c->startButton = new QPushButton(text("重新比较"), page);
    c->cancelButton = new QPushButton(text("取消"), page);
    c->exportButton = new QPushButton(text("导出报告"), page);
    c->allButton = new QToolButton(page);
    c->differencesButton = new QToolButton(page);
    c->sameButton = new QToolButton(page);
    c->ignoreMinorButton = new QToolButton(page);
    c->advancedButton = new QToolButton(page);
    c->formatButton = new QToolButton(page);
    c->swapButton = new QToolButton(page);
    c->startAction = new QAction(text("重新比较"), page);
    c->cancelAction = new QAction(text("取消"), page);
    c->leftBrowseAction = new QAction(text("选择左侧表格..."), page);
    c->rightBrowseAction = new QAction(text("选择右侧表格..."), page);
    c->exportAction = new QAction(text("导出报告 (CSV / HTML)..."), page);
    c->printPreviewAction = new QAction(text("打印预览..."), page);
    c->exportPdfAction = new QAction(text("导出 PDF..."), page);
    c->advancedAction = new QAction(text("高级规则"), page);
    c->advancedWidget = new QWidget(page);
    c->pairedResults = new PairedResultView(page);

    auto* statusBar = new workflowux::ShellStatus(text("请选择左右两个表格文件。"), page, false);
    c->progressBar = statusBar->progressBar();
    c->statusLabel = statusBar->messageLabel();
    c->sourceInfoLabel = statusBar->addMetric(text("来源"), QString());
    c->sourceInfoLabel->setObjectName(QStringLiteral("tableSourceInfo"));
    c->sourceInfoLabel->setMinimumWidth(0);
    c->sourceInfoLabel->setMaximumWidth(680);
    c->sourceInfoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    if (auto* statusLayout = qobject_cast<QHBoxLayout*>(statusBar->layout())) {
        statusLayout->setStretchFactor(c->sourceInfoLabel, 1);
    }
    c->statusLabel->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Preferred);
    c->printPreviewAction->setObjectName(QStringLiteral("tablePrintPreviewAction"));
    c->exportPdfAction->setObjectName(QStringLiteral("tableExportPdfAction"));

    c->leftEdit->setObjectName(QStringLiteral("tableLeftPath"));
    c->rightEdit->setObjectName(QStringLiteral("tableRightPath"));
    c->leftButton->setObjectName(QStringLiteral("tableLeftBrowse"));
    c->rightButton->setObjectName(QStringLiteral("tableRightBrowse"));
    c->xlsxSheetCombo->setObjectName(QStringLiteral("tableXlsxSheet"));
    c->xlsxSheetCombo->setToolTip(text("左侧 XLSX 工作表或 HTML 表格选择；支持与右侧异名表比对。"));
    c->xlsxSheetCombo->setMinimumContentsLength(10);
    c->rightSheetCombo->setObjectName(QStringLiteral("tableRightSheet"));
    c->rightSheetCombo->setToolTip(text("右侧 XLSX 工作表或 HTML 表格选择；支持与左侧异名表比对。"));
    c->rightSheetCombo->setMinimumContentsLength(10);
    c->mergeModeCombo->setObjectName(QStringLiteral("tableMergeMode"));
    c->mergeModeCombo->addItem(text("合并单元格：展开填充"), 0);
    c->mergeModeCombo->addItem(text("合并单元格：仅左上角"), 1);
    c->mergeModeCombo->setCurrentIndex(1);
    c->mergeModeCombo->setToolTip(text("XLSX 与 HTML 合并单元格的读取方式。"));
    c->formulaModeCombo->setObjectName(QStringLiteral("tableFormulaMode"));
    c->formulaModeCombo->addItem(text("公式：按缓存计算值"), 0);
    c->formulaModeCombo->addItem(text("公式：按公式文本"), 1);
    c->formulaModeCombo->setToolTip(text("XLSX 公式单元格的比较方式；无缓存值时自动回退公式文本。"));
    c->delimiterCombo->setObjectName(QStringLiteral("tableDelimiter"));
    c->headerCheck->setObjectName(QStringLiteral("tableHasHeader"));
    c->alignColumnsCheck->setObjectName(QStringLiteral("tableAlignColumns"));
    c->keyColumnSpin->setObjectName(QStringLiteral("tableKeyColumn"));
    c->additionalKeyColumnsEdit->setObjectName(QStringLiteral("tableAdditionalKeyColumns"));
    c->whitespaceCheck->setObjectName(QStringLiteral("tableIgnoreWhitespace"));
    c->caseCheck->setObjectName(QStringLiteral("tableIgnoreCase"));
    c->ignoredColumnsEdit->setObjectName(QStringLiteral("tableIgnoredColumns"));
    c->unimportantColumnsEdit->setObjectName(QStringLiteral("tableUnimportantColumns"));
    c->columnMappingEdit->setObjectName(QStringLiteral("tableColumnMapping"));
    c->columnMappingEdit->setMinimumWidth(140);
    c->columnRulesEdit->setObjectName(QStringLiteral("tableColumnRules"));
    c->columnRulesEdit->setMinimumWidth(140);
    c->numericToleranceSpin->setObjectName(QStringLiteral("tableNumericTolerance"));
    c->dateTimeToleranceSpin->setObjectName(QStringLiteral("tableDateTimeTolerance"));
    c->sortCheck->setObjectName(QStringLiteral("tableExternalSort"));
    c->alignUnsortedCheck->setObjectName(QStringLiteral("tableAlignUnsortedRows"));
    c->alignUnsortedCheck->setToolTip(text("未设置关键列时，按归一化行指纹与列相似度对齐插删/乱序行，避免后续大面积错位。"));
    c->sortMemorySpin->setObjectName(QStringLiteral("tableSortMemoryMb"));
    c->sortTemporaryEdit->setObjectName(QStringLiteral("tableSortTemporaryDirectory"));
    c->sortTemporaryButton->setObjectName(QStringLiteral("tableSortTemporaryBrowse"));
    c->lookaheadSpin->setObjectName(QStringLiteral("tableLookahead"));
    c->recordSizeSpin->setObjectName(QStringLiteral("tableRecordSizeMb"));
    c->maxDifferencesSpin->setObjectName(QStringLiteral("tableMaxDifferences"));
    c->stopAtMaxCheck->setObjectName(QStringLiteral("tableStopAtMaxDifferences"));
    c->startButton->setObjectName(QStringLiteral("tableStartButton"));
    c->cancelButton->setObjectName(QStringLiteral("tableCancelButton"));
    c->exportButton->setObjectName(QStringLiteral("tableExportButton"));
    c->progressBar->setObjectName(QStringLiteral("tableProgress"));
    c->statusLabel->setObjectName(QStringLiteral("tableStatus"));
    c->advancedButton->setObjectName(QStringLiteral("tableAdvancedToggle"));
    c->advancedButton->setCheckable(true);
    workflowux::setDisclosureButton(c->advancedButton, false, text("比较规则"));
    c->advancedWidget->setObjectName(QStringLiteral("tableAdvancedOptions"));
    c->pairedResults->setObjectName(QStringLiteral("tablePairedResults"));
    c->pairedResults->setSideTitles(text("左侧表格 A"), text("右侧表格 B"));
    c->table = c->pairedResults->leftView();
    c->table->setObjectName(QStringLiteral("tableResults"));
    c->pairedResults->rightView()->setObjectName(QStringLiteral("tableRightResults"));
    c->startButton->setProperty("primaryAction", false);
    c->cancelButton->setProperty("dangerAction", true);
    c->statusLabel->setProperty("statusRole", true);
    model->setObjectName(QStringLiteral("tableResultsModel"));
    c->pairedResults->setModel(model);
    c->pairedResults->setVisibleColumns({0, 1, 3, 5, 6, 7, 9}, {2, 4, 6, 8, 10});

    c->delimiterCombo->addItem(text("逗号 (, )"), static_cast<int>(','));
    c->delimiterCombo->addItem(text("制表符 (Tab)"), static_cast<int>('\t'));
    c->delimiterCombo->addItem(text("分号 (; )"), static_cast<int>(';'));
    c->delimiterCombo->addItem(text("竖线 (|)"), static_cast<int>('|'));
    c->delimiterCombo->addItem(text("固定宽度"), 0);
    c->fixedWidthsEdit = new QLineEdit(page);
    c->fixedWidthsEdit->setObjectName(QStringLiteral("tableFixedWidthsEdit"));
    c->fixedWidthsEdit->setPlaceholderText(text("列宽如 10,16,12（留空自动探测）"));
    c->fixedWidthsEdit->setToolTip(text("以逗号或空格分隔每列字符宽度；留空时自动按空白列探测。"));
    c->fixedWidthsEdit->setMaximumWidth(200);
    c->fixedWidthsEdit->setVisible(false);
    c->autoDetectWidthsBtn = new QPushButton(text("自动探测列宽"), page);
    c->autoDetectWidthsBtn->setObjectName(QStringLiteral("tableAutoDetectWidthsBtn"));
    c->autoDetectWidthsBtn->setVisible(false);
    c->pasteLeftAction = new QAction(text("从剪贴板粘贴为左侧表格"), page);
    c->pasteLeftAction->setObjectName(QStringLiteral("tablePasteLeftAction"));
    c->pasteLeftAction->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    c->pasteRightAction = new QAction(text("从剪贴板粘贴为右侧表格"), page);
    c->pasteRightAction->setObjectName(QStringLiteral("tablePasteRightAction"));
    c->pasteRightAction->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    c->headerCheck->setChecked(true);
    c->keyColumnSpin->setRange(0, 4096);
    c->keyColumnSpin->setSpecialValueText(text("按行顺序"));
    c->keyColumnSpin->setValue(0);
    c->keyColumnSpin->setToolTip(text("从 1 开始的关键列编号；按行顺序表示不按关键列重同步。"));
    c->additionalKeyColumnsEdit->setPlaceholderText(text("例如 2,3"));
    c->additionalKeyColumnsEdit->setMaximumWidth(100);
    c->ignoredColumnsEdit->setPlaceholderText(text("例如 3,5,8"));
    c->ignoredColumnsEdit->setMaximumWidth(120);
    c->unimportantColumnsEdit->setPlaceholderText(text("例如 4,6"));
    c->unimportantColumnsEdit->setToolTip(text("不重要列（从 1 开始，逗号分隔）：保留在网格展示与对比，仅这些列有差异的行标记为次要差异"));
    c->unimportantColumnsEdit->setMaximumWidth(120);
    c->columnMappingEdit->setPlaceholderText(text("跨名列映射，如 price=amount; uid=id"));
    c->columnMappingEdit->setToolTip(text("按表头对齐时将左侧列名映射到右侧不同列名（分号分隔）"));
    c->columnMappingEdit->setMaximumWidth(200);
    c->columnRulesEdit->setPlaceholderText(text("单列规则，如 2:number:0.01; 3:text"));
    c->columnRulesEdit->setToolTip(text("为指定列（1起始）设置独立类型与容差：列号:text|number|datetime[:容差]"));
    c->columnRulesEdit->setMaximumWidth(200);
    c->numericToleranceSpin->setRange(0.0, 1.0e12);
    c->numericToleranceSpin->setDecimals(6);
    c->numericToleranceSpin->setValue(0.0);
    c->dateTimeToleranceSpin->setRange(0, 315360000);
    c->dateTimeToleranceSpin->setValue(0);
    c->sortMemorySpin->setRange(1, 512);
    c->sortMemorySpin->setValue(64);
    c->sortTemporaryEdit->setPlaceholderText(text("留空时使用系统临时目录"));
    c->sortTemporaryEdit->setToolTip(text("请选择有足够可用空间的本地临时目录。"));
    c->lookaheadSpin->setRange(1, 1024);
    c->lookaheadSpin->setValue(16);
    c->recordSizeSpin->setRange(1, 64);
    c->recordSizeSpin->setValue(1);
    c->maxDifferencesSpin->setRange(1, 1000000);
    c->maxDifferencesSpin->setValue(100000);
    c->stopAtMaxCheck->setChecked(false);
    c->progressBar->setRange(0, 1000);
    c->progressBar->setValue(0);

    auto* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    auto* leftBadge = new QLabel(text("A"), page);
    auto* rightBadge = new QLabel(text("B"), page);
    leftBadge->setObjectName(QStringLiteral("tableLeftPathSideBadge"));
    rightBadge->setObjectName(QStringLiteral("tableRightPathSideBadge"));
    leftBadge->setAlignment(Qt::AlignCenter);
    rightBadge->setAlignment(Qt::AlignCenter);
    leftBadge->setToolTip(text("左侧表格 A"));
    rightBadge->setToolTip(text("右侧表格 B"));
    workflowux::configurePathField(leftBadge, c->leftEdit, c->leftButton, text("左侧表格路径"));
    workflowux::configurePathField(rightBadge, c->rightEdit, c->rightButton, text("右侧表格路径"));
    paths->addWidget(leftBadge, 0, 0);
    paths->addWidget(c->leftEdit, 0, 1);
    paths->addWidget(c->leftButton, 0, 2);
    paths->addWidget(rightBadge, 0, 3);
    paths->addWidget(c->rightEdit, 0, 4);
    paths->addWidget(c->rightButton, 0, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    auto* pathsWidget = new QWidget(page);
    pathsWidget->setLayout(paths);

    c->sheetBar = new QWidget(page);
    c->sheetBar->setObjectName(QStringLiteral("tableSheetBar"));
    c->sheetTabs = new QTabBar(c->sheetBar);
    c->sheetTabs->setObjectName(QStringLiteral("tableSheetTabs"));
    c->sheetTabs->setExpanding(false);
    c->sheetTabs->setDrawBase(false);
    c->sheetTabs->setElideMode(Qt::ElideRight);
    c->sheetTabs->setIconSize(QSize(10, 10));
    auto* sheetLayout = new QHBoxLayout(c->sheetBar);
    sheetLayout->setContentsMargins(6, 2, 6, 2);
    sheetLayout->setSpacing(6);
    c->xlsxSheetLabel = new QLabel(text("左侧工作表"), c->sheetBar);
    c->xlsxSheetLabel->setObjectName(QStringLiteral("tableXlsxSheetLabel"));
    c->rightSheetLabel = new QLabel(text("右侧工作表"), c->sheetBar);
    c->rightSheetLabel->setObjectName(QStringLiteral("tableRightSheetLabel"));
    sheetLayout->addWidget(c->xlsxSheetLabel);
    sheetLayout->addWidget(c->xlsxSheetCombo, 1);
    sheetLayout->addSpacing(8);
    sheetLayout->addWidget(c->rightSheetLabel);
    sheetLayout->addWidget(c->rightSheetCombo, 1);
    sheetLayout->addWidget(c->sheetTabs, 1);
    c->sheetBar->setVisible(false);

    auto* sortWarn = new QLabel(text("外部排序用于记录顺序不同的表格；临时磁盘占用可能达到或超过两侧文件总大小。"), page);
    sortWarn->setWordWrap(true);
    sortWarn->setProperty("role", QStringLiteral("mutedHint"));

    auto* controls = new ResponsiveCommandBar(QStringLiteral("tableCommandBar"), page);
    controls->setProperty("responsiveCompactWidth", 1120);
    controls->setProperty("responsiveWideWidth", 1380);
    for (const auto& cmd : QList<QPair<QToolButton*, QPair<QString, QString>>>{
             {c->allButton, {QStringLiteral("tableAllButton"), text("全部")}},
             {c->differencesButton, {QStringLiteral("tableDifferencesButton"), text("仅差异")}},
             {c->sameButton, {QStringLiteral("tableSameButton"), text("相同")}},
             {c->ignoreMinorButton, {QStringLiteral("tableIgnoreMinorButton"), text("忽略次要")}},
             {c->formatButton, {QStringLiteral("tableFormatButton"), text("格式")}},
             {c->swapButton, {QStringLiteral("tableSwapButton"), text("左右互换")}}}) {
        cmd.first->setObjectName(cmd.second.first);
        cmd.first->setText(cmd.second.second);
        cmd.first->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    }
    for (QToolButton* pill : {c->allButton, c->differencesButton, c->sameButton, c->ignoreMinorButton}) {
        pill->setCheckable(true);
        pill->setProperty("filterPill", true);
    }
    c->allButton->setChecked(true);
    c->allButton->setToolTip(text("显示保留的全部行（差异行与相同行）"));
    c->differencesButton->setToolTip(text("仅显示存在差异的行"));
    c->sameButton->setToolTip(text("仅显示内容相同的行"));
    c->ignoreMinorButton->setToolTip(text("忽略不重要差异：开启后仅不重要列有差异的行不计入差异过滤，且不隐藏列内容"));
    c->allButton->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    c->differencesButton->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    c->sameButton->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    c->ignoreMinorButton->setIcon(apptheme::icon(apptheme::IconId::FilterMinor));
    c->formatButton->setIcon(apptheme::icon(apptheme::IconId::Format));
    c->swapButton->setIcon(apptheme::icon(apptheme::IconId::Swap));
    c->startButton->setIcon(apptheme::icon(apptheme::IconId::Reload));
    c->cancelButton->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    c->exportButton->setIcon(apptheme::icon(apptheme::IconId::Save));
    for (QAbstractButton* btn : {static_cast<QAbstractButton*>(c->allButton),
                                 static_cast<QAbstractButton*>(c->differencesButton),
                                 static_cast<QAbstractButton*>(c->sameButton),
                                 static_cast<QAbstractButton*>(c->ignoreMinorButton),
                                 static_cast<QAbstractButton*>(c->formatButton),
                                 static_cast<QAbstractButton*>(c->swapButton),
                                 static_cast<QAbstractButton*>(c->startButton),
                                 static_cast<QAbstractButton*>(c->cancelButton),
                                 static_cast<QAbstractButton*>(c->exportButton)}) {
        btn->setIconSize(QSize(14, 14));
    }
    auto* filterSeg = new SegmentedGroup(page);
    filterSeg->setObjectName(QStringLiteral("tableFilterSegment"));
    filterSeg->setButtons({c->allButton, c->differencesButton, c->sameButton});
    controls->addWidget(filterSeg);
    controls->addButton(c->ignoreMinorButton, ResponsiveCommandBar::Secondary);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(c->advancedButton, ResponsiveCommandBar::Essential, text("规则"));
    controls->addButton(c->formatButton, ResponsiveCommandBar::Secondary);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    c->pairedResults->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(c->swapButton, ResponsiveCommandBar::Secondary);
    controls->addButton(c->startButton, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(c->cancelButton, ResponsiveCommandBar::Essential, text("取消"));
    controls->addButton(c->exportButton, ResponsiveCommandBar::WideOnly);
    workflowux::setShellAction(c->allButton, workflowux::ShellAll);
    workflowux::setShellAction(c->differencesButton, workflowux::ShellDifferences);
    workflowux::setShellAction(c->sameButton, workflowux::ShellSame);
    workflowux::setShellAction(c->swapButton, workflowux::ShellSwap);
    workflowux::setShellAction(c->startButton, workflowux::ShellReload);

    const auto makeRow = [](const QList<QWidget*>& ws) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);
        for (QWidget* x : ws) l->addWidget(x);
        l->addStretch(1);
        return w;
    };
    c->rulesDialog = new SessionRulesDialog(text("表格比较规则"), page);
    c->rulesDialog->setObjectName(QStringLiteral("tableRulesDialog"));

    auto* t1Lay = new QVBoxLayout(c->advancedWidget);
    t1Lay->setContentsMargins(0, 0, 0, 0);
    t1Lay->setSpacing(10);
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(text("分隔符与表头"), {
        makeRow({new QLabel(text("分隔符")), c->delimiterCombo, c->fixedWidthsEdit, c->autoDetectWidthsBtn}),
        makeRow({c->headerCheck, c->alignColumnsCheck})
    }, c->advancedWidget));
    auto* mapRuleGridHost = new QWidget(c->advancedWidget);
    auto* mapRuleGrid = new QGridLayout(mapRuleGridHost);
    mapRuleGrid->setContentsMargins(0, 0, 0, 0);
    mapRuleGrid->setHorizontalSpacing(8);
    mapRuleGrid->setVerticalSpacing(6);
    mapRuleGrid->addWidget(new QLabel(text("忽略列")), 0, 0);
    mapRuleGrid->addWidget(c->ignoredColumnsEdit, 0, 1);
    mapRuleGrid->addWidget(new QLabel(text("不重要列")), 0, 2);
    mapRuleGrid->addWidget(c->unimportantColumnsEdit, 0, 3);
    mapRuleGrid->addWidget(new QLabel(text("列映射")), 1, 0);
    mapRuleGrid->addWidget(c->columnMappingEdit, 1, 1);
    mapRuleGrid->addWidget(new QLabel(text("列规则")), 1, 2);
    mapRuleGrid->addWidget(c->columnRulesEdit, 1, 3);
    mapRuleGrid->setColumnStretch(1, 1);
    mapRuleGrid->setColumnStretch(3, 1);
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(text("关键列与列筛选"), {
        makeRow({new QLabel(text("关键列")), c->keyColumnSpin, new QLabel(text("附加关键列")), c->additionalKeyColumnsEdit, new QLabel(text("重同步窗口")), c->lookaheadSpin}),
        mapRuleGridHost
    }, c->advancedWidget));
    c->rulesDialog->addTab(text("结构与列"), c->advancedWidget);

    auto* t2 = new QWidget(c->rulesDialog);
    auto* t2Lay = new QVBoxLayout(t2);
    t2Lay->setContentsMargins(0, 0, 0, 0);
    t2Lay->setSpacing(10);
    t2Lay->addWidget(SessionRulesDialog::createGroupCard(text("比对与容差"), {
        makeRow({c->whitespaceCheck, c->caseCheck}),
        makeRow({new QLabel(text("数字容差")), c->numericToleranceSpin, new QLabel(text("日期时间容差（秒）")), c->dateTimeToleranceSpin})
    }, t2));
    t2Lay->addWidget(SessionRulesDialog::createGroupCard(text("内存与差异上限"), {
        makeRow({new QLabel(text("记录上限 MiB")), c->recordSizeSpin, new QLabel(text("最多保留差异")), c->maxDifferencesSpin}),
        makeRow({c->stopAtMaxCheck})
    }, t2));
    c->rulesDialog->addTab(text("比较与容差"), t2);

    auto* t3 = new QWidget(c->rulesDialog);
    auto* t3Lay = new QVBoxLayout(t3);
    t3Lay->setContentsMargins(0, 0, 0, 0);
    t3Lay->setSpacing(10);
    auto* tmpRow = new QWidget;
    auto* tmpLay = new QHBoxLayout(tmpRow);
    tmpLay->setContentsMargins(0, 0, 0, 0);
    tmpLay->addWidget(new QLabel(text("临时目录")));
    tmpLay->addWidget(c->sortTemporaryEdit, 1);
    tmpLay->addWidget(c->sortTemporaryButton);
    t3Lay->addWidget(SessionRulesDialog::createGroupCard(text("工作簿与排序"), {
        makeRow({c->mergeModeCombo, c->formulaModeCombo}),
        makeRow({c->alignUnsortedCheck, c->sortCheck, new QLabel(text("排序内存 MiB")), c->sortMemorySpin}),
        tmpRow, sortWarn
    }, t3));
    c->rulesDialog->addTab(text("排序与合并"), t3);

    c->sessionAdvancedRow = new QWidget(page);
    c->sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    c->sessionAdvancedRow->setVisible(false);

    for (QTableView* view : {c->pairedResults->leftView(), c->pairedResults->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionsMovable(true);
        view->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 64);
        for (int col = 1; col <= 6; ++col) view->setColumnWidth(col, 112);
        view->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(8, QHeaderView::Interactive);
        view->setColumnWidth(7, 120);
        view->setColumnWidth(8, 120);
        view->horizontalHeader()->setSectionResizeMode(9, QHeaderView::Fixed);
        view->horizontalHeader()->setSectionResizeMode(10, QHeaderView::Fixed);
        view->setColumnWidth(9, 72);
        view->setColumnWidth(10, 72);
    }

    c->searchEdit = new QLineEdit(page);
    c->searchEdit->setObjectName(QStringLiteral("tableSearchEdit"));
    c->searchEdit->setPlaceholderText(text("过滤键或字段值..."));
    c->searchEdit->setClearButtonEnabled(true);
    c->searchEdit->setMinimumWidth(72);
    c->searchEdit->setMaximumWidth(150);
    c->filterCountLabel = new QLabel(text("0 / 0"), page);
    c->filterCountLabel->setObjectName(QStringLiteral("tableFilterCount"));

    c->gridViewButton = new QToolButton(page);
    c->gridViewButton->setObjectName(QStringLiteral("tableGridViewButton"));
    c->gridViewButton->setText(text("网格"));
    c->gridViewButton->setCheckable(true);
    c->gridViewButton->setChecked(true);
    c->gridViewButton->setProperty("filterPill", true);
    c->gridViewButton->setToolTip(text("左右同步电子表格网格，支持双击单元格直接编辑与复制合并"));
    c->summaryViewButton = new QToolButton(page);
    c->summaryViewButton->setObjectName(QStringLiteral("tableSummaryViewButton"));
    c->summaryViewButton->setText(text("摘要"));
    c->summaryViewButton->setCheckable(true);
    c->summaryViewButton->setProperty("filterPill", true);
    c->summaryViewButton->setToolTip(text("切换到经典 11 列差异摘要视图"));
    c->columnsButton = new QToolButton(page);
    c->columnsButton->setObjectName(QStringLiteral("tableColumnsButton"));
    c->columnsButton->setText(text("列显示"));
    c->columnsButton->setProperty("compactAction", true);
    c->columnsButton->setToolTip(text("切换显示/隐藏列或恢复默认列顺序（也可右键点击表头）"));
    c->detailButton = new QToolButton(page);
    c->detailButton->setObjectName(QStringLiteral("tableDetailButton"));
    c->detailButton->setText(text("详情"));
    c->detailButton->setCheckable(true);
    c->detailButton->setChecked(false);
    c->detailButton->setProperty("compactAction", true);
    c->detailButton->setToolTip(text("显示或隐藏底部逐列单元格差异对比面板"));
    auto* viewSeg = new SegmentedGroup(page);
    viewSeg->setObjectName(QStringLiteral("tableViewSegment"));
    viewSeg->setButtons({c->gridViewButton, c->summaryViewButton});
    controls->addAuxiliaryWidget(viewSeg, ResponsiveCommandBar::WideOnly);
    controls->addButton(c->columnsButton, ResponsiveCommandBar::WideOnly);
    controls->addButton(c->detailButton, ResponsiveCommandBar::WideOnly);
    controls->addAuxiliaryWidget(c->searchEdit, ResponsiveCommandBar::WideOnly);
    controls->addAuxiliaryWidget(c->filterCountLabel, ResponsiveCommandBar::WideOnly);

    c->gridView = new TableGridView(page);
    c->viewStack = new QStackedWidget(page);
    c->viewStack->setObjectName(QStringLiteral("tableViewStack"));
    c->viewStack->addWidget(c->gridView);
    c->viewStack->addWidget(c->pairedResults);
    c->viewStack->setCurrentIndex(0);

    c->detailPane = new QFrame(page);
    c->detailPane->setObjectName(QStringLiteral("tableCellDetailPane"));
    c->detailPane->setProperty("surfacePane", true);
    auto* detailLayout = new QVBoxLayout(c->detailPane);
    detailLayout->setContentsMargins(8, 4, 8, 6);
    detailLayout->setSpacing(4);
    c->detailTitleLabel = new QLabel(text("单元格详情：选择一行查看逐列差异"), c->detailPane);
    c->detailTitleLabel->setObjectName(QStringLiteral("tableCellDetailTitle"));
    c->detailTitleLabel->setProperty("paneHeader", true);
    c->detailTree = new QTreeWidget(c->detailPane);
    c->detailTree->setObjectName(QStringLiteral("tableCellDetailTree"));
    c->detailTree->setColumnCount(4);
    c->detailTree->setHeaderLabels({text("列"), text("左侧 A 值"), text("右侧 B 值"), text("差异说明")});
    c->detailTree->setRootIsDecorated(false);
    c->detailTree->setAlternatingRowColors(true);
    c->detailTree->setUniformRowHeights(true);
    c->detailTree->setSelectionMode(QAbstractItemView::SingleSelection);
    c->detailTree->setContextMenuPolicy(Qt::CustomContextMenu);
    c->detailTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    c->detailTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    c->detailTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    c->detailTree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    detailLayout->addWidget(c->detailTitleLabel);
    detailLayout->addWidget(c->detailTree, 1);
    c->detailPane->setVisible(false);

    c->contentSplitter = new QSplitter(Qt::Vertical, page);
    c->contentSplitter->setObjectName(QStringLiteral("tableContentSplitter"));
    c->contentSplitter->setChildrenCollapsible(false);
    c->contentSplitter->addWidget(c->viewStack);
    c->contentSplitter->addWidget(c->detailPane);
    c->contentSplitter->setStretchFactor(0, 4);
    c->contentSplitter->setStretchFactor(1, 1);

    auto* sessionContent = new QWidget(page);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* contentLayout = new QVBoxLayout(sessionContent);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    contentLayout->addWidget(c->contentSplitter, 1);
    contentLayout->addWidget(c->sheetBar);

    auto* header = new workflowux::CompareShellHeader(controls, pathsWidget, page);
    header->addExtension(c->sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(header, sessionContent, statusBar, page);

    workflowux::SessionShellCommands cmds;
    cmds.session = {{QString(), nullptr, c->startAction}, {QString(), nullptr, c->cancelAction}};
    cmds.file = {{QString(), nullptr, c->leftBrowseAction}, {QString(), nullptr, c->rightBrowseAction},
                 {QString(), nullptr, c->pasteLeftAction}, {QString(), nullptr, c->pasteRightAction},
                 {QString(), nullptr, c->exportAction}, {QString(), nullptr, c->printPreviewAction},
                 {QString(), nullptr, c->exportPdfAction}};
    cmds.tools = {{QString(), nullptr, c->advancedAction}};

    auto* root = new QVBoxLayout(page);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    workflowux::installSessionShell(static_cast<QVBoxLayout*>(shell->layout()), shell,
                                    text("CSV / TSV / HTML / XLSX 表格比较"), cmds, menus);
    root->addWidget(shell, 1);
}

void applyTableRunningState(TableControls* c, bool running, bool canPrint)
{
    c->leftEdit->setEnabled(!running);
    c->rightEdit->setEnabled(!running);
    c->leftButton->setEnabled(!running);
    c->rightButton->setEnabled(!running);
    c->xlsxSheetCombo->setEnabled(!running && c->xlsxSheetCombo->currentData().isValid());
    c->rightSheetCombo->setEnabled(!running && c->rightSheetCombo->currentData().isValid());
    c->mergeModeCombo->setEnabled(!running);
    c->formulaModeCombo->setEnabled(!running);
    c->delimiterCombo->setEnabled(!running);
    c->headerCheck->setEnabled(!running);
    c->alignColumnsCheck->setEnabled(!running && c->headerCheck->isChecked());
    c->keyColumnSpin->setEnabled(!running);
    c->additionalKeyColumnsEdit->setEnabled(!running);
    c->whitespaceCheck->setEnabled(!running);
    c->caseCheck->setEnabled(!running);
    c->ignoredColumnsEdit->setEnabled(!running);
    if (c->unimportantColumnsEdit) c->unimportantColumnsEdit->setEnabled(!running);
    c->columnMappingEdit->setEnabled(!running);
    c->columnRulesEdit->setEnabled(!running);
    c->numericToleranceSpin->setEnabled(!running);
    c->dateTimeToleranceSpin->setEnabled(!running);
    const bool hasKey = c->keyColumnSpin->value() > 0 || !c->additionalKeyColumnsEdit->text().trimmed().isEmpty();
    c->sortCheck->setEnabled(!running && hasKey);
    if (c->alignUnsortedCheck) c->alignUnsortedCheck->setEnabled(!running && !hasKey);
    if (c->ignoreMinorButton) c->ignoreMinorButton->setEnabled(!running);
    const bool sortEn = !running && hasKey && c->sortCheck->isChecked();
    c->sortMemorySpin->setEnabled(sortEn);
    c->sortTemporaryEdit->setEnabled(sortEn);
    c->sortTemporaryButton->setEnabled(sortEn);
    c->lookaheadSpin->setEnabled(!running);
    c->recordSizeSpin->setEnabled(!running);
    c->maxDifferencesSpin->setEnabled(!running);
    c->stopAtMaxCheck->setEnabled(!running);
    c->advancedButton->setEnabled(!running);
    c->formatButton->setEnabled(!running);
    c->swapButton->setEnabled(!running);
    c->startButton->setEnabled(!running);
    c->cancelButton->setEnabled(running);
    c->startAction->setEnabled(!running);
    c->cancelAction->setEnabled(running);
    c->leftBrowseAction->setEnabled(!running);
    c->rightBrowseAction->setEnabled(!running);
    c->advancedAction->setEnabled(!running);
    if (c->gridView) c->gridView->setBusy(running);
    c->exportButton->setEnabled(canPrint);
    c->exportAction->setEnabled(canPrint);
    if (c->printPreviewAction) c->printPreviewAction->setEnabled(canPrint);
    if (c->exportPdfAction) c->exportPdfAction->setEnabled(canPrint);
}

} // namespace tableui
