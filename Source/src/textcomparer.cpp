#include "textcomparer.h"
#include "textcodec.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QPair>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QtZlib/zlib.h>
#include <private/qzipreader_p.h>

#include <algorithm>
#include <deque>
#include <limits>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct TextSegment {
    quint64 lineNumber;
    quint64 offset;
    QByteArray rawBody;
    QByteArray rawEol;
    QByteArray normalized;
    QString preview;
};

void splitLineEnding(const QByteArray& data, QByteArray* body, QByteArray* eol)
{
    int length = data.size();
    while (length > 0 && (data.at(length - 1) == '\n' || data.at(length - 1) == '\r')) {
        --length;
    }
    *body = data.left(length);
    *eol = data.mid(length);
}

QByteArray stripLineEnding(const QByteArray& data)
{
    int length = data.size();
    while (length > 0 && (data.at(length - 1) == '\n' || data.at(length - 1) == '\r')) {
        --length;
    }
    return data.left(length);
}

bool isCPreprocessorHash(const QString& value, int hashPos)
{
    static const QRegularExpression ppRx(
        QStringLiteral("^#(include|define|undef|ifdef|ifndef|if|elif|else|endif|pragma|error|line|warning)\\b"));
    return ppRx.match(value.mid(hashPos)).hasMatch();
}

QString stripComments(const QString& input)
{
    QString out;
    out.reserve(input.size());
    const int n = input.size();
    bool inSingle = false;
    bool inDouble = false;
    bool inBlock = false;
    int i = 0;
    while (i < n) {
        const QChar ch = input.at(i);
        const QChar next = (i + 1 < n) ? input.at(i + 1) : QChar();
        if (inBlock) {
            if (ch == QLatin1Char('*') && next == QLatin1Char('/')) {
                inBlock = false;
                i += 2;
            } else {
                ++i;
            }
            continue;
        }
        if (inSingle) {
            out.append(ch);
            if (ch == QLatin1Char('\\') && i + 1 < n) {
                out.append(next);
                i += 2;
                continue;
            }
            if (ch == QLatin1Char('\'')) inSingle = false;
            ++i;
            continue;
        }
        if (inDouble) {
            out.append(ch);
            if (ch == QLatin1Char('\\') && i + 1 < n) {
                out.append(next);
                i += 2;
                continue;
            }
            if (ch == QLatin1Char('"')) inDouble = false;
            ++i;
            continue;
        }
        if (ch == QLatin1Char('\'')) {
            inSingle = true;
            out.append(ch);
            ++i;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            inDouble = true;
            out.append(ch);
            ++i;
            continue;
        }
        if (ch == QLatin1Char('/') && next == QLatin1Char('/')) {
            while (!out.isEmpty() && (out.back() == QLatin1Char(' ') || out.back() == QLatin1Char('\t'))) {
                out.chop(1);
            }
            break;
        }
        if (ch == QLatin1Char('/') && next == QLatin1Char('*')) {
            inBlock = true;
            i += 2;
            continue;
        }
        if (ch == QLatin1Char('-') && next == QLatin1Char('-')
            && (i == 0 || input.at(i - 1).isSpace() || input.at(i - 1) == QLatin1Char(';') || input.at(i - 1) == QLatin1Char(','))
            && (i + 2 == n || input.at(i + 2).isSpace())) {
            while (!out.isEmpty() && (out.back() == QLatin1Char(' ') || out.back() == QLatin1Char('\t'))) {
                out.chop(1);
            }
            break;
        }
        if (ch == QLatin1Char('#') && !isCPreprocessorHash(input, i)) {
            while (!out.isEmpty() && (out.back() == QLatin1Char(' ') || out.back() == QLatin1Char('\t'))) {
                out.chop(1);
            }
            break;
        }
        out.append(ch);
        ++i;
    }
    return out;
}

bool compileIgnorePatterns(const QStringList& patterns,
                           QVector<QRegularExpression>* compiled,
                           QString* error)
{
    compiled->clear();
    compiled->reserve(patterns.size());
    for (const QString& raw : patterns) {
        const QString pattern = raw.trimmed();
        if (pattern.isEmpty()) continue;
        QRegularExpression rx(pattern);
        if (!rx.isValid()) {
            if (error) {
                *error = text("不重要文本正则表达式无效（%1）：%2")
                             .arg(pattern, rx.errorString());
            }
            return false;
        }
        compiled->append(rx);
    }
    return true;
}

QString normalizeWhitespace(const QString& input,
                            bool ignoreLead,
                            bool ignoreInner,
                            bool ignoreTrail)
{
    if (!ignoreLead && !ignoreInner && !ignoreTrail) return input;
    const int n = input.size();
    int start = 0;
    while (start < n && input.at(start).isSpace()) ++start;
    int end = n;
    while (end > start && input.at(end - 1).isSpace()) --end;

    const QString lead = ignoreLead ? QString() : input.left(start);
    const QString trail = ignoreTrail ? QString() : input.mid(end);
    QString middle = input.mid(start, end - start);
    if (ignoreInner && !middle.isEmpty()) {
        QString collapsed;
        collapsed.reserve(middle.size());
        bool prevSpace = false;
        for (const QChar ch : middle) {
            if (ch.isSpace()) {
                if (!prevSpace) {
                    collapsed.append(QLatin1Char(' '));
                    prevSpace = true;
                }
            } else {
                collapsed.append(ch);
                prevSpace = false;
            }
        }
        middle = collapsed;
    }
    return lead + middle + trail;
}

struct CompiledReplacement {
    QRegularExpression pattern;
    QString replacement;
};

bool compileReplacementRules(const QStringList& rules,
                             QVector<CompiledReplacement>* compiled,
                             QString* error)
{
    compiled->clear();
    for (const QString& raw : rules) {
        const QString trimmed = raw.trimmed();
        if (trimmed.isEmpty()) continue;
        int sep = trimmed.indexOf(QLatin1String("=>"));
        int sepLen = 2;
        if (sep < 0) {
            sep = trimmed.indexOf(QLatin1Char('='));
            sepLen = 1;
        }
        if (sep <= 0) {
            if (error) *error = text("等价替换规则格式无效（应为“原模式 => 目标文本”）：") + trimmed;
            return false;
        }
        const QString pat = trimmed.left(sep).trimmed();
        const QString rep = trimmed.mid(sep + sepLen).trimmed();
        QRegularExpression rx(pat);
        if (!rx.isValid()) {
            if (error) *error = text("等价替换规则正则无效：") + pat + text("（") + rx.errorString() + text("）");
            return false;
        }
        compiled->append({rx, rep});
    }
    return true;
}

QByteArray normalize(const QByteArray& rawBody,
                     const QByteArray& rawEol,
                     const textcompare::TextCompareOptions& options,
                     const QVector<QRegularExpression>& ignoreRegexes,
                     const QVector<CompiledReplacement>& replacementRules)
{
    const bool leadWs = options.ignoreWhitespace || options.ignoreLeadWs;
    const bool innerWs = options.ignoreWhitespace || options.ignoreInnerWs;
    const bool trailWs = options.ignoreWhitespace || options.ignoreTrailWs;
    const bool needsTransform = leadWs || innerWs || trailWs
        || options.ignoreCase || options.ignoreComments
        || !ignoreRegexes.isEmpty() || !replacementRules.isEmpty();
    QByteArray out = rawBody;
    if (needsTransform) {
        QString value = QString::fromUtf8(rawBody);
        if (options.ignoreComments) {
            value = stripComments(value);
        }
        for (const CompiledReplacement& rule : replacementRules) {
            value.replace(rule.pattern, rule.replacement);
        }
        for (const QRegularExpression& rx : ignoreRegexes) {
            value.remove(rx);
        }
        if (leadWs || innerWs || trailWs) {
            value = normalizeWhitespace(value, leadWs, innerWs, trailWs);
        }
        if (options.ignoreCase) {
            value = value.toCaseFolded();
        }
        out = value.toUtf8();
    }
    if (options.compareEol && !rawEol.isEmpty()) {
        out.append('\0');
        out.append(rawEol);
    }
    return out;
}

bool rawSegmentsDiffer(const TextSegment& a,
                       const TextSegment& b,
                       const textcompare::TextCompareOptions& options)
{
    return a.rawBody != b.rawBody || (options.compareEol && a.rawEol != b.rawEol);
}

bool isMinorOrphan(const TextSegment& seg,
                   const textcompare::TextCompareOptions& options)
{
    if (options.orphansImportant) return false;
    if (options.compareEol) {
        const int sep = seg.normalized.indexOf('\0');
        return sep == 0 || (sep < 0 && seg.normalized.isEmpty());
    }
    return seg.normalized.isEmpty();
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
                  const textcompare::TextCompareOptions& options,
                  const QVector<QRegularExpression>& ignoreRegexes,
                  const QVector<CompiledReplacement>& replacementRules)
        : data_(),
          file_(path),
          buffer_(),
          device_(&file_),
          name_(name),
          options_(options),
          ignoreRegexes_(ignoreRegexes),
          replacementRules_(replacementRules),
          encoding_(textcodec::Encoding::Utf8),
          lineNumber_(1),
          bytesRead_(0),
          failed_(false)
    {
    }

    SegmentReader(const QByteArray& data,
                  const QString& name,
                  const textcompare::TextCompareOptions& options,
                  const QVector<QRegularExpression>& ignoreRegexes,
                  const QVector<CompiledReplacement>& replacementRules)
        : data_(data),
          file_(),
          buffer_(&data_),
          device_(&buffer_),
          name_(name),
          options_(options),
          ignoreRegexes_(ignoreRegexes),
          replacementRules_(replacementRules),
          encoding_(textcodec::Encoding::Utf8),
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
        const QByteArray probe = device_->peek(65536);
        bool hasBom = false;
        if (!textcodec::detectEncoding(probe, &encoding_, &hasBom, true)) {
            encoding_ = textcodec::Encoding::Utf8;
            hasBom = false;
        }
        if (hasBom) {
            const int bom = textcodec::bomLength(probe, encoding_);
            if (bom > 0) {
                device_->read(bom);
                bytesRead_ = static_cast<quint64>(device_->pos());
            }
        }
        return true;
    }

    bool read(TextSegment* segment)
    {
        if (device_->atEnd()) {
            return false;
        }
        const qint64 offset = device_->pos();
        QByteArray data;
        if (encoding_ == textcodec::Encoding::Utf16Le
            || encoding_ == textcodec::Encoding::Utf16Be) {
            QByteArray rawUtf16;
            const qint64 limit = qMax<qint64>(2, options_.maxSegmentBytes & ~qint64(1));
            char pair[2];
            while (rawUtf16.size() < limit && !device_->atEnd()) {
                const qint64 got = device_->read(pair, 2);
                if (got <= 0) break;
                rawUtf16.append(pair, static_cast<int>(got));
                if (got < 2) break;
                const quint16 ch = encoding_ == textcodec::Encoding::Utf16Le
                    ? static_cast<quint16>(static_cast<unsigned char>(pair[0])
                                           | (static_cast<unsigned char>(pair[1]) << 8))
                    : static_cast<quint16>((static_cast<unsigned char>(pair[0]) << 8)
                                           | static_cast<unsigned char>(pair[1]));
                if (ch == 0x000Au) break;
                if (ch == 0x000Du) {
                    char nextPair[2];
                    const qint64 peeked = device_->peek(nextPair, 2);
                    if (peeked == 2) {
                        const quint16 nextCh = encoding_ == textcodec::Encoding::Utf16Le
                            ? static_cast<quint16>(static_cast<unsigned char>(nextPair[0])
                                                   | (static_cast<unsigned char>(nextPair[1]) << 8))
                            : static_cast<quint16>((static_cast<unsigned char>(nextPair[0]) << 8)
                                                   | static_cast<unsigned char>(nextPair[1]));
                        if (nextCh == 0x000Au && rawUtf16.size() + 2 <= limit) {
                            device_->read(nextPair, 2);
                            rawUtf16.append(nextPair, 2);
                        }
                    }
                    break;
                }
            }
            if (rawUtf16.isEmpty() && !device_->atEnd()) {
                error_ = text("读取文本内容失败：") + name_;
                failed_ = true;
                return false;
            }
            data = textcodec::decodeLine(rawUtf16, encoding_).toUtf8();
        } else {
            const qint64 limit = qMax<qint64>(1, options_.maxSegmentBytes);
            const QByteArray peeked = device_->peek(limit);
            if (peeked.isEmpty() && !device_->atEnd()) {
                error_ = text("读取文本内容失败：") + name_;
                failed_ = true;
                return false;
            }
            qint64 take = peeked.size();
            for (int k = 0; k < peeked.size(); ++k) {
                const char c = peeked.at(k);
                if (c == '\n') {
                    take = k + 1;
                    break;
                }
                if (c == '\r') {
                    if (k + 1 < peeked.size() && peeked.at(k + 1) == '\n') {
                        take = k + 2;
                    } else {
                        take = k + 1;
                    }
                    break;
                }
            }
            data = device_->read(take);
            if (data.size() == 1 && data.at(0) == '\r' && take == limit && !device_->atEnd()) {
                char nextByte = 0;
                if (device_->peek(&nextByte, 1) == 1 && nextByte == '\n') {
                    device_->read(&nextByte, 1);
                    data.append(nextByte);
                }
            }
            if (data.isEmpty() && !device_->atEnd()) {
                error_ = text("读取文本内容失败：") + name_;
                failed_ = true;
                return false;
            }
        }
        segment->lineNumber = lineNumber_;
        segment->offset = static_cast<quint64>(offset);
        splitLineEnding(data, &segment->rawBody, &segment->rawEol);
        if (encoding_ == textcodec::Encoding::Gb18030 && !segment->rawBody.isEmpty()) {
            segment->rawBody = textcodec::decodeLine(segment->rawBody, encoding_).toUtf8();
        }
        segment->normalized = normalize(segment->rawBody, segment->rawEol,
                                        options_, ignoreRegexes_, replacementRules_);
        segment->preview = ::preview(segment->rawBody);
        bytesRead_ = static_cast<quint64>(device_->pos());
        if (data.endsWith('\n') || data.endsWith('\r')) {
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
    QVector<QRegularExpression> ignoreRegexes_;
    QVector<CompiledReplacement> replacementRules_;
    textcodec::Encoding encoding_;
    quint64 lineNumber_;
    quint64 bytesRead_;
    bool failed_;
    QString error_;
};

void fillBuffer(std::deque<TextSegment>* buffer,
                SegmentReader* reader,
                int targetSize)
{
    while (static_cast<int>(buffer->size()) < targetSize) {
        TextSegment segment;
        if (!reader->read(&segment)) {
            break;
        }
        buffer->push_back(std::move(segment));
    }
}

bool findResync(const std::deque<TextSegment>& left,
                const std::deque<TextSegment>& right,
                int* leftIndex,
                int* rightIndex)
{
    int bestScore = (std::numeric_limits<int>::max)();
    int bestLeft = -1;
    int bestRight = -1;
    QHash<QByteArray, QVector<int>> rightCandidates;
    const int rSize = static_cast<int>(right.size());
    const int lSize = static_cast<int>(left.size());
    for (int j = 0; j < rSize; ++j) {
        rightCandidates[right[j].normalized].append(j);
    }
    for (int i = 0; i < lSize; ++i) {
        const QVector<int> candidates = rightCandidates.value(left[i].normalized);
        for (int j : candidates) {
            if (i == 0 && j == 0) {
                continue;
            }
            if (left[i].normalized != right[j].normalized) {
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

struct AlignPair {
    int a;
    int b;
};

constexpr quint64 kMaxAlignBytes = 64ull * 1024ull * 1024ull;
constexpr int kMaxAlignSegments = 500000;

double lineSimilarity(const QByteArray& left, const QByteArray& right)
{
    if (left == right) return 1.0;
    if (left.isEmpty() || right.isEmpty()) return 0.0;
    const int nA = left.size();
    const int nB = right.size();
    if (nA < 2 || nB < 2) {
        return left.at(0) == right.at(0) ? 0.5 : 0.0;
    }
    const int capA = qMin(nA, 512);
    const int capB = qMin(nB, 512);
    QVector<quint16> bigramsA;
    QVector<quint16> bigramsB;
    bigramsA.reserve(capA - 1);
    bigramsB.reserve(capB - 1);
    for (int i = 0; i + 1 < capA; ++i) {
        bigramsA.append(static_cast<quint16>(
            (static_cast<quint8>(left.at(i)) << 8)
            | static_cast<quint8>(left.at(i + 1))));
    }
    for (int j = 0; j + 1 < capB; ++j) {
        bigramsB.append(static_cast<quint16>(
            (static_cast<quint8>(right.at(j)) << 8)
            | static_cast<quint8>(right.at(j + 1))));
    }
    std::sort(bigramsA.begin(), bigramsA.end());
    std::sort(bigramsB.begin(), bigramsB.end());
    int ia = 0;
    int ib = 0;
    int common = 0;
    while (ia < bigramsA.size() && ib < bigramsB.size()) {
        if (bigramsA.at(ia) == bigramsB.at(ib)) {
            ++common;
            ++ia;
            ++ib;
        } else if (bigramsA.at(ia) < bigramsB.at(ib)) {
            ++ia;
        } else {
            ++ib;
        }
    }
    return (2.0 * common) / static_cast<double>(bigramsA.size() + bigramsB.size());
}

void myersMatches(const QVector<TextSegment>& segsA,
                  int a0,
                  int a1,
                  const QVector<TextSegment>& segsB,
                  int b0,
                  int b1,
                  int maxSteps,
                  const textcompare::CancelCallback& shouldCancel,
                  bool* canceled,
                  QVector<AlignPair>* out)
{
    if (*canceled) return;
    while (a0 < a1 && b0 < b1
           && segsA.at(a0).normalized == segsB.at(b0).normalized) {
        out->append({a0, b0});
        ++a0;
        ++b0;
    }
    QVector<AlignPair> suffix;
    while (a0 < a1 && b0 < b1
           && segsA.at(a1 - 1).normalized == segsB.at(b1 - 1).normalized) {
        suffix.append({a1 - 1, b1 - 1});
        --a1;
        --b1;
    }
    const auto flushSuffix = [&]() {
        for (int i = suffix.size() - 1; i >= 0; --i) {
            out->append(suffix.at(i));
        }
    };
    if (a0 >= a1 || b0 >= b1) {
        flushSuffix();
        return;
    }
    if (shouldCancel && shouldCancel()) {
        *canceled = true;
        return;
    }

    const int n = a1 - a0;
    const int m = b1 - b0;
    const int delta = n - m;
    const bool odd = (delta & 1) != 0;
    const int maxD = qMin((n + m + 1) / 2, maxSteps);
    const int offset = maxD + 1;
    QVector<int> vf(2 * maxD + 3, 0);
    QVector<int> vb(2 * maxD + 3, 0);

    bool found = false;
    int snakeA0 = 0;
    int snakeB0 = 0;
    int snakeA1 = 0;
    int snakeB1 = 0;

    for (int d = 0; d <= maxD && !found; ++d) {
        if ((d & 63) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return;
        }
        // Forward step
        for (int k = -d; k <= d; k += 2) {
            int x = 0;
            if (k == -d || (k != d && vf.at(offset + k - 1) < vf.at(offset + k + 1))) {
                x = vf.at(offset + k + 1);
            } else {
                x = vf.at(offset + k - 1) + 1;
            }
            int y = x - k;
            const int xStart = x;
            const int yStart = y;
            while (x < n && y < m
                   && segsA.at(a0 + x).normalized == segsB.at(b0 + y).normalized) {
                ++x;
                ++y;
            }
            vf[offset + k] = x;
            if (odd) {
                const int c = delta - k;
                if (c >= -(d - 1) && c <= (d - 1)
                    && vf.at(offset + k) + vb.at(offset + c) >= n) {
                    snakeA0 = a0 + xStart;
                    snakeB0 = b0 + yStart;
                    snakeA1 = a0 + x;
                    snakeB1 = b0 + y;
                    found = true;
                    break;
                }
            }
        }
        if (found) break;

        // Backward step
        for (int c = -d; c <= d; c += 2) {
            int rx = 0;
            if (c == -d || (c != d && vb.at(offset + c - 1) < vb.at(offset + c + 1))) {
                rx = vb.at(offset + c + 1);
            } else {
                rx = vb.at(offset + c - 1) + 1;
            }
            int ry = rx - c;
            const int rxStart = rx;
            const int ryStart = ry;
            while (rx < n && ry < m
                   && segsA.at(a1 - 1 - rx).normalized == segsB.at(b1 - 1 - ry).normalized) {
                ++rx;
                ++ry;
            }
            vb[offset + c] = rx;
            if (!odd) {
                const int k = delta - c;
                if (k >= -d && k <= d
                    && vf.at(offset + k) + vb.at(offset + c) >= n) {
                    snakeA0 = a0 + (n - rx);
                    snakeB0 = b0 + (m - ry);
                    snakeA1 = a0 + (n - rxStart);
                    snakeB1 = b0 + (m - ryStart);
                    found = true;
                    break;
                }
            }
        }
    }

    if (found) {
        myersMatches(segsA, a0, snakeA0, segsB, b0, snakeB0,
                     maxSteps, shouldCancel, canceled, out);
        if (*canceled) return;
        for (int i = snakeA0, j = snakeB0; i < snakeA1 && j < snakeB1; ++i, ++j) {
            out->append({i, j});
        }
        myersMatches(segsA, snakeA1, a1, segsB, snakeB1, b1,
                     maxSteps, shouldCancel, canceled, out);
        if (*canceled) return;
    }
    flushSuffix();
}

void patienceMatches(const QVector<TextSegment>& segsA,
                     int a0,
                     int a1,
                     const QVector<TextSegment>& segsB,
                     int b0,
                     int b1,
                     int maxSteps,
                     const textcompare::CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<AlignPair>* out)
{
    if (*canceled) return;
    while (a0 < a1 && b0 < b1
           && segsA.at(a0).normalized == segsB.at(b0).normalized) {
        out->append({a0, b0});
        ++a0;
        ++b0;
    }
    QVector<AlignPair> suffix;
    while (a0 < a1 && b0 < b1
           && segsA.at(a1 - 1).normalized == segsB.at(b1 - 1).normalized) {
        suffix.append({a1 - 1, b1 - 1});
        --a1;
        --b1;
    }
    const auto flushSuffix = [&]() {
        for (int i = suffix.size() - 1; i >= 0; --i) {
            out->append(suffix.at(i));
        }
    };
    if (a0 >= a1 || b0 >= b1) {
        flushSuffix();
        return;
    }
    if (shouldCancel && shouldCancel()) {
        *canceled = true;
        return;
    }

    // Count occurrences of normalized lines in both slices
    QHash<QByteArray, int> posA;
    posA.reserve(a1 - a0);
    for (int i = a0; i < a1; ++i) {
        const QByteArray& key = segsA.at(i).normalized;
        auto it = posA.find(key);
        if (it == posA.end()) {
            posA.insert(key, i);
        } else {
            it.value() = -1; // non-unique in A
        }
    }

    QHash<QByteArray, int> posB;
    posB.reserve(b1 - b0);
    for (int j = b0; j < b1; ++j) {
        const QByteArray& key = segsB.at(j).normalized;
        if (!posA.contains(key)) continue;
        auto it = posB.find(key);
        if (it == posB.end()) {
            posB.insert(key, j);
        } else {
            it.value() = -1; // non-unique in B
        }
    }

    // Collect unique pairs in ascending A order
    QVector<AlignPair> uniques;
    for (int i = a0; i < a1; ++i) {
        const QByteArray& key = segsA.at(i).normalized;
        if (posA.value(key, -1) != i) continue;
        const int j = posB.value(key, -1);
        if (j >= b0) {
            uniques.append({i, j});
        }
    }

    if (uniques.isEmpty()) {
        myersMatches(segsA, a0, a1, segsB, b0, b1, maxSteps, shouldCancel, canceled, out);
        if (*canceled) return;
        flushSuffix();
        return;
    }

    // O(K log K) Longest Increasing Subsequence on uniques[idx].b
    QVector<int> tails;
    QVector<int> prev(uniques.size(), -1);
    tails.reserve(uniques.size());
    for (int idx = 0; idx < uniques.size(); ++idx) {
        const int targetB = uniques.at(idx).b;
        int lo = 0;
        int hi = tails.size();
        while (lo < hi) {
            const int mid = lo + (hi - lo) / 2;
            if (uniques.at(tails.at(mid)).b < targetB) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo > 0) prev[idx] = tails.at(lo - 1);
        if (lo == tails.size()) {
            tails.append(idx);
        } else {
            tails[lo] = idx;
        }
    }

    QVector<AlignPair> anchors;
    anchors.reserve(tails.size());
    for (int cur = tails.last(); cur >= 0; cur = prev.at(cur)) {
        anchors.append(uniques.at(cur));
    }
    std::reverse(anchors.begin(), anchors.end());

    int curA = a0;
    int curB = b0;
    for (const AlignPair& anchor : anchors) {
        patienceMatches(segsA, curA, anchor.a, segsB, curB, anchor.b,
                        maxSteps, shouldCancel, canceled, out);
        if (*canceled) return;
        out->append(anchor);
        curA = anchor.a + 1;
        curB = anchor.b + 1;
    }
    patienceMatches(segsA, curA, a1, segsB, curB, b1,
                    maxSteps, shouldCancel, canceled, out);
    if (*canceled) return;
    flushSuffix();
}

QVector<AlignPair> closenessPairs(const QVector<TextSegment>& segsA,
                                  int ga0,
                                  int ga1,
                                  const QVector<TextSegment>& segsB,
                                  int gb0,
                                  int gb1)
{
    const int lenA = ga1 - ga0;
    const int lenB = gb1 - gb0;
    QVector<AlignPair> pairs;
    if (lenA <= 0 || lenB <= 0
        || static_cast<qint64>(lenA) * static_cast<qint64>(lenB) > 4096) {
        return pairs;
    }
    constexpr double kThreshold = 0.45;
    const int cols = lenB + 1;
    QVector<double> dp((lenA + 1) * cols, 0.0);
    QVector<quint8> choice((lenA + 1) * cols, 0); // 1=pair, 2=skipA, 3=skipB
    for (int i = lenA - 1; i >= 0; --i) {
        for (int j = lenB - 1; j >= 0; --j) {
            const int idx = i * cols + j;
            const double skipA = dp.at((i + 1) * cols + j);
            const double skipB = dp.at(i * cols + j + 1);
            double best = skipA;
            quint8 pick = 2;
            if (skipB > best) {
                best = skipB;
                pick = 3;
            }
            const double sim = lineSimilarity(segsA.at(ga0 + i).normalized,
                                              segsB.at(gb0 + j).normalized);
            if (sim >= kThreshold) {
                const double take = sim + dp.at((i + 1) * cols + j + 1);
                if (take > best) {
                    best = take;
                    pick = 1;
                }
            }
            dp[idx] = best;
            choice[idx] = pick;
        }
    }
    int i = 0;
    int j = 0;
    while (i < lenA && j < lenB) {
        const quint8 pick = choice.at(i * cols + j);
        if (pick == 1) {
            pairs.append({ga0 + i, gb0 + j});
            ++i;
            ++j;
        } else if (pick == 2) {
            ++i;
        } else {
            ++j;
        }
    }
    return pairs;
}

void annotateMovedBlocks(QVector<textcompare::TextDifference>* differences)
{
    if (!differences || differences->size() < 2) {
        return;
    }
    struct Run {
        int startIdx;
        int count;
        QString signature;
        quint64 firstLine;
        bool matched = false;
    };
    auto collectRuns = [&](textcompare::DifferenceKind kind) {
        QVector<Run> runs;
        int i = 0;
        const int n = differences->size();
        while (i < n) {
            if (differences->at(i).kind != kind) {
                ++i;
                continue;
            }
            const int start = i;
            QStringList sigLines;
            quint64 prevLine = (kind == textcompare::LeftOnly) ? differences->at(i).lineA
                                                               : differences->at(i).lineB;
            const quint64 firstLine = prevLine;
            while (i < n && differences->at(i).kind == kind) {
                const auto& d = differences->at(i);
                const quint64 curLine = (kind == textcompare::LeftOnly) ? d.lineA : d.lineB;
                if (i > start && curLine != prevLine + 1) {
                    break;
                }
                prevLine = curLine;
                const QString t = ((kind == textcompare::LeftOnly) ? d.textA : d.textB).trimmed();
                if (!t.isEmpty()) sigLines.append(t);
                ++i;
            }
            const int count = i - start;
            const QString sig = sigLines.join(QLatin1Char('\n'));
            if (!sig.isEmpty() && (sigLines.size() >= 2 || sig.size() >= 6)) {
                runs.append({start, count, sig, firstLine, false});
            }
        }
        return runs;
    };
    QVector<Run> leftRuns = collectRuns(textcompare::LeftOnly);
    QVector<Run> rightRuns = collectRuns(textcompare::RightOnly);
    QHash<QString, QVector<int>> rightBySig;
    for (int r = 0; r < rightRuns.size(); ++r) {
        rightBySig[rightRuns.at(r).signature].append(r);
    }
    for (Run& lr : leftRuns) {
        auto it = rightBySig.find(lr.signature);
        if (it == rightBySig.end()) continue;
        for (int rIdx : it.value()) {
            if (rightRuns[rIdx].matched) continue;
            lr.matched = true;
            rightRuns[rIdx].matched = true;
            for (int k = 0; k < lr.count; ++k) {
                (*differences)[lr.startIdx + k].moved = true;
                (*differences)[lr.startIdx + k].movedPairLine = rightRuns[rIdx].firstLine;
            }
            for (int k = 0; k < rightRuns[rIdx].count; ++k) {
                (*differences)[rightRuns[rIdx].startIdx + k].moved = true;
                (*differences)[rightRuns[rIdx].startIdx + k].movedPairLine = lr.firstLine;
            }
            break;
        }
    }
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
      offsetB(0),
      minor(false),
      moved(false),
      movedPairLine(0)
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
      ignoreLeadWs(false),
      ignoreInnerWs(false),
      ignoreTrailWs(false),
      ignoreCase(false),
      compareEol(false),
      ignoreComments(false),
      orphansImportant(true),
      hideMinor(true),
      detectMovedBlocks(true),
      structuredFormat(StructuredFormat::None),
      alignMode(AlignMode::Standard),
      skewTolerance(2000),
      useCloseness(true),
      neverAlignDiffs(false),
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
      differencesFound(0),
      minorFound(0)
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

QString alignModeKey(AlignMode mode)
{
    switch (mode) {
    case AlignMode::Standard:
        return QStringLiteral("standard");
    case AlignMode::Myers:
        return QStringLiteral("myers");
    case AlignMode::Patience:
        return QStringLiteral("patience");
    case AlignMode::Unaligned:
        return QStringLiteral("unaligned");
    }
    return QStringLiteral("standard");
}

AlignMode parseAlignMode(const QString& key, bool* ok)
{
    const QString lowered = key.trimmed().toLower();
    if (ok) *ok = true;
    if (lowered.isEmpty() || lowered == QLatin1String("standard")
        || lowered == QLatin1String("smart")) {
        return AlignMode::Standard;
    }
    if (lowered == QLatin1String("myers") || lowered == QLatin1String("quick")) {
        return AlignMode::Myers;
    }
    if (lowered == QLatin1String("patience")) {
        return AlignMode::Patience;
    }
    if (lowered == QLatin1String("unaligned") || lowered == QLatin1String("none")) {
        return AlignMode::Unaligned;
    }
    if (ok) *ok = false;
    return AlignMode::Standard;
}

QString alignModeLabel(AlignMode mode)
{
    switch (mode) {
    case AlignMode::Standard:
        return text("标准对齐");
    case AlignMode::Myers:
        return text("Myers O(ND)");
    case AlignMode::Patience:
        return text("Patience Diff");
    case AlignMode::Unaligned:
        return text("不对齐");
    }
    return text("标准对齐");
}

QString structuredFormatKey(StructuredFormat format)
{
    switch (format) {
    case StructuredFormat::None:
        return QStringLiteral("none");
    case StructuredFormat::Auto:
        return QStringLiteral("auto");
    case StructuredFormat::Json:
        return QStringLiteral("json");
    case StructuredFormat::Xml:
        return QStringLiteral("xml");
    case StructuredFormat::Ini:
        return QStringLiteral("ini");
    }
    return QStringLiteral("none");
}

StructuredFormat parseStructuredFormat(const QString& key, bool* ok)
{
    const QString lowered = key.trimmed().toLower();
    if (ok) *ok = true;
    if (lowered.isEmpty() || lowered == QLatin1String("none") || lowered == QLatin1String("off")) {
        return StructuredFormat::None;
    }
    if (lowered == QLatin1String("auto")) return StructuredFormat::Auto;
    if (lowered == QLatin1String("json")) return StructuredFormat::Json;
    if (lowered == QLatin1String("xml")) return StructuredFormat::Xml;
    if (lowered == QLatin1String("ini")) return StructuredFormat::Ini;
    if (ok) *ok = false;
    return StructuredFormat::None;
}

QString structuredFormatLabel(StructuredFormat format)
{
    switch (format) {
    case StructuredFormat::None:
        return text("关闭");
    case StructuredFormat::Auto:
        return text("自动 (JSON/XML/INI)");
    case StructuredFormat::Json:
        return text("JSON 规范化");
    case StructuredFormat::Xml:
        return text("XML 规范化");
    case StructuredFormat::Ini:
        return text("INI 规范化");
    }
    return text("关闭");
}

StructuredFormat detectStructuredFormat(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("json") || ext == QLatin1String("jsonc")) {
        return StructuredFormat::Json;
    }
    if (ext == QLatin1String("xml") || ext == QLatin1String("xhtml")
        || ext == QLatin1String("svg") || ext == QLatin1String("xaml")
        || ext == QLatin1String("csproj") || ext == QLatin1String("vcxproj")
        || ext == QLatin1String("plist") || ext == QLatin1String("config")) {
        return StructuredFormat::Xml;
    }
    if (ext == QLatin1String("ini") || ext == QLatin1String("cfg")
        || ext == QLatin1String("conf") || ext == QLatin1String("inf")
        || ext == QLatin1String("desktop")) {
        return StructuredFormat::Ini;
    }
    return StructuredFormat::None;
}

namespace {

constexpr int kMaxStructuredInputChars = 16 * 1024 * 1024;
constexpr int kMaxStructuredOutputChars = 32 * 1024 * 1024;
constexpr int kMaxStructuredDepth = 128;

QString jsonEscapeString(const QString& s)
{
    QString out;
    out.reserve(s.size() + 2);
    out.append(QLatin1Char('"'));
    for (const QChar ch : s) {
        switch (ch.unicode()) {
        case '"': out.append(QLatin1String("\\\"")); break;
        case '\\': out.append(QLatin1String("\\\\")); break;
        case '\b': out.append(QLatin1String("\\b")); break;
        case '\f': out.append(QLatin1String("\\f")); break;
        case '\n': out.append(QLatin1String("\\n")); break;
        case '\r': out.append(QLatin1String("\\r")); break;
        case '\t': out.append(QLatin1String("\\t")); break;
        default:
            if (ch.unicode() < 0x20) {
                out.append(QStringLiteral("\\u%1").arg(ch.unicode(), 4, 16, QLatin1Char('0')));
            } else {
                out.append(ch);
            }
            break;
        }
    }
    out.append(QLatin1Char('"'));
    return out;
}

bool formatJsonValue(const QJsonValue& val, int indent, int depth, QString* out, QString* warningOut)
{
    if (depth > kMaxStructuredDepth) {
        if (warningOut) *warningOut = text("JSON 嵌套层级过深，已回退为原始文本");
        return false;
    }
    if (out->size() > kMaxStructuredOutputChars) {
        if (warningOut) *warningOut = text("JSON 展开体积超过上限，已回退为原始文本");
        return false;
    }
    if (val.isObject()) {
        const QJsonObject obj = val.toObject();
        if (obj.isEmpty()) {
            out->append(QLatin1String("{}"));
            return true;
        }
        QStringList keys = obj.keys();
        std::sort(keys.begin(), keys.end());
        out->append(QLatin1String("{\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < keys.size(); ++i) {
            out->append(childPad);
            out->append(jsonEscapeString(keys.at(i)));
            out->append(QLatin1String(": "));
            if (!formatJsonValue(obj.value(keys.at(i)), indent + 2, depth + 1, out, warningOut)) {
                return false;
            }
            if (i + 1 < keys.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char('}'));
        return true;
    }
    if (val.isArray()) {
        const QJsonArray arr = val.toArray();
        if (arr.isEmpty()) {
            out->append(QLatin1String("[]"));
            return true;
        }
        out->append(QLatin1String("[\n"));
        const QString childPad(indent + 2, QLatin1Char(' '));
        for (int i = 0; i < arr.size(); ++i) {
            out->append(childPad);
            if (!formatJsonValue(arr.at(i), indent + 2, depth + 1, out, warningOut)) {
                return false;
            }
            if (i + 1 < arr.size()) out->append(QLatin1Char(','));
            out->append(QLatin1Char('\n'));
        }
        out->append(QString(indent, QLatin1Char(' ')));
        out->append(QLatin1Char(']'));
        return true;
    }
    if (val.isString()) {
        out->append(jsonEscapeString(val.toString()));
    } else if (val.isBool()) {
        out->append(val.toBool() ? QLatin1String("true") : QLatin1String("false"));
    } else if (val.isNull() || val.isUndefined()) {
        out->append(QLatin1String("null"));
    } else if (val.isDouble()) {
        const double d = val.toDouble();
        const qint64 iv = static_cast<qint64>(d);
        if (static_cast<double>(iv) == d && d > -9007199254740992.0 && d < 9007199254740992.0) {
            out->append(QString::number(iv));
        } else {
            out->append(QString::number(d, 'g', 15));
        }
    }
    return true;
}

bool canonicalizeJson(const QString& input, QString* formattedOut, QString* warningOut)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(input.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || doc.isNull()) {
        if (warningOut) {
            *warningOut = text("JSON 解析失败（偏移 %1），已回退为原始文本").arg(parseError.offset);
        }
        return false;
    }
    QString out;
    out.reserve(input.size() + 256);
    const QJsonValue root = doc.isObject() ? QJsonValue(doc.object())
                                           : QJsonValue(doc.array());
    if (!formatJsonValue(root, 0, 0, &out, warningOut)) return false;
    out.append(QLatin1Char('\n'));
    *formattedOut = out;
    return true;
}

bool canonicalizeXml(const QString& input, QString* formattedOut, QString* warningOut)
{
    QXmlStreamReader reader(input);
    QString out;
    out.reserve(input.size() + 256);
    QXmlStreamWriter writer(&out);
    writer.setAutoFormatting(true);
    writer.setAutoFormattingIndent(2);

    int depth = 0;
    while (!reader.atEnd()) {
        const QXmlStreamReader::TokenType token = reader.readNext();
        if (out.size() > kMaxStructuredOutputChars) {
            if (warningOut) *warningOut = text("XML 展开体积超过上限，已回退为原始文本");
            return false;
        }
        switch (token) {
        case QXmlStreamReader::StartDocument:
            if (!reader.documentVersion().isEmpty()) {
                writer.writeStartDocument(reader.documentVersion().toString(),
                                          reader.isStandaloneDocument());
            }
            break;
        case QXmlStreamReader::EndDocument:
            writer.writeEndDocument();
            break;
        case QXmlStreamReader::StartElement: {
            ++depth;
            if (depth > kMaxStructuredDepth) {
                if (warningOut) *warningOut = text("XML 嵌套层级过深，已回退为原始文本");
                return false;
            }
            writer.writeStartElement(reader.qualifiedName().toString());
            const QXmlStreamNamespaceDeclarations ns = reader.namespaceDeclarations();
            QVector<QPair<QString, QString>> sortedNs;
            sortedNs.reserve(ns.size());
            for (const QXmlStreamNamespaceDeclaration& decl : ns) {
                sortedNs.append({decl.prefix().toString(), decl.namespaceUri().toString()});
            }
            std::sort(sortedNs.begin(), sortedNs.end());
            for (const auto& pair : sortedNs) {
                if (pair.first.isEmpty()) {
                    writer.writeDefaultNamespace(pair.second);
                } else {
                    writer.writeNamespace(pair.second, pair.first);
                }
            }
            const QXmlStreamAttributes attrs = reader.attributes();
            QVector<QPair<QString, QString>> sortedAttrs;
            sortedAttrs.reserve(attrs.size());
            for (const QXmlStreamAttribute& attr : attrs) {
                sortedAttrs.append({attr.qualifiedName().toString(), attr.value().toString()});
            }
            std::sort(sortedAttrs.begin(), sortedAttrs.end());
            for (const auto& pair : sortedAttrs) {
                writer.writeAttribute(pair.first, pair.second);
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            if (depth > 0) --depth;
            writer.writeEndElement();
            break;
        case QXmlStreamReader::Characters:
            if (reader.isCDATA()) {
                writer.writeCDATA(reader.text().toString());
            } else if (!reader.isWhitespace()) {
                writer.writeCharacters(reader.text().toString().trimmed());
            }
            break;
        case QXmlStreamReader::Comment:
            writer.writeComment(reader.text().toString().trimmed());
            break;
        case QXmlStreamReader::ProcessingInstruction:
            writer.writeProcessingInstruction(reader.processingInstructionTarget().toString(),
                                              reader.processingInstructionData().toString());
            break;
        case QXmlStreamReader::DTD:
            writer.writeDTD(reader.text().toString());
            break;
        default:
            break;
        }
    }
    if (reader.hasError()) {
        if (warningOut) {
            *warningOut = text("XML 解析失败（第 %1 行第 %2 列），已回退为原始文本")
                              .arg(reader.lineNumber())
                              .arg(reader.columnNumber());
        }
        return false;
    }
    if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
    *formattedOut = out;
    return true;
}

bool canonicalizeIni(const QString& input, QString* formattedOut, QString* warningOut)
{
    Q_UNUSED(warningOut);
    struct IniSection {
        QString name;
        QVector<QPair<QString, QString>> entries;
    };
    QVector<IniSection> sections;
    QHash<QString, int> sectionIndex;
    auto ensureSection = [&](const QString& name) -> int {
        const QString key = name.toLower();
        auto it = sectionIndex.constFind(key);
        if (it != sectionIndex.constEnd()) return it.value();
        const int idx = sections.size();
        sections.append(IniSection{name, {}});
        sectionIndex.insert(key, idx);
        return idx;
    };
    int currentIdx = ensureSection(QString());
    const QStringList lines = input.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char(';')) || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']')) && trimmed.size() >= 2) {
            const QString secName = trimmed.mid(1, trimmed.size() - 2).trimmed();
            currentIdx = ensureSection(secName);
            continue;
        }
        const int eqPos = trimmed.indexOf(QLatin1Char('='));
        if (eqPos > 0) {
            const QString k = trimmed.left(eqPos).trimmed();
            const QString v = trimmed.mid(eqPos + 1).trimmed();
            sections[currentIdx].entries.append({k, v});
        } else {
            sections[currentIdx].entries.append({trimmed, QString()});
        }
    }
    std::stable_sort(sections.begin(), sections.end(), [](const IniSection& a, const IniSection& b) {
        if (a.name.isEmpty() != b.name.isEmpty()) return a.name.isEmpty();
        const int cmp = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        return cmp != 0 ? (cmp < 0) : (a.name < b.name);
    });
    QString out;
    out.reserve(input.size() + 64);
    bool firstBlock = true;
    for (IniSection& sec : sections) {
        if (sec.name.isEmpty() && sec.entries.isEmpty()) continue;
        std::stable_sort(sec.entries.begin(), sec.entries.end(),
                         [](const QPair<QString, QString>& a, const QPair<QString, QString>& b) {
                             const int cmp = QString::compare(a.first, b.first, Qt::CaseInsensitive);
                             return cmp != 0 ? (cmp < 0) : (a.first < b.first);
                         });
        if (!firstBlock) out.append(QLatin1Char('\n'));
        firstBlock = false;
        if (!sec.name.isEmpty()) {
            out.append(QLatin1Char('['));
            out.append(sec.name);
            out.append(QLatin1String("]\n"));
        }
        for (const auto& entry : sec.entries) {
            if (entry.second.isEmpty() && !entry.first.contains(QLatin1Char('='))) {
                out.append(entry.first);
                out.append(QLatin1Char('\n'));
            } else {
                out.append(entry.first);
                out.append(QLatin1String(" = "));
                out.append(entry.second);
                out.append(QLatin1Char('\n'));
            }
        }
    }
    *formattedOut = out;
    return true;
}

} // namespace

bool preprocessStructuredText(const QString& input,
                              StructuredFormat format,
                              QString* formattedOut,
                              QString* warningOut)
{
    if (!formattedOut) return false;
    if (format == StructuredFormat::None || format == StructuredFormat::Auto) {
        *formattedOut = input;
        return true;
    }
    if (input.size() > kMaxStructuredInputChars) {
        if (warningOut) *warningOut = text("文件超过 16 MiB，已回退为原始文本比较");
        return false;
    }
    switch (format) {
    case StructuredFormat::Json:
        return canonicalizeJson(input, formattedOut, warningOut);
    case StructuredFormat::Xml:
        return canonicalizeXml(input, formattedOut, warningOut);
    case StructuredFormat::Ini:
        return canonicalizeIni(input, formattedOut, warningOut);
    default:
        *formattedOut = input;
        return true;
    }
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
        || options.skewTolerance < 1 || options.skewTolerance > 100000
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
                                      quint64 insertionLineB,
                                      bool minor = false) {
        if (!minor) {
            if (kind == LeftOnly && segmentA && isMinorOrphan(*segmentA, options)) {
                minor = true;
            } else if (kind == RightOnly && segmentB && isMinorOrphan(*segmentB, options)) {
                minor = true;
            }
        }
        if (minor && options.hideMinor) {
            return;
        }
        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            return;
        }
        ++result.progress.differencesFound;
        if (minor) {
            ++result.progress.minorFound;
        }
        if (static_cast<quint64>(result.differences.size()) < options.maxDifferences
            && result.differences.size() < (std::numeric_limits<int>::max)()) {
            TextDifference difference;
            difference.kind = kind;
            difference.insertionLineA = insertionLineA;
            difference.insertionLineB = insertionLineB;
            difference.minor = minor;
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

    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        updateProgress();
        return result;
    }

    // Mode 1: Unaligned (strict 1-to-1 streaming, O(1) memory even for 100+ GB files)
    if (options.alignMode == AlignMode::Unaligned) {
        while (true) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                updateProgress();
                return result;
            }
            TextSegment segA;
            TextSegment segB;
            const bool hasA = readerA.read(&segA);
            const bool hasB = readerB.read(&segB);
            if (readerA.failed() || readerB.failed()) {
                result.error = readerA.failed() ? readerA.error() : readerB.error();
                updateProgress();
                return result;
            }
            updateProgress();
            if (!hasA && !hasB) break;
            if (hasA && hasB) {
                if (segA.normalized != segB.normalized) {
                    if (options.neverAlignDiffs) {
                        appendDifference(LeftOnly, &segA, 0, 0, segB.lineNumber);
                        appendDifference(RightOnly, 0, &segB, 0, 0);
                    } else {
                        appendDifference(Modified, &segA, &segB, 0, 0);
                    }
                } else if (!options.hideMinor && rawSegmentsDiffer(segA, segB, options)) {
                    appendDifference(Modified, &segA, &segB, 0, 0, true);
                }
            } else if (hasA) {
                appendDifference(LeftOnly, &segA, 0, 0, 0);
            } else {
                appendDifference(RightOnly, 0, &segB, 0, 0);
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

    QVector<TextSegment> left;
    QVector<TextSegment> right;
    bool useWholeFileAlign = (sizeA + sizeB <= kMaxAlignBytes);

    // Mode 2: Bounded whole-file alignment (Standard / Myers O(ND) / Patience Diff)
    if (useWholeFileAlign) {
        bool overflowed = false;
        int readTick = 0;
        while (true) {
            if ((++readTick & 1023) == 0 && shouldCancel && shouldCancel()) {
                result.canceled = true;
                updateProgress();
                return result;
            }
            TextSegment segA;
            const bool hasA = readerA.read(&segA);
            if (readerA.failed()) {
                result.error = readerA.error();
                updateProgress();
                return result;
            }
            if (!hasA) break;
            left.append(segA);
            if (left.size() > kMaxAlignSegments) {
                overflowed = true;
                break;
            }
        }
        if (!overflowed) {
            while (true) {
                if ((++readTick & 1023) == 0 && shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    updateProgress();
                    return result;
                }
                TextSegment segB;
                const bool hasB = readerB.read(&segB);
                if (readerB.failed()) {
                    result.error = readerB.error();
                    updateProgress();
                    return result;
                }
                if (!hasB) break;
                right.append(segB);
                if (right.size() > kMaxAlignSegments) {
                    overflowed = true;
                    break;
                }
            }
        }
        if (!overflowed) {
            updateProgress();
            const int maxSteps = qBound(64, options.skewTolerance * 2, 16384);
            bool canceled = false;
            QVector<AlignPair> matches;
            if (options.alignMode == AlignMode::Patience) {
                patienceMatches(left, 0, left.size(), right, 0, right.size(),
                                maxSteps, shouldCancel, &canceled, &matches);
            } else {
                myersMatches(left, 0, left.size(), right, 0, right.size(),
                             maxSteps, shouldCancel, &canceled, &matches);
            }
            if (canceled) {
                result.canceled = true;
                updateProgress();
                return result;
            }

            const auto emitPlainGap = [&](int ga0, int ga1, int gb0, int gb1,
                                          quint64 nextLineA, quint64 nextLineB) {
                if (options.neverAlignDiffs) {
                    const quint64 gapStartB = gb0 < right.size()
                        ? right.at(gb0).lineNumber : nextLineB;
                    for (int i = ga0; i < ga1; ++i) {
                        appendDifference(LeftOnly, &left.at(i), 0, 0, gapStartB);
                    }
                    for (int j = gb0; j < gb1; ++j) {
                        appendDifference(RightOnly, 0, &right.at(j), nextLineA, 0);
                    }
                    return;
                }
                const int lenA = ga1 - ga0;
                const int lenB = gb1 - gb0;
                const int paired = qMin(lenA, lenB);
                for (int k = 0; k < paired; ++k) {
                    appendDifference(Modified, &left.at(ga0 + k), &right.at(gb0 + k), 0, 0);
                }
                for (int k = paired; k < lenA; ++k) {
                    appendDifference(LeftOnly, &left.at(ga0 + k), 0, 0, nextLineB);
                }
                for (int k = paired; k < lenB; ++k) {
                    appendDifference(RightOnly, 0, &right.at(gb0 + k), nextLineA, 0);
                }
            };

            const auto emitGap = [&](int ga0, int ga1, int gb0, int gb1) {
                if (ga0 >= ga1 && gb0 >= gb1) return;
                const quint64 nextLineA = ga1 < left.size() ? left.at(ga1).lineNumber : 0;
                const quint64 nextLineB = gb1 < right.size() ? right.at(gb1).lineNumber : 0;
                const int lenA = ga1 - ga0;
                const int lenB = gb1 - gb0;
                if (!options.neverAlignDiffs
                    && options.alignMode == AlignMode::Standard
                    && options.useCloseness
                    && lenA > 0 && lenB > 0
                    && (lenA > 1 || lenB > 1)
                    && static_cast<qint64>(lenA) * static_cast<qint64>(lenB) <= 4096) {
                    const QVector<AlignPair> close = closenessPairs(
                        left, ga0, ga1, right, gb0, gb1);
                    if (!close.isEmpty()) {
                        int subA = ga0;
                        int subB = gb0;
                        for (const AlignPair& pair : close) {
                            const quint64 subNextA = left.at(pair.a).lineNumber;
                            const quint64 subNextB = right.at(pair.b).lineNumber;
                            emitPlainGap(subA, pair.a, subB, pair.b, subNextA, subNextB);
                            appendDifference(Modified, &left.at(pair.a), &right.at(pair.b), 0, 0);
                            subA = pair.a + 1;
                            subB = pair.b + 1;
                        }
                        emitPlainGap(subA, ga1, subB, gb1, nextLineA, nextLineB);
                        return;
                    }
                }
                emitPlainGap(ga0, ga1, gb0, gb1, nextLineA, nextLineB);
            };

            int curA = 0;
            int curB = 0;
            for (const AlignPair& m : matches) {
                emitGap(curA, m.a, curB, m.b);
                if (!options.hideMinor
                    && rawSegmentsDiffer(left.at(m.a), right.at(m.b), options)) {
                    appendDifference(Modified, &left.at(m.a), &right.at(m.b), 0, 0, true);
                }
                if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
                    updateProgress();
                    result.equal = false;
                    result.ok = true;
                    return result;
                }
                curA = m.a + 1;
                curB = m.b + 1;
            }
            emitGap(curA, left.size(), curB, right.size());
            if (options.detectMovedBlocks) {
                annotateMovedBlocks(&result.differences);
            }
            updateProgress();
            result.equal = result.progress.differencesFound == 0;
            result.ok = true;
            return result;
        }
    }

    // Mode 3: Bounded streaming lookahead fallback (> 64 MiB or > 500k lines)
    std::deque<TextSegment> qLeft;
    std::deque<TextSegment> qRight;
    for (int i = 0; i < left.size(); ++i) qLeft.push_back(std::move(left[i]));
    for (int i = 0; i < right.size(); ++i) qRight.push_back(std::move(right[i]));
    left.clear();
    right.clear();
    const int bufferSize = options.lookaheadLines + 1;
    while (true) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        fillBuffer(&qLeft, &readerA, bufferSize);
        fillBuffer(&qRight, &readerB, bufferSize);
        if (readerA.failed() || readerB.failed()) {
            result.error = readerA.failed() ? readerA.error() : readerB.error();
            updateProgress();
            return result;
        }
        updateProgress();

        if (qLeft.empty() && qRight.empty()) {
            break;
        }
        if (qLeft.empty()) {
            appendDifference(RightOnly, 0, &qRight.front(), 0, 0);
            qRight.pop_front();
        } else if (qRight.empty()) {
            appendDifference(LeftOnly, &qLeft.front(), 0, 0, 0);
            qLeft.pop_front();
        } else if (qLeft.front().normalized == qRight.front().normalized) {
            if (!options.hideMinor && rawSegmentsDiffer(qLeft.front(), qRight.front(), options)) {
                appendDifference(Modified, &qLeft.front(), &qRight.front(), 0, 0, true);
            }
            qLeft.pop_front();
            qRight.pop_front();
        } else {
            int leftIndex = -1;
            int rightIndex = -1;
            if (findResync(qLeft, qRight, &leftIndex, &rightIndex)) {
                if (options.neverAlignDiffs) {
                    const quint64 gapStartB = qRight.front().lineNumber;
                    for (int i = 0; i < leftIndex; ++i) {
                        appendDifference(LeftOnly, &qLeft[i], 0, 0, gapStartB);
                    }
                    for (int i = 0; i < rightIndex; ++i) {
                        appendDifference(RightOnly, 0, &qRight[i],
                                         qLeft[leftIndex].lineNumber, 0);
                    }
                } else {
                    const int paired = qMin(leftIndex, rightIndex);
                    for (int i = 0; i < paired; ++i) {
                        appendDifference(Modified, &qLeft[i], &qRight[i], 0, 0);
                    }
                    for (int i = paired; i < leftIndex; ++i) {
                        appendDifference(LeftOnly, &qLeft[i], 0, 0,
                                         qRight[rightIndex].lineNumber);
                    }
                    for (int i = paired; i < rightIndex; ++i) {
                        appendDifference(RightOnly, 0, &qRight[i],
                                         qLeft[leftIndex].lineNumber, 0);
                    }
                }
                qLeft.erase(qLeft.begin(), qLeft.begin() + leftIndex);
                qRight.erase(qRight.begin(), qRight.begin() + rightIndex);
            } else {
                if (options.neverAlignDiffs) {
                    appendDifference(LeftOnly, &qLeft.front(), 0, 0, qRight.front().lineNumber);
                    appendDifference(RightOnly, 0, &qRight.front(), 0, 0);
                } else {
                    appendDifference(Modified, &qLeft.front(), &qRight.front(), 0, 0);
                }
                qLeft.pop_front();
                qRight.pop_front();
            }
        }

        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            updateProgress();
            result.equal = false;
            result.ok = true;
            return result;
        }
    }

    if (options.detectMovedBlocks) {
        annotateMovedBlocks(&result.differences);
    }

    updateProgress();
    result.equal = result.progress.differencesFound == 0;
    result.ok = true;
    return result;
}

bool isDocumentTextPath(const QString& path)
{
    const QString lower = path.toLower();
    return lower.endsWith(QLatin1String(".docx")) || lower.endsWith(QLatin1String(".pdf"));
}

namespace {

constexpr qint64 kMaxDocFileBytes = 32ll * 1024ll * 1024ll;

bool extractDocxText(const QString& path, QString* textOut, QString* error)
{
    QZipReader zip(path, QIODevice::ReadOnly);
    if (!zip.exists() || zip.status() != QZipReader::NoError) {
        if (error) *error = text("无法打开 DOCX 文档（不是有效的 ZIP/OOXML 包）：") + path;
        return false;
    }
    const QByteArray xmlBytes = zip.fileData(QStringLiteral("word/document.xml"));
    if (xmlBytes.isEmpty()) {
        if (error) *error = text("DOCX 文档缺少 word/document.xml 正文内容：");
        return false;
    }
    if (xmlBytes.size() > kMaxDocFileBytes) {
        if (error) *error = text("DOCX 正文 XML 超过 32 MiB 安全上限。");
        return false;
    }
    QXmlStreamReader xml(xmlBytes);
    QString out;
    out.reserve(xmlBytes.size() / 3);
    bool inParagraph = false;
    bool paraHasText = false;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QStringView name = xml.name();
            if (name == u"p") {
                inParagraph = true;
                paraHasText = false;
            } else if (name == u"t") {
                const QString chunk = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                out.append(chunk);
                if (!chunk.isEmpty()) paraHasText = true;
            } else if (name == u"tab") {
                out.append(QLatin1Char('\t'));
                paraHasText = true;
            } else if (name == u"br" || name == u"cr") {
                out.append(QLatin1Char('\n'));
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (xml.name() == u"p" && inParagraph) {
                if (paraHasText || !out.endsWith(QLatin1Char('\n'))) {
                    out.append(QLatin1Char('\n'));
                }
                inParagraph = false;
            }
        }
    }
    if (xml.hasError()) {
        if (error) *error = text("解析 DOCX 正文 XML 失败：") + xml.errorString();
        return false;
    }
    *textOut = out;
    return true;
}

QByteArray inflatePdfStream(const QByteArray& compressed)
{
    z_stream strm;
    std::memset(&strm, 0, sizeof(strm));
    if (inflateInit(&strm) != Z_OK) {
        return QByteArray();
    }
    strm.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(compressed.constData()));
    strm.avail_in = static_cast<uInt>(compressed.size());
    QByteArray out;
    QByteArray chunk(65536, Qt::Uninitialized);
    int ret = Z_OK;
    while (ret == Z_OK) {
        strm.next_out = reinterpret_cast<Bytef*>(chunk.data());
        strm.avail_out = static_cast<uInt>(chunk.size());
        ret = inflate(&strm, Z_NO_FLUSH);
        const int produced = chunk.size() - static_cast<int>(strm.avail_out);
        if (produced > 0) {
            if (out.size() + produced > kMaxDocFileBytes) {
                inflateEnd(&strm);
                return QByteArray();
            }
            out.append(chunk.constData(), produced);
        }
        if (ret == Z_STREAM_END) break;
        if (ret != Z_OK) {
            inflateEnd(&strm);
            return QByteArray();
        }
    }
    inflateEnd(&strm);
    return out;
}

QString decodePdfStringBytes(const QByteArray& raw)
{
    if (raw.size() >= 2
        && static_cast<unsigned char>(raw.at(0)) == 0xFE
        && static_cast<unsigned char>(raw.at(1)) == 0xFF) {
        QString out;
        for (int i = 2; i + 1 < raw.size(); i += 2) {
            const ushort code = (static_cast<unsigned char>(raw.at(i)) << 8)
                | static_cast<unsigned char>(raw.at(i + 1));
            out.append(QChar(code));
        }
        return out;
    }
    return QString::fromLatin1(raw);
}

void extractPdfTextOps(const QByteArray& content, QString* out)
{
    const int n = content.size();
    int i = 0;
    bool inText = false;
    QString currentLine;
    auto flushLine = [&]() {
        if (!currentLine.isEmpty()) {
            out->append(currentLine);
            out->append(QLatin1Char('\n'));
            currentLine.clear();
        }
    };
    while (i < n) {
        const char ch = content.at(i);
        if (!inText) {
            if (ch == 'B' && i + 1 < n && content.at(i + 1) == 'T'
                && (i == 0 || std::isspace(static_cast<unsigned char>(content.at(i - 1))))
                && (i + 2 >= n || std::isspace(static_cast<unsigned char>(content.at(i + 2))))) {
                inText = true;
                i += 2;
                continue;
            }
            ++i;
            continue;
        }
        if (ch == 'E' && i + 1 < n && content.at(i + 1) == 'T'
            && (i == 0 || std::isspace(static_cast<unsigned char>(content.at(i - 1))))
            && (i + 2 >= n || std::isspace(static_cast<unsigned char>(content.at(i + 2))))) {
            flushLine();
            inText = false;
            i += 2;
            continue;
        }
        if (ch == '(') {
            ++i;
            QByteArray raw;
            int depth = 1;
            while (i < n && depth > 0) {
                const char c = content.at(i++);
                if (c == '\\' && i < n) {
                    const char esc = content.at(i++);
                    switch (esc) {
                    case 'n': raw.append('\n'); break;
                    case 'r': raw.append('\r'); break;
                    case 't': raw.append('\t'); break;
                    case 'b': raw.append('\b'); break;
                    case 'f': raw.append('\f'); break;
                    case '(': case ')': case '\\': raw.append(esc); break;
                    default:
                        if (esc >= '0' && esc <= '7') {
                            int val = esc - '0';
                            for (int d = 0; d < 2 && i < n && content.at(i) >= '0' && content.at(i) <= '7'; ++d) {
                                val = val * 8 + (content.at(i++) - '0');
                            }
                            raw.append(static_cast<char>(val & 0xff));
                        } else {
                            raw.append(esc);
                        }
                        break;
                    }
                } else if (c == '(') {
                    ++depth;
                    raw.append(c);
                } else if (c == ')') {
                    --depth;
                    if (depth > 0) raw.append(c);
                } else {
                    raw.append(c);
                }
            }
            currentLine.append(decodePdfStringBytes(raw));
            continue;
        }
        if (ch == '<' && (i + 1 >= n || content.at(i + 1) != '<')) {
            ++i;
            QByteArray hex;
            while (i < n && content.at(i) != '>') {
                if (!std::isspace(static_cast<unsigned char>(content.at(i)))) {
                    hex.append(content.at(i));
                }
                ++i;
            }
            if (i < n) ++i;
            if (hex.size() % 2 == 1) hex.append('0');
            currentLine.append(decodePdfStringBytes(QByteArray::fromHex(hex)));
            continue;
        }
        if (ch == 'T' && i + 1 < n) {
            const char c2 = content.at(i + 1);
            if (c2 == '*' || c2 == 'd' || c2 == 'D') {
                flushLine();
                i += 2;
                continue;
            }
        }
        ++i;
    }
    flushLine();
}

bool extractPdfText(const QString& path, QString* textOut, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 PDF 文件：") + path;
        return false;
    }
    if (file.size() > kMaxDocFileBytes) {
        if (error) *error = text("PDF 文件超过 32 MiB 纯文本提取安全上限。");
        return false;
    }
    const QByteArray bytes = file.readAll();
    if (!bytes.startsWith("%PDF-")) {
        if (error) *error = text("不是有效的 PDF 文件头：") + path;
        return false;
    }
    QString out;
    int pos = 0;
    while (pos < bytes.size()) {
        const int sIdx = bytes.indexOf("stream", pos);
        if (sIdx < 0) break;
        int dataStart = sIdx + 6;
        if (dataStart < bytes.size() && bytes.at(dataStart) == '\r') ++dataStart;
        if (dataStart < bytes.size() && bytes.at(dataStart) == '\n') ++dataStart;
        const int eIdx = bytes.indexOf("endstream", dataStart);
        if (eIdx < 0) break;
        const QByteArray dictHeader = bytes.mid(qMax(0, sIdx - 512), qMin(sIdx, 512));
        QByteArray streamData = bytes.mid(dataStart, eIdx - dataStart);
        while (!streamData.isEmpty() && (streamData.endsWith('\n') || streamData.endsWith('\r'))) {
            streamData.chop(1);
        }
        if (dictHeader.contains("/FlateDecode")) {
            const QByteArray inflated = inflatePdfStream(streamData);
            if (!inflated.isEmpty()) {
                extractPdfTextOps(inflated, &out);
            }
        } else {
            extractPdfTextOps(streamData, &out);
        }
        pos = eIdx + 9;
    }
    if (out.isEmpty()) {
        // Fallback for uncompressed inline BT..ET outside streams
        extractPdfTextOps(bytes, &out);
    }
    *textOut = out;
    return true;
}

} // namespace

bool extractDocumentText(const QString& path, QString* textOut, QString* error)
{
    if (!textOut) {
        if (error) *error = text("文档纯文本输出目标为空。");
        return false;
    }
    textOut->clear();
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = text("文档文件不存在：") + path;
        return false;
    }
    const QString lower = path.toLower();
    if (lower.endsWith(QLatin1String(".docx"))) {
        return extractDocxText(path, textOut, error);
    }
    if (lower.endsWith(QLatin1String(".pdf"))) {
        return extractPdfText(path, textOut, error);
    }
    if (error) *error = text("不支持的文档提取格式：") + path;
    return false;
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
    if (isDocumentTextPath(pathA) || isDocumentTextPath(pathB)) {
        QString docA;
        QString docB;
        QString docErr;
        if (isDocumentTextPath(pathA)) {
            if (!extractDocumentText(pathA, &docA, &docErr)) {
                TextCompareResult res;
                res.error = docErr;
                return res;
            }
        } else {
            QFile f(pathA);
            if (!f.open(QIODevice::ReadOnly)) {
                TextCompareResult res;
                res.error = text("无法读取左侧文件：") + pathA;
                return res;
            }
            docA = textcodec::decodePreview(f.readAll(), true);
        }
        if (isDocumentTextPath(pathB)) {
            if (!extractDocumentText(pathB, &docB, &docErr)) {
                TextCompareResult res;
                res.error = docErr;
                return res;
            }
        } else {
            QFile f(pathB);
            if (!f.open(QIODevice::ReadOnly)) {
                TextCompareResult res;
                res.error = text("无法读取右侧文件：") + pathB;
                return res;
            }
            docB = textcodec::decodePreview(f.readAll(), true);
        }
        return compareTextContents(docA, docB, options, shouldCancel, onProgress);
    }
    if (options.structuredFormat != StructuredFormat::None) {
        StructuredFormat effFormat = options.structuredFormat;
        if (effFormat == StructuredFormat::Auto) {
            effFormat = detectStructuredFormat(pathA);
            if (effFormat == StructuredFormat::None) effFormat = detectStructuredFormat(pathB);
        }
        if (effFormat != StructuredFormat::None) {
            constexpr qint64 kMaxStructuredFileBytes = 16ll * 1024ll * 1024ll;
            if (infoA.size() <= kMaxStructuredFileBytes && infoB.size() <= kMaxStructuredFileBytes) {
                QFile fA(pathA);
                QFile fB(pathB);
                if (fA.open(QIODevice::ReadOnly) && fB.open(QIODevice::ReadOnly)) {
                    const QString rawA = textcodec::decodePreview(fA.readAll(), true);
                    const QString rawB = textcodec::decodePreview(fB.readAll(), true);
                    TextCompareOptions effectiveOpts = options;
                    effectiveOpts.structuredFormat = effFormat;
                    return compareTextContents(rawA, rawB, effectiveOpts, shouldCancel, onProgress);
                }
            } else {
                TextCompareOptions rawOpts = options;
                rawOpts.structuredFormat = StructuredFormat::None;
                TextCompareResult res = compareTextFiles(pathA, pathB, rawOpts, shouldCancel, onProgress);
                res.notice = text("文件超过 16 MiB，已回退为原始文本比较");
                return res;
            }
        }
    }
    QVector<QRegularExpression> ignoreRegexes;
    QString regexError;
    if (!compileIgnorePatterns(options.ignorePatterns, &ignoreRegexes, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    QVector<CompiledReplacement> replacementRules;
    if (!compileReplacementRules(options.replacementRules, &replacementRules, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    SegmentReader readerA(pathA, text("左侧文件"), options, ignoreRegexes, replacementRules);
    SegmentReader readerB(pathB, text("右侧文件"), options, ignoreRegexes, replacementRules);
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
    QVector<QRegularExpression> ignoreRegexes;
    QString regexError;
    if (!compileIgnorePatterns(options.ignorePatterns, &ignoreRegexes, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    QVector<CompiledReplacement> replacementRules;
    if (!compileReplacementRules(options.replacementRules, &replacementRules, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    QString effectiveA = textA;
    QString effectiveB = textB;
    QString structuredNotice;
    if (options.structuredFormat != StructuredFormat::None
        && options.structuredFormat != StructuredFormat::Auto) {
        QString fmtA;
        QString warnA;
        if (preprocessStructuredText(textA, options.structuredFormat, &fmtA, &warnA)) {
            effectiveA = fmtA;
        } else if (!warnA.isEmpty()) {
            structuredNotice = text("左侧") + warnA;
        }
        QString fmtB;
        QString warnB;
        if (preprocessStructuredText(textB, options.structuredFormat, &fmtB, &warnB)) {
            effectiveB = fmtB;
        } else if (!warnB.isEmpty()) {
            if (!structuredNotice.isEmpty()) structuredNotice.append(text("；"));
            structuredNotice.append(text("右侧") + warnB);
        }
    }
    const QByteArray dataA = effectiveA.toUtf8();
    const QByteArray dataB = effectiveB.toUtf8();
    SegmentReader readerA(dataA, text("左侧未保存文本"), options, ignoreRegexes, replacementRules);
    SegmentReader readerB(dataB, text("右侧未保存文本"), options, ignoreRegexes, replacementRules);
    TextCompareResult res = compareTextReaders(readerA, readerB,
                                               static_cast<quint64>(dataA.size()),
                                               static_cast<quint64>(dataB.size()),
                                               options, shouldCancel, onProgress);
    if (!structuredNotice.isEmpty()) res.notice = structuredNotice;
    return res;
}

} // namespace textcompare
