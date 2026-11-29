#include "textcomparer.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>

#include <limits>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct TextSegment {
    quint64 lineNumber;
    quint64 offset;
    QByteArray normalized;
    QString preview;
};

QByteArray stripLineEnding(const QByteArray& data)
{
    int length = data.size();
    while (length > 0 && (data.at(length - 1) == '\n' || data.at(length - 1) == '\r')) {
        --length;
    }
    return data.left(length);
}

QByteArray normalize(const QByteArray& data, const textcompare::TextCompareOptions& options)
{
    const QByteArray withoutEnding = stripLineEnding(data);
    if (!options.ignoreWhitespace && !options.ignoreCase) {
        return withoutEnding;
    }
    QString value = QString::fromUtf8(withoutEnding);
    if (options.ignoreWhitespace) {
        value = value.simplified();
    }
    if (options.ignoreCase) {
        value = value.toCaseFolded();
    }
    return value.toUtf8();
}

QString preview(const QByteArray& data)
{
    QString value = QString::fromUtf8(stripLineEnding(data));
    if (value.size() > 240) {
        value = value.left(240) + QChar(0x2026);
    }
    return value;
}

class SegmentReader {
public:
    SegmentReader(const QString& path, const QString& name,
                  const textcompare::TextCompareOptions& options)
        : data_(),
          file_(path),
          buffer_(),
          device_(&file_),
          name_(name),
          options_(options),
          lineNumber_(1),
          bytesRead_(0),
          failed_(false)
    {
    }

    SegmentReader(const QByteArray& data,
                  const QString& name,
                  const textcompare::TextCompareOptions& options)
        : data_(data),
          file_(),
          buffer_(&data_),
          device_(&buffer_),
          name_(name),
          options_(options),
          lineNumber_(1),
          bytesRead_(0),
          failed_(false)
    {
    }

    bool open()
    {
        if (!device_->open(QIODevice::ReadOnly)) {
            error_ = text("无法打开文本内容：%1。请检查读取权限或关闭独占文件的程序。").arg(name_);
            failed_ = true;
            return false;
        }
        return true;
    }

    bool read(TextSegment* segment)
    {
        if (device_->atEnd()) {
            return false;
        }
        const qint64 offset = device_->pos();
        const QByteArray data = device_->readLine(options_.maxSegmentBytes);
        if (data.isEmpty() && !device_->atEnd()) {
            error_ = text("读取文本内容失败：") + name_;
            failed_ = true;
            return false;
        }
        segment->lineNumber = lineNumber_;
        segment->offset = static_cast<quint64>(offset);
        segment->normalized = normalize(data, options_);
        segment->preview = ::preview(data);
        bytesRead_ = static_cast<quint64>(device_->pos());
        if (data.endsWith('\n')) {
            ++lineNumber_;
        }
        return true;
    }

    quint64 bytesRead() const { return bytesRead_; }
    bool failed() const { return failed_; }
    QString error() const { return error_; }

private:
    QByteArray data_;
    QFile file_;
    QBuffer buffer_;
    QIODevice* device_;
    QString name_;
    textcompare::TextCompareOptions options_;
    quint64 lineNumber_;
    quint64 bytesRead_;
    bool failed_;
    QString error_;
};

void fillBuffer(QVector<TextSegment>* buffer,
                SegmentReader* reader,
                int targetSize)
{
    while (buffer->size() < targetSize) {
        TextSegment segment;
        if (!reader->read(&segment)) {
            break;
        }
        buffer->append(segment);
    }
}

bool findResync(const QVector<TextSegment>& left,
                const QVector<TextSegment>& right,
                int* leftIndex,
                int* rightIndex)
{
    int bestScore = (std::numeric_limits<int>::max)();
    int bestLeft = -1;
    int bestRight = -1;
    QHash<QByteArray, QVector<int>> rightCandidates;
    for (int j = 0; j < right.size(); ++j) {
        rightCandidates[right.at(j).normalized].append(j);
    }
    for (int i = 0; i < left.size(); ++i) {
        const QVector<int> candidates = rightCandidates.value(left.at(i).normalized);
        for (int j : candidates) {
            if (i == 0 && j == 0) {
                continue;
            }
            if (left.at(i).normalized != right.at(j).normalized) {
                continue;
            }
            const int score = i + j;
            if (score < bestScore
                || (score == bestScore && qAbs(i - j) < qAbs(bestLeft - bestRight))) {
                bestScore = score;
                bestLeft = i;
                bestRight = j;
            }
        }
    }
    *leftIndex = bestLeft;
    *rightIndex = bestRight;
    return bestLeft >= 0;
}

bool inlineCharactersEqual(QChar left,
                           QChar right,
                           const textcompare::TextCompareOptions& options)
{
    if (options.ignoreWhitespace && left.isSpace() && right.isSpace()) return true;
    if (options.ignoreCase) {
        return QString(left).toCaseFolded() == QString(right).toCaseFolded();
    }
    return left == right;
}

bool containsVisibleDifference(const QString& value,
                               const textcompare::TextCompareOptions& options)
{
    if (!options.ignoreWhitespace) return !value.isEmpty();
    for (QChar character : value) {
        if (!character.isSpace()) return true;
    }
    return false;
}

void appendInlineRange(QVector<textcompare::InlineDifferenceRange>* ranges,
                       const QString& textValue,
                       int start,
                       int length,
                       const textcompare::TextCompareOptions& options)
{
    if (length <= 0 || !containsVisibleDifference(textValue.mid(start, length), options)) {
        return;
    }
    textcompare::InlineDifferenceRange range;
    range.start = start;
    range.length = length;
    ranges->append(range);
}

} // namespace

namespace textcompare {

TextDifference::TextDifference()
    : kind(Modified),
      lineA(0),
      lineB(0),
      insertionLineA(0),
      insertionLineB(0),
      offsetA(0),
      offsetB(0)
{
}

InlineDifferenceRange::InlineDifferenceRange()
    : start(0), length(0)
{
}

InlineDifference::InlineDifference()
    : boundedFallback(false)
{
}

InlineAlignment::InlineAlignment()
    : truncated(false)
{
}

TextCompareOptions::TextCompareOptions()
    : ignoreWhitespace(false),
      ignoreCase(false),
      lookaheadLines(32),
      maxSegmentBytes(256ll * 1024ll),
      maxDifferences(10000),
      stopAfterMaxDifferences(true)
{
}

TextProgress::TextProgress()
    : sizeA(0),
      sizeB(0),
      bytesReadA(0),
      bytesReadB(0),
      differencesFound(0)
{
}

TextCompareResult::TextCompareResult()
    : ok(false),
      canceled(false),
      equal(false),
      maxDifferencesReached(false)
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
    }
    return QString();
}

InlineDifference compareInlineText(const QString& textA,
                                   const QString& textB,
                                   const TextCompareOptions& options)
{
    InlineDifference result;
    int prefix = 0;
    while (prefix < textA.size() && prefix < textB.size()
           && inlineCharactersEqual(textA.at(prefix), textB.at(prefix), options)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < textA.size() - prefix && suffix < textB.size() - prefix
           && inlineCharactersEqual(textA.at(textA.size() - suffix - 1),
                                    textB.at(textB.size() - suffix - 1), options)) {
        ++suffix;
    }
    const int lengthA = textA.size() - prefix - suffix;
    const int lengthB = textB.size() - prefix - suffix;
    if (lengthA == 0 && lengthB == 0) return result;

    const quint64 matrixCells = static_cast<quint64>(lengthA + 1)
        * static_cast<quint64>(lengthB + 1);
    const quint64 maximumMatrixCells = 1000000;
    if (matrixCells > maximumMatrixCells) {
        result.boundedFallback = true;
        appendInlineRange(&result.rangesA, textA, prefix, lengthA, options);
        appendInlineRange(&result.rangesB, textB, prefix, lengthB, options);
        return result;
    }

    QVector<int> lengths(static_cast<int>(matrixCells), 0);
    const int columns = lengthB + 1;
    for (int i = lengthA - 1; i >= 0; --i) {
        for (int j = lengthB - 1; j >= 0; --j) {
            const int index = i * columns + j;
            if (inlineCharactersEqual(textA.at(prefix + i), textB.at(prefix + j), options)) {
                lengths[index] = lengths[(i + 1) * columns + j + 1] + 1;
            } else {
                lengths[index] = qMax(lengths[(i + 1) * columns + j],
                                      lengths[i * columns + j + 1]);
            }
        }
    }

    int i = 0;
    int j = 0;
    int runA = -1;
    int runB = -1;
    const auto flush = [&]() {
        if (runA >= 0) {
            appendInlineRange(&result.rangesA, textA, prefix + runA, i - runA, options);
        }
        if (runB >= 0) {
            appendInlineRange(&result.rangesB, textB, prefix + runB, j - runB, options);
        }
        runA = -1;
        runB = -1;
    };
    while (i < lengthA || j < lengthB) {
        if (i < lengthA && j < lengthB
            && inlineCharactersEqual(textA.at(prefix + i), textB.at(prefix + j), options)) {
            flush();
            ++i;
            ++j;
        } else if (j >= lengthB
                   || (i < lengthA
                       && lengths[(i + 1) * columns + j]
                           >= lengths[i * columns + j + 1])) {
            if (runA < 0) runA = i;
            ++i;
        } else {
            if (runB < 0) runB = j;
            ++j;
        }
    }
    flush();
    return result;
}

InlineAlignment alignInlineText(const QString& textA,
                                const QString& textB,
                                const TextCompareOptions& options,
                                int maxColumns)
{
    InlineAlignment result;
    if (maxColumns <= 0) {
        result.truncated = !textA.isEmpty() || !textB.isEmpty();
        return result;
    }
    const int outputColumns = qMin(maxColumns, 256);
    int prefix = 0;
    while (prefix < textA.size() && prefix < textB.size()
           && inlineCharactersEqual(textA.at(prefix), textB.at(prefix), options)) {
        ++prefix;
    }
    const int contextBefore = qMin(prefix, qMax(1, outputColumns / 4));
    const int startA = prefix - contextBefore;
    const int startB = prefix - contextBefore;
    const QString sliceA = textA.mid(startA, outputColumns);
    const QString sliceB = textB.mid(startB, outputColumns);
    const int lengthA = sliceA.size();
    const int lengthB = sliceB.size();
    const int columns = lengthB + 1;
    QVector<int> lengths((lengthA + 1) * columns, 0);
    for (int i = lengthA - 1; i >= 0; --i) {
        for (int j = lengthB - 1; j >= 0; --j) {
            const int index = i * columns + j;
            if (inlineCharactersEqual(sliceA.at(i), sliceB.at(j), options)) {
                lengths[index] = lengths[(i + 1) * columns + j + 1] + 1;
            } else {
                lengths[index] = qMax(lengths[(i + 1) * columns + j],
                                      lengths[i * columns + j + 1]);
            }
        }
    }
    QString alignedA;
    QString alignedB;
    alignedA.reserve(lengthA + lengthB);
    alignedB.reserve(lengthA + lengthB);
    int i = 0;
    int j = 0;
    while (i < lengthA || j < lengthB) {
        if (i < lengthA && j < lengthB
            && inlineCharactersEqual(sliceA.at(i), sliceB.at(j), options)) {
            alignedA.append(sliceA.at(i++));
            alignedB.append(sliceB.at(j++));
        } else if (j >= lengthB
                   || (i < lengthA
                       && lengths[(i + 1) * columns + j]
                           >= lengths[i * columns + j + 1])) {
            alignedA.append(sliceA.at(i++));
            alignedB.append(QChar(0x00B7));
        } else {
            alignedA.append(QChar(0x00B7));
            alignedB.append(sliceB.at(j++));
        }
    }
    const bool leadingTruncated = startA > 0 || startB > 0;
    int available = outputColumns - (leadingTruncated ? 1 : 0);
    bool trailingTruncated = startA + lengthA < textA.size()
        || startB + lengthB < textB.size()
        || alignedA.size() > available;
    if (trailingTruncated) --available;
    available = qMax(0, available);
    const QString leading = leadingTruncated ? QString(QChar(0x2026)) : QString();
    const QString trailing = trailingTruncated ? QString(QChar(0x2026)) : QString();
    result.textA = leading + alignedA.left(available) + trailing;
    result.textB = leading + alignedB.left(available) + trailing;
    result.truncated = leadingTruncated || trailingTruncated;
    return result;
}

static TextCompareResult compareTextReaders(SegmentReader& readerA,
                                            SegmentReader& readerB,
                                            quint64 sizeA,
                                            quint64 sizeB,
                                            const TextCompareOptions& options,
                                            CancelCallback shouldCancel,
                                            ProgressCallback onProgress)
{
    TextCompareResult result;
    if (options.lookaheadLines < 1 || options.lookaheadLines > 4096
        || options.maxSegmentBytes < 2 || options.maxSegmentBytes > 16ll * 1024ll * 1024ll
        || options.maxDifferences == 0) {
        result.error = text("文本比较参数超出有效范围。");
        return result;
    }

    result.progress.sizeA = sizeA;
    result.progress.sizeB = sizeB;
    if (!readerA.open() || !readerB.open()) {
        result.error = readerA.failed() ? readerA.error() : readerB.error();
        return result;
    }

    QVector<TextSegment> left;
    QVector<TextSegment> right;
    const int bufferSize = options.lookaheadLines + 1;

    const auto updateProgress = [&]() {
        result.progress.bytesReadA = readerA.bytesRead();
        result.progress.bytesReadB = readerB.bytesRead();
        if (onProgress) {
            onProgress(result.progress);
        }
    };
    const auto appendDifference = [&](DifferenceKind kind,
                                      const TextSegment* segmentA,
                                      const TextSegment* segmentB,
                                      quint64 insertionLineA,
                                      quint64 insertionLineB) {
        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            return;
        }
        ++result.progress.differencesFound;
        if (static_cast<quint64>(result.differences.size()) < options.maxDifferences
            && result.differences.size() < (std::numeric_limits<int>::max)()) {
            TextDifference difference;
            difference.kind = kind;
            difference.insertionLineA = insertionLineA;
            difference.insertionLineB = insertionLineB;
            if (segmentA) {
                difference.lineA = segmentA->lineNumber;
                difference.offsetA = segmentA->offset;
                difference.textA = segmentA->preview;
            }
            if (segmentB) {
                difference.lineB = segmentB->lineNumber;
                difference.offsetB = segmentB->offset;
                difference.textB = segmentB->preview;
            }
            result.differences.append(difference);
        }
        if (result.progress.differencesFound >= options.maxDifferences) {
            result.maxDifferencesReached = true;
        }
    };

    while (true) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        fillBuffer(&left, &readerA, bufferSize);
        fillBuffer(&right, &readerB, bufferSize);
        if (readerA.failed() || readerB.failed()) {
            result.error = readerA.failed() ? readerA.error() : readerB.error();
            updateProgress();
            return result;
        }
        updateProgress();

        if (left.isEmpty() && right.isEmpty()) {
            break;
        }
        if (left.isEmpty()) {
            appendDifference(RightOnly, 0, &right.first(), 0, 0);
            right.removeFirst();
        } else if (right.isEmpty()) {
            appendDifference(LeftOnly, &left.first(), 0, 0, 0);
            left.removeFirst();
        } else if (left.first().normalized == right.first().normalized) {
            left.removeFirst();
            right.removeFirst();
        } else {
            int leftIndex = -1;
            int rightIndex = -1;
            if (findResync(left, right, &leftIndex, &rightIndex)) {
                const int paired = qMin(leftIndex, rightIndex);
                for (int i = 0; i < paired; ++i) {
                    appendDifference(Modified, &left.at(i), &right.at(i), 0, 0);
                }
                for (int i = paired; i < leftIndex; ++i) {
                    appendDifference(LeftOnly, &left.at(i), 0, 0,
                                     right.at(rightIndex).lineNumber);
                }
                for (int i = paired; i < rightIndex; ++i) {
                    appendDifference(RightOnly, 0, &right.at(i),
                                     left.at(leftIndex).lineNumber, 0);
                }
                left.remove(0, leftIndex);
                right.remove(0, rightIndex);
            } else {
                appendDifference(Modified, &left.first(), &right.first(), 0, 0);
                left.removeFirst();
                right.removeFirst();
            }
        }

        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            updateProgress();
            result.equal = false;
            result.ok = true;
            return result;
        }
    }

    updateProgress();
    result.equal = result.progress.differencesFound == 0;
    result.ok = true;
    return result;
}

TextCompareResult compareTextFiles(const QString& pathA,
                                   const QString& pathB,
                                   const TextCompareOptions& options,
                                   CancelCallback shouldCancel,
                                   ProgressCallback onProgress)
{
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    if (!infoA.exists() || !infoA.isFile() || infoA.size() < 0
        || !infoB.exists() || !infoB.isFile() || infoB.size() < 0) {
        TextCompareResult result;
        result.error = text("左侧或右侧文本文件不存在。");
        return result;
    }
    SegmentReader readerA(pathA, text("左侧文件"), options);
    SegmentReader readerB(pathB, text("右侧文件"), options);
    return compareTextReaders(readerA, readerB,
                              static_cast<quint64>(infoA.size()),
                              static_cast<quint64>(infoB.size()),
                              options, shouldCancel, onProgress);
}

TextCompareResult compareTextContents(const QString& textA,
                                      const QString& textB,
                                      const TextCompareOptions& options,
                                      CancelCallback shouldCancel,
                                      ProgressCallback onProgress)
{
    const QByteArray dataA = textA.toUtf8();
    const QByteArray dataB = textB.toUtf8();
    SegmentReader readerA(dataA, text("左侧未保存文本"), options);
    SegmentReader readerB(dataB, text("右侧未保存文本"), options);
    return compareTextReaders(readerA, readerB,
                              static_cast<quint64>(dataA.size()),
                              static_cast<quint64>(dataB.size()),
                              options, shouldCancel, onProgress);
}

} // namespace textcompare
