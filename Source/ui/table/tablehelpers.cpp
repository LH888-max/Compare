#include "tablehelpers.h"
#include "apptheme_tokens.h"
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
#include "i18n.h"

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
        if (bytes < 1024) return i18n::tr("%1 字节").arg(bytes);
        if (bytes < 1024ll * 1024ll) return QStringLiteral("%1 KB").arg(QString::number(bytes / 1024.0, 'f', 1));
        return QStringLiteral("%1 MB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
    };
    const QString sizes = sizeText(QFileInfo(leftPath).size()) + i18n::tr(" / ") + sizeText(QFileInfo(rightPath).size());
    if (xlsxcompare::isSpreadsheetPath(leftPath) || xlsxcompare::isSpreadsheetPath(rightPath)) {
        const bool leftSqlite = sqlitecompare::isSqlitePath(leftPath);
        const bool rightSqlite = sqlitecompare::isSqlitePath(rightPath);
        const QString kindLabel = (leftSqlite && rightSqlite) ? i18n::tr("数据库")
            : (leftSqlite || rightSqlite) ? i18n::tr("数据库/工作簿")
            : i18n::tr("工作簿");
        const QString leftSheet = options.leftSheetMissing ? i18n::tr("缺失")
            : !options.leftSheetName.isEmpty() ? options.leftSheetName : options.xlsxSheetName;
        const QString rightSheet = options.rightSheetMissing ? i18n::tr("缺失")
            : !options.rightSheetName.isEmpty() ? options.rightSheetName : options.xlsxSheetName;
        const QString lText = leftSheet.isEmpty() ? i18n::tr("未选择") : leftSheet;
        const QString rText = rightSheet.isEmpty() ? i18n::tr("未选择") : rightSheet;
        if (lText == rText) {
            return i18n::tr("%1 %2 / %3（%4） · %5")
                .arg(kindLabel, leftName, rightName, lText, sizes);
        }
        return i18n::tr("%1 %2（%3） / %4（%5） · %6")
            .arg(kindLabel, leftName, lText, rightName, rText, sizes);
    }
    if (jsonlcompare::isJsonlPath(leftPath) || jsonlcompare::isJsonlPath(rightPath)) {
        return i18n::tr("JSONL 表格 %1 / %2 · %3").arg(leftName, rightName, sizes);
    }
    if (htmltable::isHtmlPath(leftPath) || htmltable::isHtmlPath(rightPath)) {
        return i18n::tr("网页表格 %1 / %2 · %3").arg(leftName, rightName, sizes);
    }
    auto encoding = [](const QString& path) {
        textcodec::Encoding enc = textcodec::Encoding::Utf8;
        return textcodec::detectFileEncoding(path, &enc) ? textcodec::encodingName(enc) : i18n::tr("未知编码");
    };
    auto delimiter = [&options](const QString& path, bool right) {
        if (xlsxcompare::isSpreadsheetPath(path)) return i18n::tr("工作表");
        char d = right && options.delimiterB != 0 ? options.delimiterB : options.delimiter;
        if (d == '\0') d = ',';
        const QString sep = QString::fromLatin1(&d, 1);
        if (sep == QLatin1String("\t")) return i18n::tr("制表符");
        if (sep == QLatin1String(",")) return i18n::tr("逗号");
        if (sep == QLatin1String(";")) return i18n::tr("分号");
        if (sep == QLatin1String("|")) return i18n::tr("竖线");
        return sep;
    };
    return i18n::tr("%1（%2，%3） / %4（%5，%6） · %7")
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
        return i18n::tr("当前为固定宽度视图（只读）");
    }
    if (leftEditable && rightEditable) {
        const bool leftXlsx = xlsxcompare::isXlsxPath(leftPath);
        const bool rightXlsx = xlsxcompare::isXlsxPath(rightPath);
        if (leftXlsx && rightXlsx) return i18n::tr("双击单元格可直接编辑（XLSX）");
        if (!leftXlsx && !rightXlsx) return i18n::tr("双击单元格可直接编辑（CSV / TSV）");
        return i18n::tr("双击单元格可直接编辑（CSV / TSV / XLSX）");
    }
    if (leftEditable != rightEditable) {
        return leftEditable
            ? i18n::tr("双击可编辑左侧单元格（右侧只读）")
            : i18n::tr("双击可编辑右侧单元格（左侧只读）");
    }
    if (sqlitecompare::isSqlitePath(leftPath) || sqlitecompare::isSqlitePath(rightPath)) {
        return i18n::tr("当前为 SQLite 数据库视图（只读）");
    }
    if (jsonlcompare::isJsonlPath(leftPath) || jsonlcompare::isJsonlPath(rightPath)) {
        return i18n::tr("当前为 JSONL 表格视图（只读）");
    }
    if (htmltable::isHtmlPath(leftPath) || htmltable::isHtmlPath(rightPath)) {
        return i18n::tr("当前为网页表格视图（只读）");
    }
    if (xlscompare::isXlsPath(leftPath) || xlscompare::isXlsPath(rightPath)) {
        return i18n::tr("当前为旧版 Excel（.xls）只读视图（请另存为 .xlsx 或 .csv 后再编辑）");
    }
    if (xlsxcompare::isSpreadsheetPath(leftPath) || xlsxcompare::isSpreadsheetPath(rightPath)) {
        return i18n::tr("当前为只读电子表格格式（仅支持查看）");
    }
    return i18n::tr("当前表格为只读视图");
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
        label->setText(hasResult ? i18n::tr("没有差异") : i18n::tr("尚未开始比较"));
        return;
    }
    const int cur = gridView->currentRow();
    const int pos = diffs.indexOf(cur);
    const QString shownCount = QString::number(diffs.size());
    const QString suffix = (totalDifferencesFound > static_cast<quint64>(diffs.size()))
        ? i18n::tr("（总 %1）").arg(totalDifferencesFound)
        : QString();
    label->setText(pos >= 0
        ? i18n::tr("差异 %1 / %2%3").arg(pos + 1).arg(shownCount, suffix)
        : i18n::tr("共 %1 处差异%2").arg(shownCount, suffix));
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
            numericRelativeToleranceSpin, dateTimeToleranceSpin, sortCheck, alignUnsortedCheck};
}


} // namespace tableui
