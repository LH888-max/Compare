#include "tablecomparer.h"
#include "tablecomparer_internal.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace tablecompare {



TableDifference::TableDifference()
    : kind(Modified),
      isMinor(false),
      fieldCountA(0),
      fieldCountB(0),
      rowA(0),
      rowB(0),
      offsetA(0),
      offsetB(0)
{
}

QString TableDifference::keyText(const TableTextArena* arena) const
{
    if (arena && !keySpan.isEmpty()) {
        return arena->spanText(keySpan);
    }
    const quint64 row = rowA > 0 ? rowA : rowB;
    return row > 0 ? QString::number(row) : QString();
}

QString TableDifference::cellText(const TableTextArena* arena, int col, bool rightSide) const
{
    if (!arena || col < 0) {
        return QString();
    }
    return arena->cellText(rightSide ? cellsB : cellsA, col);
}

QString TableDifference::previewText(const TableTextArena* arena, bool rightSide, int maxChars) const
{
    if (!arena) {
        return QString();
    }
    return arena->rowPreview(rightSide ? cellsB : cellsA, maxChars);
}

QString TableDifference::fieldPreviewText(const TableTextArena* arena, int col, bool rightSide, int maxChars) const
{
    if (!arena || col < 0) {
        return QString();
    }
    return arena->fieldPreview(rightSide ? cellsB : cellsA, col, maxChars);
}

QVector<int> TableDifference::previewColumns() const
{
    QVector<int> cols;
    const int maximumColumns = 8;
    const int fieldCount = qMax(fieldCountA, fieldCountB);
    const int head = qMin(3, fieldCount);
    cols.reserve(qMin(maximumColumns, head + changedColumns.size()));
    for (int c = 0; c < head; ++c) {
        cols.append(c);
    }
    for (int c : changedColumns) {
        if (cols.size() >= maximumColumns) break;
        if (!cols.contains(c)) {
            cols.append(c);
        }
    }
    return cols;
}

TableCompareOptions::TableCompareOptions()
    : delimiter(','),
      delimiterB(0),
      hasHeader(true),
      keyColumn(-1),
      ignoreWhitespace(false),
      ignoreCase(false),
      alignColumnsByHeader(false),
      numericTolerance(0.0),
      numericRelativeTolerance(0.0),
      dateTimeToleranceSeconds(0),
      xlsxSheetName(),
      leftSheetName(),
      rightSheetName(),
      leftSheetMissing(false),
      rightSheetMissing(false),
      leftHtmlTable(0),
      rightHtmlTable(0),
      mergeMode(1),
      formulaMode(0),
      sortByKeyColumns(false),
      alignUnsortedRows(false),
      sortMemoryBytes(64ll * 1024ll * 1024ll),
      lookaheadRecords(16),
      maxRecordBytes(1024ll * 1024ll),
      maxDifferences(100000),
      maxEqualRows(0),
      stopAfterMaxDifferences(true)
{
}

TableProgress::TableProgress()
    : sizeA(0),
      sizeB(0),
      bytesReadA(0),
      bytesReadB(0),
      differencesFound(0),
      phase(ReadingRecords)
{
}

TableCompareResult::TableCompareResult()
    : ok(false),
      canceled(false),
      equal(false),
      maxDifferencesReached(false),
      equalRowsFound(0),
      minorDifferencesFound(0)
{
}

TableTextArena* TableCompareResult::ensureArena()
{
    if (!arena) {
        arena = std::make_shared<TableTextArena>();
    }
    return arena.get();
}

QString TableCompareResult::keyText(const TableDifference& diff) const
{
    return diff.keyText(arena.get());
}

QString TableCompareResult::cellText(const TableDifference& diff, int col, bool rightSide) const
{
    return diff.cellText(arena.get(), col, rightSide);
}

QString TableCompareResult::previewText(const TableDifference& diff, bool rightSide, int maxChars) const
{
    return diff.previewText(arena.get(), rightSide, maxChars);
}

QString TableCompareResult::fieldPreviewText(const TableDifference& diff, int col, bool rightSide, int maxChars) const
{
    return diff.fieldPreviewText(arena.get(), col, rightSide, maxChars);
}

quint64 TableCompareResult::estimatedMemoryBytes() const
{
    quint64 bytes = arena ? arena->memoryBytes() : 0ull;
    bytes += static_cast<quint64>(differences.capacity()) * sizeof(TableDifference);
    bytes += static_cast<quint64>(equalRows.capacity()) * sizeof(TableDifference);
    for (const TableDifference& d : differences) {
        bytes += static_cast<quint64>(d.changedColumns.capacity()) * sizeof(int);
    }
    return bytes;
}

QString differenceKindName(DifferenceKind kind)
{
    switch (kind) {
    case Modified:
        return i18n::tr("修改");
    case LeftOnly:
        return i18n::tr("仅左侧");
    case RightOnly:
        return i18n::tr("仅右侧");
    case HeaderDifferent:
        return i18n::tr("表头不同");
    case Equal:
        return i18n::tr("相同");
    }
    return QString();
}

char detectDelimiter(const QString& filePath, char fallback)
{
    const QString suffix = QFileInfo(filePath).suffix().toLower();
    if (suffix == QStringLiteral("tsv") || suffix == QStringLiteral("tab")) {
        return '\t';
    }
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return fallback;
    }
    const QByteArray raw = file.read(65536);
    if (raw.isEmpty()) {
        return fallback;
    }
    QString sample;
    if (raw.size() >= 2 && static_cast<unsigned char>(raw.at(0)) == 0xFF
        && static_cast<unsigned char>(raw.at(1)) == 0xFE) {
        sample = QString::fromUtf16(
            reinterpret_cast<const char16_t*>(raw.constData() + 2),
            (raw.size() - 2) / 2);
    } else if (raw.size() >= 2 && static_cast<unsigned char>(raw.at(0)) == 0xFE
               && static_cast<unsigned char>(raw.at(1)) == 0xFF) {
        QByteArray swapped = raw.mid(2);
        for (int i = 0; i + 1 < swapped.size(); i += 2) {
            std::swap(swapped[i], swapped[i + 1]);
        }
        sample = QString::fromUtf16(
            reinterpret_cast<const char16_t*>(swapped.constData()),
            swapped.size() / 2);
    } else {
        // Delimiter candidates (',', ';', '\t', '|', '"', '\r', '\n') are ASCII bytes
        // identical in UTF-8, GBK/GB18030, and Windows-1252.
        sample = QString::fromLatin1(raw);
    }

    static const char candidates[4] = {',', ';', '\t', '|'};
    int counts[4][16] = {};
    int lineCount = 0;
    bool inQuote = false;
    bool lineHasContent = false;
    int lineCounts[4] = {};
    const auto flushLine = [&]() {
        if (!lineHasContent || lineCount >= 16) return;
        for (int c = 0; c < 4; ++c) counts[c][lineCount] = lineCounts[c];
        ++lineCount;
        lineHasContent = false;
        for (int c = 0; c < 4; ++c) lineCounts[c] = 0;
    };
    for (int i = 0; i < sample.size() && lineCount < 16; ++i) {
        const QChar ch = sample.at(i);
        if (ch == QLatin1Char('"')) {
            if (inQuote && i + 1 < sample.size() && sample.at(i + 1) == QLatin1Char('"')) {
                ++i;
            } else {
                inQuote = !inQuote;
            }
            lineHasContent = true;
            continue;
        }
        if (!inQuote && (ch == QLatin1Char('\n') || ch == QLatin1Char('\r'))) {
            flushLine();
            continue;
        }
        if (!ch.isSpace()) lineHasContent = true;
        if (!inQuote) {
            for (int c = 0; c < 4; ++c) {
                if (ch.unicode() == static_cast<ushort>(candidates[c])) {
                    ++lineCounts[c];
                    break;
                }
            }
        }
    }
    flushLine();
    if (lineCount == 0) return fallback;

    char best = fallback;
    double bestScore = 0.0;
    for (int c = 0; c < 4; ++c) {
        int positiveLines = 0;
        int total = 0;
        int minPos = 0;
        int maxPos = 0;
        for (int l = 0; l < lineCount; ++l) {
            const int v = counts[c][l];
            total += v;
            if (v > 0) {
                if (positiveLines == 0) minPos = maxPos = v;
                else {
                    minPos = qMin(minPos, v);
                    maxPos = qMax(maxPos, v);
                }
                ++positiveLines;
            }
        }
        if (total == 0) continue;
        // Require majority of sampled lines to share the delimiter when >= 2 lines exist.
        if (lineCount >= 2 && positiveLines * 2 < lineCount) continue;
        const double coverage = static_cast<double>(positiveLines) / lineCount;
        const double avg = static_cast<double>(total) / positiveLines;
        const double spreadPenalty = 1.0 / (1.0 + (maxPos - minPos) * 0.35);
        double score = coverage * coverage * spreadPenalty * (1.0 + qMin(avg, 64.0) * 0.05);
        if (candidates[c] == fallback) score += 0.001;
        if (score > bestScore) {
            bestScore = score;
            best = candidates[c];
        }
    }
    return best;
}

} // namespace tablecompare
