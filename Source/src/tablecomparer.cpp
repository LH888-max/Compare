#include "tablecomparer.h"
#include "tablecomparer_internal.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QTemporaryDir>

#include <algorithm>
#include <functional>
#include <limits>

namespace tablecompare {

using detail::DelimitedRecordReader;
using detail::SortedRunReader;
using detail::TableRecord;
using detail::buildColumnOrder;
using detail::buildSortedRuns;
using detail::captureFieldPreviews;
using detail::captureGridCells;
using detail::changedColumns;
using detail::collapseSortedRuns;
using detail::decodedFields;
using detail::effectiveKeyColumns;
using detail::fieldText;
using detail::fieldsEqual;
using detail::fieldsPreview;
using detail::fillBuffer;
using detail::findKeyResync;
using detail::findResync;
using detail::fieldsEquivalent;
using detail::isIgnoredColumn;
using detail::keyToleranceActive;
using detail::keysEquivalent;
using detail::normalizedField;
using detail::text;

TableDifference::TableDifference()
    : kind(Modified),
      rowA(0),
      rowB(0),
      offsetA(0),
      offsetB(0),
      fieldCountA(0),
      fieldCountB(0)
{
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
      equalRowsFound(0)
{
}

QString differenceKindName(DifferenceKind kind)
{
    switch (kind) {
    case Modified:
        return text("修改");
    case LeftOnly:
        return text("仅左侧");
    case RightOnly:
        return text("仅右侧");
    case HeaderDifferent:
        return text("表头不同");
    case Equal:
        return text("相同");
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

TableCompareResult compareTables(const QString& pathA,
                                 const QString& pathB,
                                 const TableCompareOptions& options,
                                 CancelCallback shouldCancel,
                                 ProgressCallback onProgress)
{
    TableCompareResult result;
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    if (!infoA.exists() || !infoA.isFile() || !infoB.exists() || !infoB.isFile()) {
        result.error = text("左侧或右侧表格文件不存在。");
        return result;
    }
    const char rightDelimiter = options.delimiterB != 0 ? options.delimiterB : options.delimiter;
    if (options.delimiter == '"' || options.delimiter == '\r' || options.delimiter == '\n'
        || rightDelimiter == '"' || rightDelimiter == '\r' || rightDelimiter == '\n'
        || options.keyColumn < -1 || options.keyColumn > 4095
        || options.keyColumns.size() > 4096
        || options.numericTolerance < 0.0
        || options.numericTolerance > 1.0e100
        || options.dateTimeToleranceSeconds < 0
        || options.dateTimeToleranceSeconds > 315360000ll
        || options.sortMemoryBytes < 1024ll * 1024ll
        || options.sortMemoryBytes > 512ll * 1024ll * 1024ll
        || (options.alignColumnsByHeader && !options.hasHeader)
        || options.lookaheadRecords < 1 || options.lookaheadRecords > 1024
        || options.maxRecordBytes < 2 || options.maxRecordBytes > 64ll * 1024ll * 1024ll
        || options.maxDifferences == 0) {
        result.error = text("表格比较参数超出有效范围。");
        return result;
    }
    const QVector<int> keyColumns = effectiveKeyColumns(options);
    const bool tolerantKeys = !keyColumns.isEmpty()
        && keyToleranceActive(keyColumns, options);
    if (options.sortByKeyColumns && keyColumns.isEmpty()) {
        result.error = text("按关键列外部排序需要至少一个关键列。");
        return result;
    }
    if (options.sortByKeyColumns
        && !options.sortTemporaryDirectory.trimmed().isEmpty()
        && !QFileInfo(options.sortTemporaryDirectory.trimmed()).isDir()) {
        result.error = text("表格排序临时目录不存在或不是目录。");
        return result;
    }
    QSet<int> uniqueKeyColumns;
    for (int i = 0; i < keyColumns.size(); ++i) {
        const int column = keyColumns.at(i);
        if (column < 0 || column > 4095 || uniqueKeyColumns.contains(column)) {
            result.error = text("关键列必须是有效且不重复的列编号（范围 1 到 4096）。");
            return result;
        }
        uniqueKeyColumns.insert(column);
    }
    for (QSet<int>::const_iterator it = options.ignoredColumns.constBegin();
         it != options.ignoredColumns.constEnd(); ++it) {
        const int column = *it;
        if (column < 0 || column > 4095 || uniqueKeyColumns.contains(column)) {
            result.error = text("忽略列参数无效，且关键列不能被忽略。");
            return result;
        }
    }

    result.progress.sizeA = static_cast<quint64>(infoA.size());
    result.progress.sizeB = static_cast<quint64>(infoB.size());
    const QDateTime modifiedA = infoA.lastModified();
    const QDateTime modifiedB = infoB.lastModified();
    QVector<int> resolvedFixedWidths = options.fixedColumnWidths;
    if (resolvedFixedWidths.isEmpty() && options.delimiter == '\0') {
        resolvedFixedWidths = detectFixedWidthColumns(pathA);
        if (resolvedFixedWidths.isEmpty()) resolvedFixedWidths = detectFixedWidthColumns(pathB);
    }
    DelimitedRecordReader readerA(pathA, options.delimiter, options.maxRecordBytes,
                                  shouldCancel, resolvedFixedWidths);
    DelimitedRecordReader readerB(pathB, rightDelimiter, options.maxRecordBytes,
                                  shouldCancel, resolvedFixedWidths);
    if (!readerA.open() || !readerB.open()) {
        result.error = readerA.failed() ? readerA.error() : readerB.error();
        return result;
    }

    const auto updateProgress = [&]() {
        result.progress.bytesReadA = readerA.bytesRead();
        result.progress.bytesReadB = readerB.bytesRead();
        if (onProgress) {
            onProgress(result.progress);
        }
    };
    const auto inputsUnchanged = [&]() {
        const QFileInfo currentA(pathA);
        const QFileInfo currentB(pathB);
        return currentA.exists() && currentA.isFile()
            && currentB.exists() && currentB.isFile()
            && currentA.size() == infoA.size()
            && currentB.size() == infoB.size()
            && currentA.lastModified() == modifiedA
            && currentB.lastModified() == modifiedB;
    };
    const auto appendDifference = [&](DifferenceKind kind,
                                      const TableRecord* left,
                                      const TableRecord* right) {
        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            return;
        }
        ++result.progress.differencesFound;
        if (static_cast<quint64>(result.differences.size()) < options.maxDifferences
            && result.differences.size() < (std::numeric_limits<int>::max)()) {
            TableDifference difference;
            difference.kind = kind;
            if (left) {
                difference.rowA = left->rowNumber;
                difference.offsetA = left->offset;
                difference.previewA = left->preview;
                difference.key = left->key;
            }
            if (right) {
                difference.rowB = right->rowNumber;
                difference.offsetB = right->offset;
                difference.previewB = right->preview;
                if (difference.key.isEmpty()) {
                    difference.key = right->key;
                }
            }
            if (left && right) {
                TableCompareOptions differenceOptions = options;
                if (kind == HeaderDifferent) {
                    differenceOptions.numericTolerance = 0.0;
                    differenceOptions.dateTimeToleranceSeconds = 0;
                }
                difference.changedColumns = changedColumns(
                    left->fields, right->fields, differenceOptions);
            }
            captureFieldPreviews(left, right, &difference);
            result.differences.append(difference);
        }
        if (result.progress.differencesFound >= options.maxDifferences) {
            result.maxDifferencesReached = true;
        }
    };
    const auto appendEqual = [&](const TableRecord* left,
                                 const TableRecord* right) {
        ++result.equalRowsFound;
        if (options.maxEqualRows == 0
            || static_cast<quint64>(result.equalRows.size()) >= options.maxEqualRows
            || result.equalRows.size() >= (std::numeric_limits<int>::max)()) {
            return;
        }
        TableDifference row;
        row.kind = Equal;
        if (left) {
            row.rowA = left->rowNumber;
            row.offsetA = left->offset;
            row.previewA = left->preview;
            row.key = left->key;
            row.fieldCountA = left->fields.size();
        }
        if (right) {
            row.rowB = right->rowNumber;
            row.offsetB = right->offset;
            row.previewB = right->preview;
            if (row.key.isEmpty()) {
                row.key = right->key;
            }
            row.fieldCountB = right->fields.size();
        }
        captureGridCells(left, right, &row);
        result.equalRows.append(row);
    };

    QVector<int> rightColumnOrder;
    if (options.hasHeader) {
        QVector<QByteArray> rawA;
        QVector<QByteArray> rawB;
        quint64 row = 0;
        quint64 offset = 0;
        const bool hasA = readerA.read(&rawA, &row, &offset);
        const bool hasB = readerB.read(&rawB, &row, &offset);
        if (readerA.canceled() || readerB.canceled()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        if (readerA.failed() || readerB.failed()) {
            result.error = readerA.failed() ? readerA.error() : readerB.error();
            updateProgress();
            return result;
        }
        if (!hasA || !hasB) {
            result.error = text("启用表头时两个表格都必须至少包含一条记录。");
            updateProgress();
            return result;
        }
        QVector<QByteArray> normalizedA;
        QVector<QByteArray> normalizedB;
        for (int i = 0; i < rawA.size(); ++i) {
            normalizedA.append(normalizedField(rawA.at(i), options));
        }
        for (int i = 0; i < rawB.size(); ++i) {
            normalizedB.append(normalizedField(rawB.at(i), options));
        }
        result.headerA = decodedFields(rawA);
        result.headerB = decodedFields(rawB);
        bool sameColumns = false;
        if (options.alignColumnsByHeader
            && !buildColumnOrder(normalizedA,
                                 normalizedB,
                                 options,
                                 &rightColumnOrder,
                                 &sameColumns,
                                 &result.error)) {
            updateProgress();
            return result;
        }
        for (int i = 0; i < keyColumns.size(); ++i) {
            const int kc = keyColumns.at(i);
            const bool rightKeyValid = !rightColumnOrder.isEmpty()
                ? (kc < rightColumnOrder.size() && rightColumnOrder.at(kc) >= 0)
                : (kc < normalizedB.size());
            if (kc >= normalizedA.size() || !rightKeyValid) {
                result.error = text("关键列超出表头列数。");
                updateProgress();
                return result;
            }
        }
        QVector<QByteArray> comparableB = normalizedB;
        if (!rightColumnOrder.isEmpty()) {
            QHash<QString, QString> foldedMap;
            for (auto it = options.columnNameMapping.constBegin();
                 it != options.columnNameMapping.constEnd(); ++it) {
                foldedMap.insert(it.key().trimmed().toCaseFolded(),
                                 it.value().trimmed().toCaseFolded());
            }
            comparableB.clear();
            comparableB.reserve(rightColumnOrder.size());
            for (int i = 0; i < rightColumnOrder.size(); ++i) {
                const int src = rightColumnOrder.at(i);
                if (src < 0 || src >= normalizedB.size()) {
                    comparableB.append(QByteArray());
                } else if (!foldedMap.isEmpty() && i < normalizedA.size()
                           && !isIgnoredColumn(i, options)) {
                    const QString lk = fieldText(normalizedA.at(i)).trimmed().toCaseFolded();
                    const QString rk = fieldText(normalizedB.at(src)).trimmed().toCaseFolded();
                    if (foldedMap.contains(lk) && foldedMap.value(lk) == rk) {
                        comparableB.append(normalizedA.at(i));
                    } else {
                        comparableB.append(normalizedB.at(src));
                    }
                } else {
                    comparableB.append(normalizedB.at(src));
                }
            }
            result.rightColumnOrder = rightColumnOrder;
        }
        TableCompareOptions headerOptions = options;
        headerOptions.numericTolerance = 0.0;
        headerOptions.dateTimeToleranceSeconds = 0;
        if (!fieldsEqual(normalizedA, comparableB, headerOptions)) {
            TableRecord headerA;
            headerA.rowNumber = 1;
            headerA.offset = 0;
            headerA.fields = normalizedA;
            headerA.preview = fieldsPreview(rawA);
            headerA.key = text("表头");
            TableRecord headerB;
            headerB.rowNumber = 1;
            headerB.offset = 0;
            headerB.fields = comparableB;
            headerB.preview = fieldsPreview(rawB);
            headerB.key = text("表头");
            appendDifference(HeaderDifferent, &headerA, &headerB);
        }
    }

    if (options.sortByKeyColumns) {
        const QString temporaryRoot = options.sortTemporaryDirectory.trimmed().isEmpty()
            ? QDir::tempPath()
            : options.sortTemporaryDirectory.trimmed();
        QTemporaryDir temporaryDirectory(
            QDir(temporaryRoot).filePath(text("Compare_table_sort_XXXXXX")));
        if (!temporaryDirectory.isValid()) {
            result.error = text("无法创建表格排序临时目录：") + temporaryRoot;
            updateProgress();
            return result;
        }

        QStringList leftRuns;
        QStringList rightRuns;
        bool sortCanceled = false;
        const std::function<void()> reportProgress = [&]() { updateProgress(); };
        if (!buildSortedRuns(&readerA,
                             options,
                             QVector<int>(),
                             keyColumns,
                             temporaryDirectory.path(),
                             text("left"),
                             shouldCancel,
                             reportProgress,
                             &leftRuns,
                             &result.error,
                             &sortCanceled)
            || !buildSortedRuns(&readerB,
                                options,
                                rightColumnOrder,
                                keyColumns,
                                temporaryDirectory.path(),
                                text("right"),
                                shouldCancel,
                                reportProgress,
                                &rightRuns,
                                &result.error,
                                &sortCanceled)) {
            result.canceled = sortCanceled;
            updateProgress();
            return result;
        }
        result.progress.phase = SortingRuns;
        updateProgress();
        if (!collapseSortedRuns(&leftRuns,
                                   temporaryDirectory.path(),
                                   text("left"),
                                   shouldCancel,
                                   reportProgress,
                                   &result.error,
                                   &sortCanceled)
            || !collapseSortedRuns(&rightRuns,
                                   temporaryDirectory.path(),
                                   text("right"),
                                   shouldCancel,
                                   reportProgress,
                                   &result.error,
                                   &sortCanceled)) {
            result.canceled = sortCanceled;
            updateProgress();
            return result;
        }

        result.progress.phase = ComparingSortedRecords;
        updateProgress();

        SortedRunReader* leftRun = 0;
        SortedRunReader* rightRun = 0;
        if (!leftRuns.isEmpty()) {
            leftRun = new SortedRunReader(leftRuns.first());
            if (!leftRun->open(&result.error)) {
                delete leftRun;
                updateProgress();
                return result;
            }
        }
        if (!rightRuns.isEmpty()) {
            rightRun = new SortedRunReader(rightRuns.first());
            if (!rightRun->open(&result.error)) {
                delete leftRun;
                delete rightRun;
                updateProgress();
                return result;
            }
        }

        if (tolerantKeys) {
            const int window = qMax(1, options.lookaheadRecords + 1);
            QVector<TableRecord> leftRecords;
            QVector<TableRecord> rightRecords;
            bool leftAtEnd = leftRun == 0;
            bool rightAtEnd = rightRun == 0;
            const auto fillBuffers = [&]() -> bool {
                while (!leftAtEnd && leftRecords.size() < window) {
                    TableRecord record;
                    bool atEnd = false;
                    if (!leftRun->read(&record, &atEnd, &result.error)) {
                        return false;
                    }
                    leftAtEnd = atEnd;
                    if (!atEnd) {
                        leftRecords.append(record);
                    }
                }
                while (!rightAtEnd && rightRecords.size() < window) {
                    TableRecord record;
                    bool atEnd = false;
                    if (!rightRun->read(&record, &atEnd, &result.error)) {
                        return false;
                    }
                    rightAtEnd = atEnd;
                    if (!atEnd) {
                        rightRecords.append(record);
                    }
                }
                return true;
            };
            if (!fillBuffers()) {
                delete leftRun;
                delete rightRun;
                updateProgress();
                return result;
            }

            quint64 recordsCompared = 0;
            while ((!leftRecords.isEmpty() || !rightRecords.isEmpty())
                   && !(result.maxDifferencesReached && options.stopAfterMaxDifferences)) {
                if (shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
                if (leftRecords.isEmpty()) {
                    appendDifference(RightOnly, 0, &rightRecords.first());
                    rightRecords.removeFirst();
                } else if (rightRecords.isEmpty()) {
                    appendDifference(LeftOnly, &leftRecords.first(), 0);
                    leftRecords.removeFirst();
                } else if (keysEquivalent(leftRecords.first(), rightRecords.first(),
                                          keyColumns, options)) {
                    if (!fieldsEqual(leftRecords.first().fields, rightRecords.first().fields,
                                     options)) {
                        appendDifference(Modified, &leftRecords.first(), &rightRecords.first());
                    } else {
                        appendEqual(&leftRecords.first(), &rightRecords.first());
                    }
                    leftRecords.removeFirst();
                    rightRecords.removeFirst();
                } else {
                    int leftIndex = -1;
                    int rightIndex = -1;
                    if (findKeyResync(leftRecords, rightRecords, keyColumns, options,
                                      &leftIndex, &rightIndex)) {
                        // Emit the unmatched prefix in key order; the matched heads
                        // remain and pair on the next iteration.
                        int remainingLeft = leftIndex;
                        int remainingRight = rightIndex;
                        while (remainingLeft > 0 || remainingRight > 0) {
                            if (remainingLeft == 0) {
                                appendDifference(RightOnly, 0, &rightRecords.first());
                                rightRecords.removeFirst();
                                --remainingRight;
                            } else if (remainingRight == 0
                                       || leftRecords.first().matchKey
                                              <= rightRecords.first().matchKey) {
                                appendDifference(LeftOnly, &leftRecords.first(), 0);
                                leftRecords.removeFirst();
                                --remainingLeft;
                            } else {
                                appendDifference(RightOnly, 0, &rightRecords.first());
                                rightRecords.removeFirst();
                                --remainingRight;
                            }
                            if ((++recordsCompared & 1023ull) == 0) {
                                updateProgress();
                            }
                        }
                    } else if (leftRecords.first().matchKey
                               < rightRecords.first().matchKey) {
                        appendDifference(LeftOnly, &leftRecords.first(), 0);
                        leftRecords.removeFirst();
                    } else {
                        appendDifference(RightOnly, 0, &rightRecords.first());
                        rightRecords.removeFirst();
                    }
                }
                if ((++recordsCompared & 1023ull) == 0) {
                    updateProgress();
                }
                if (!fillBuffers()) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            }
            delete leftRun;
            delete rightRun;
            updateProgress();
            if (!inputsUnchanged()) {
                result.error = text("比较期间表格文件发生变化，请重新比较。");
                return result;
            }
            result.equal = result.progress.differencesFound == 0;
            result.ok = true;
            return result;
        }

        TableRecord leftRecord;
        TableRecord rightRecord;
        bool leftAtEnd = leftRun == 0;
        bool rightAtEnd = rightRun == 0;
        if (leftRun && !leftRun->read(&leftRecord, &leftAtEnd, &result.error)) {
            delete leftRun;
            delete rightRun;
            updateProgress();
            return result;
        }
        if (rightRun && !rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
            delete leftRun;
            delete rightRun;
            updateProgress();
            return result;
        }

        quint64 recordsCompared = 0;
        while ((!leftAtEnd || !rightAtEnd)
               && !(result.maxDifferencesReached && options.stopAfterMaxDifferences)) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                delete leftRun;
                delete rightRun;
                updateProgress();
                return result;
            }
            if (leftAtEnd) {
                appendDifference(RightOnly, 0, &rightRecord);
                if (!rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else if (rightAtEnd) {
                appendDifference(LeftOnly, &leftRecord, 0);
                if (!leftRun->read(&leftRecord, &leftAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else if (leftRecord.matchKey == rightRecord.matchKey) {
                if (!fieldsEqual(leftRecord.fields, rightRecord.fields, options)) {
                    appendDifference(Modified, &leftRecord, &rightRecord);
                } else {
                    appendEqual(&leftRecord, &rightRecord);
                }
                if (!leftRun->read(&leftRecord, &leftAtEnd, &result.error)
                    || !rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else if (leftRecord.matchKey < rightRecord.matchKey) {
                appendDifference(LeftOnly, &leftRecord, 0);
                if (!leftRun->read(&leftRecord, &leftAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            } else {
                appendDifference(RightOnly, 0, &rightRecord);
                if (!rightRun->read(&rightRecord, &rightAtEnd, &result.error)) {
                    delete leftRun;
                    delete rightRun;
                    updateProgress();
                    return result;
                }
            }
            if ((++recordsCompared & 1023ull) == 0) {
                updateProgress();
            }
        }
        delete leftRun;
        delete rightRun;
        updateProgress();
        if (!inputsUnchanged()) {
            result.error = text("比较期间表格文件发生变化，请重新比较。");
            return result;
        }
        result.equal = result.progress.differencesFound == 0;
        result.ok = true;
        return result;
    }

    QVector<TableRecord> left;
    QVector<TableRecord> right;
    const int bufferSize = !keyColumns.isEmpty() ? options.lookaheadRecords + 1 : 1;
    QString recordError;
    while (!(result.maxDifferencesReached && options.stopAfterMaxDifferences)) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        fillBuffer(&left,
                   &readerA,
                   options,
                   QVector<int>(),
                   keyColumns,
                   bufferSize,
                   &recordError);
        fillBuffer(&right,
                   &readerB,
                   options,
                   rightColumnOrder,
                   keyColumns,
                   bufferSize,
                   &recordError);
        if (readerA.canceled() || readerB.canceled()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        if (readerA.failed() || readerB.failed() || !recordError.isEmpty()) {
            result.error = !recordError.isEmpty()
                ? recordError
                : (readerA.failed() ? readerA.error() : readerB.error());
            updateProgress();
            return result;
        }
        updateProgress();
        if (left.isEmpty() && right.isEmpty()) {
            break;
        }
        if (left.isEmpty()) {
            appendDifference(RightOnly, 0, &right.first());
            right.removeFirst();
        } else if (right.isEmpty()) {
            appendDifference(LeftOnly, &left.first(), 0);
            left.removeFirst();
        } else if (keyColumns.isEmpty()
                   || (tolerantKeys
                           ? keysEquivalent(left.first(), right.first(), keyColumns, options)
                           : left.first().matchKey == right.first().matchKey)) {
            if (!fieldsEqual(left.first().fields, right.first().fields, options)) {
                appendDifference(Modified, &left.first(), &right.first());
            } else {
                appendEqual(&left.first(), &right.first());
            }
            left.removeFirst();
            right.removeFirst();
        } else {
            int leftIndex = -1;
            int rightIndex = -1;
            const bool resynced = tolerantKeys
                ? findKeyResync(left, right, keyColumns, options, &leftIndex, &rightIndex)
                : findResync(left, right, &leftIndex, &rightIndex);
            if (resynced) {
                const int paired = qMin(leftIndex, rightIndex);
                for (int i = 0; i < paired; ++i) {
                    appendDifference(Modified, &left.at(i), &right.at(i));
                }
                for (int i = paired; i < leftIndex; ++i) {
                    appendDifference(LeftOnly, &left.at(i), 0);
                }
                for (int i = paired; i < rightIndex; ++i) {
                    appendDifference(RightOnly, 0, &right.at(i));
                }
                left.remove(0, leftIndex);
                right.remove(0, rightIndex);
            } else {
                appendDifference(Modified, &left.first(), &right.first());
                left.removeFirst();
                right.removeFirst();
            }
        }
    }

    updateProgress();
    if (!inputsUnchanged()) {
        result.error = text("比较期间表格文件发生变化，请重新比较。");
        return result;
    }
    result.equal = result.progress.differencesFound == 0;
    result.ok = true;
    return result;
}

namespace detail {

namespace {

qint64 recordMemoryBytes(const TableRecord& record)
{
    qint64 bytes = 256 + record.matchKey.size()
        + static_cast<qint64>(record.key.size() + record.preview.size()) * 2;
    for (int i = 0; i < record.fields.size(); ++i) {
        bytes += 32 + record.fields.at(i).size();
    }
    return bytes;
}

bool recordLess(const TableRecord& left, const TableRecord& right)
{
    if (left.matchKey != right.matchKey) {
        return left.matchKey < right.matchKey;
    }
    return left.rowNumber < right.rowNumber;
}

void writeRunRecord(QDataStream* stream, const TableRecord& record)
{
    *stream << record.rowNumber
            << record.offset
            << record.fields
            << record.matchKey
            << record.key
            << record.preview;
}

bool writeSortedRun(const QString& path,
                    QVector<TableRecord>* records,
                    QString* error)
{
    std::sort(records->begin(), records->end(), recordLess);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = text("无法创建表格排序临时文件：") + file.errorString();
        return false;
    }
    QDataStream stream(&file);
    stream.setVersion(QDataStream::Qt_5_12);
    for (int i = 0; i < records->size(); ++i) {
        writeRunRecord(&stream, records->at(i));
        if (stream.status() != QDataStream::Ok) {
            *error = text("写入表格排序临时文件失败：") + file.errorString();
            return false;
        }
    }
    if (!file.flush() || file.error() != QFile::NoError) {
        *error = text("刷新表格排序临时文件失败：") + file.errorString();
        return false;
    }
    records->clear();
    return true;
}

struct MergeItem {
    TableRecord record;
    int readerIndex;
};

struct MergeItemGreater {
    bool operator()(const MergeItem& left, const MergeItem& right) const
    {
        return recordLess(right.record, left.record);
    }
};

bool mergeRunGroup(const QStringList& inputs,
                   const QString& output,
                   CancelCallback shouldCancel,
                   const std::function<void()>& reportProgress,
                   QString* error,
                   bool* canceled)
{
    QVector<SortedRunReader*> readers;
    QVector<MergeItem> heap;
    for (int i = 0; i < inputs.size(); ++i) {
        SortedRunReader* reader = new SortedRunReader(inputs.at(i));
        if (!reader->open(error)) {
            delete reader;
            for (int j = 0; j < readers.size(); ++j) {
                delete readers.at(j);
            }
            return false;
        }
        readers.append(reader);
        MergeItem item;
        item.readerIndex = i;
        bool atEnd = false;
        if (!reader->read(&item.record, &atEnd, error)) {
            for (int j = 0; j < readers.size(); ++j) {
                delete readers.at(j);
            }
            return false;
        }
        if (!atEnd) {
            heap.append(item);
        }
    }
    std::make_heap(heap.begin(), heap.end(), MergeItemGreater());

    QFile file(output);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = text("无法创建表格归并临时文件：") + file.errorString();
        for (int i = 0; i < readers.size(); ++i) {
            delete readers.at(i);
        }
        return false;
    }
    QDataStream stream(&file);
    stream.setVersion(QDataStream::Qt_5_12);
    quint64 recordsWritten = 0;
    while (!heap.isEmpty()) {
        if ((recordsWritten & 1023ull) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            for (int i = 0; i < readers.size(); ++i) {
                delete readers.at(i);
            }
            return false;
        }
        std::pop_heap(heap.begin(), heap.end(), MergeItemGreater());
        MergeItem item = heap.takeLast();
        writeRunRecord(&stream, item.record);
        if (stream.status() != QDataStream::Ok) {
            *error = text("写入表格归并临时文件失败：") + file.errorString();
            for (int i = 0; i < readers.size(); ++i) {
                delete readers.at(i);
            }
            return false;
        }
        ++recordsWritten;
        bool atEnd = false;
        if (!readers.at(item.readerIndex)->read(&item.record, &atEnd, error)) {
            for (int i = 0; i < readers.size(); ++i) {
                delete readers.at(i);
            }
            return false;
        }
        if (!atEnd) {
            heap.append(item);
            std::push_heap(heap.begin(), heap.end(), MergeItemGreater());
        }
        if ((recordsWritten & 8191ull) == 0) {
            reportProgress();
        }
    }
    if (!file.flush() || file.error() != QFile::NoError) {
        *error = text("刷新表格归并临时文件失败：") + file.errorString();
        for (int i = 0; i < readers.size(); ++i) {
            delete readers.at(i);
        }
        return false;
    }
    file.close();
    for (int i = 0; i < readers.size(); ++i) {
        delete readers.at(i);
    }
    for (int i = 0; i < inputs.size(); ++i) {
        QFile::remove(inputs.at(i));
    }
    reportProgress();
    return true;
}

} // namespace

SortedRunReader::SortedRunReader(const QString& path)
    : file_(path), stream_(&file_)
{
    stream_.setVersion(QDataStream::Qt_5_12);
}

bool SortedRunReader::open(QString* error)
{
    if (!file_.open(QIODevice::ReadOnly)) {
        *error = text("无法读取表格排序临时文件：") + file_.errorString();
        return false;
    }
    return true;
}

bool SortedRunReader::read(TableRecord* record, bool* atEnd, QString* error)
{
    if (file_.atEnd()) {
        *atEnd = true;
        return true;
    }
    stream_ >> record->rowNumber
            >> record->offset
            >> record->fields
            >> record->matchKey
            >> record->key
            >> record->preview;
    if (stream_.status() != QDataStream::Ok) {
        *error = text("表格排序临时文件已损坏或读取失败：") + file_.fileName();
        return false;
    }
    *atEnd = false;
    return true;
}

bool buildSortedRuns(DelimitedRecordReader* reader,
                     const TableCompareOptions& options,
                     const QVector<int>& columnOrder,
                     const QVector<int>& keyColumns,
                     const QString& directory,
                     const QString& prefix,
                     CancelCallback shouldCancel,
                     const std::function<void()>& reportProgress,
                     QStringList* runs,
                     QString* error,
                     bool* canceled)
{
    QVector<TableRecord> records;
    qint64 memoryBytes = 0;
    quint64 lastProgressBytes = reader->bytesRead();
    int runIndex = 0;
    while (true) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return false;
        }
        TableRecord record;
        if (!readRecord(reader, options, columnOrder, keyColumns, &record, error)) {
            break;
        }
        memoryBytes += recordMemoryBytes(record);
        records.append(record);
        if (reader->bytesRead() - lastProgressBytes >= 1024ull * 1024ull) {
            reportProgress();
            lastProgressBytes = reader->bytesRead();
        }
        if (memoryBytes >= options.sortMemoryBytes) {
            const QString path = QDir(directory).filePath(
                prefix + text("_run_%1.bin").arg(runIndex++));
            if (!writeSortedRun(path, &records, error)) {
                return false;
            }
            runs->append(path);
            memoryBytes = 0;
        }
    }
    if (reader->canceled()) {
        *canceled = true;
        return false;
    }
    if (reader->failed()) {
        *error = reader->error();
        return false;
    }
    if (!error->isEmpty()) {
        return false;
    }
    if (!records.isEmpty()) {
        const QString path = QDir(directory).filePath(
            prefix + text("_run_%1.bin").arg(runIndex));
        if (!writeSortedRun(path, &records, error)) {
            return false;
        }
        runs->append(path);
    }
    reportProgress();
    return true;
}

bool collapseSortedRuns(QStringList* runs,
                        const QString& directory,
                        const QString& prefix,
                        CancelCallback shouldCancel,
                        const std::function<void()>& reportProgress,
                        QString* error,
                        bool* canceled)
{
    const int fanIn = 32;
    int pass = 0;
    while (runs->size() > 1) {
        QStringList next;
        for (int start = 0; start < runs->size(); start += fanIn) {
            const QStringList group = runs->mid(start, fanIn);
            if (group.size() == 1) {
                next.append(group.first());
                continue;
            }
            const QString output = QDir(directory).filePath(
                prefix + text("_merge_%1_%2.bin").arg(pass).arg(start / fanIn));
            if (!mergeRunGroup(group,
                               output,
                               shouldCancel,
                               reportProgress,
                               error,
                               canceled)) {
                return false;
            }
            next.append(output);
        }
        *runs = next;
        ++pass;
    }
    return true;
}

} // namespace detail

} // namespace tablecompare
