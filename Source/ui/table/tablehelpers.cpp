#include "tablehelpers.h"
#include "tablegridview.h"
#include "tableresultmodel.h"

#include "htmltableparser.h"
#include "pairedresultview.h"
#include "textcodec.h"
#include "xlsx_table_adapter.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTemporaryDir>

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

bool detectSmartHasHeader(const QString& leftPath,
                          char delimiter,
                          const QString& leftSheet,
                          int leftHtmlTable)
{
    const QFileInfo info(leftPath);
    if (!info.exists() || !info.isFile() || info.size() == 0) return true;

    QVector<QStringList> rows;
    if (xlsxcompare::isXlsxPath(leftPath)) {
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

} // namespace tableui
