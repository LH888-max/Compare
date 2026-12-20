#include "textcomparer_internal.h"
#include "linediff.h"

#include <QHash>

#include <algorithm>
#include <limits>
#include <utility>

namespace textcompare {
namespace detail {

namespace {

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

QByteArray normalize(const QByteArray& rawBody,
                     const QByteArray& rawEol,
                     const TextCompareOptions& options,
                     const QVector<QRegularExpression>& ignoreRegexes,
                     const QVector<CompiledReplacement>& replacementRules,
                     textlexer::Language language,
                     textlexer::LexState* commentState)
{
    const bool leadWs = options.ignoreWhitespace || options.ignoreLeadWs;
    const bool innerWs = options.ignoreWhitespace || options.ignoreInnerWs;
    const bool trailWs = options.ignoreWhitespace || options.ignoreTrailWs;
    unsigned int grammarMask = textlexer::GrammarIgnoreNone;
    if (options.ignoreComments) grammarMask |= textlexer::GrammarIgnoreComments;
    if (options.ignoreStrings) grammarMask |= textlexer::GrammarIgnoreStrings;
    if (options.ignoreNumbers) grammarMask |= textlexer::GrammarIgnoreNumbers;
    if (options.ignoreIdentifiers) grammarMask |= textlexer::GrammarIgnoreIdentifiers;
    if (options.ignorePreprocessor) grammarMask |= textlexer::GrammarIgnorePreprocessor;
    const bool needsTransform = leadWs || innerWs || trailWs
        || options.ignoreCase || grammarMask != textlexer::GrammarIgnoreNone
        || !ignoreRegexes.isEmpty() || !replacementRules.isEmpty();
    QByteArray out = rawBody;
    if (needsTransform) {
        QString value = QString::fromUtf8(rawBody);
        if (grammarMask != textlexer::GrammarIgnoreNone) {
            value = textlexer::stripIgnoredGrammar(language, value, grammarMask, commentState);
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

QString segmentPreview(const QByteArray& data)
{
    QString value = QString::fromUtf8(stripLineEnding(data));
    if (value.size() > 240) {
        value = value.left(240) + QChar(0x2026);
    }
    return value;
}

} // namespace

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

bool rawSegmentsDiffer(const TextSegment& a,
                       const TextSegment& b,
                       const TextCompareOptions& options)
{
    return a.rawBody != b.rawBody || (options.compareEol && a.rawEol != b.rawEol);
}

bool isMinorOrphan(const TextSegment& seg,
                   const TextCompareOptions& options)
{
    if (options.orphansImportant) return false;
    if (options.compareEol) {
        const int sep = seg.normalized.indexOf('\0');
        return sep == 0 || (sep < 0 && seg.normalized.isEmpty());
    }
    return seg.normalized.isEmpty();
}

QString segmentPreviewText(const QByteArray& rawBody)
{
    return segmentPreview(rawBody);
}

SegmentReader::SegmentReader(const QString& path,
                             const QString& name,
                             const TextCompareOptions& options,
                             const QVector<QRegularExpression>& ignoreRegexes,
                             const QVector<CompiledReplacement>& replacementRules,
                             textlexer::Language language,
                             const QString& encodingOverride)
    : data_(),
      file_(path),
      buffer_(),
      device_(&file_),
      path_(path),
      name_(name),
      encodingOverride_(encodingOverride),
      options_(options),
      ignoreRegexes_(ignoreRegexes),
      replacementRules_(replacementRules),
      language_(language),
      commentState_(textlexer::LexState::Normal),
      encoding_(textcodec::Encoding::Utf8),
      readBufPos_(0),
      logicalPos_(0),
      lineNumber_(1),
      bytesRead_(0),
      failed_(false)
{
}

SegmentReader::SegmentReader(const QByteArray& data,
                             const QString& name,
                             const TextCompareOptions& options,
                             const QVector<QRegularExpression>& ignoreRegexes,
                             const QVector<CompiledReplacement>& replacementRules,
                             textlexer::Language language,
                             const QString& encodingOverride)
    : data_(data),
      file_(),
      buffer_(&data_),
      device_(&buffer_),
      path_(),
      name_(name),
      encodingOverride_(encodingOverride),
      options_(options),
      ignoreRegexes_(ignoreRegexes),
      replacementRules_(replacementRules),
      language_(language),
      commentState_(textlexer::LexState::Normal),
      encoding_(textcodec::Encoding::Utf8),
      readBufPos_(0),
      logicalPos_(0),
      lineNumber_(1),
      bytesRead_(0),
      failed_(false)
{
}

bool SegmentReader::open()
{
    if (!device_->open(QIODevice::ReadOnly)) {
        error_ = text("无法打开文本内容：%1。请检查读取权限或关闭独占文件的程序。").arg(name_);
        failed_ = true;
        return false;
    }
    const QByteArray probe = device_->peek(65536);
    bool hasBom = false;
    textcodec::Encoding forcedEnc = textcodec::Encoding::Utf8;
    if (textcodec::parseEncodingName(encodingOverride_, &forcedEnc)) {
        encoding_ = forcedEnc;
        hasBom = textcodec::bomLength(probe, encoding_) > 0;
    } else if (!path_.isEmpty()) {
        bool isWin1252 = false;
        if (!textcodec::detectFileEncoding(path_, &encoding_, &hasBom, &isWin1252)) {
            encoding_ = isWin1252 ? textcodec::Encoding::Windows1252 : textcodec::Encoding::Utf8;
            hasBom = false;
        }
    } else {
        if (!textcodec::detectEncoding(data_, &encoding_, &hasBom, false)) {
            encoding_ = (!data_.contains('\0'))
                ? textcodec::Encoding::Windows1252
                : textcodec::Encoding::Utf8;
            hasBom = false;
        }
    }
    if (hasBom) {
        const int bom = textcodec::bomLength(probe, encoding_);
        if (bom > 0) {
            device_->read(bom);
            bytesRead_ = static_cast<quint64>(device_->pos());
        }
    }
    logicalPos_ = device_->pos();
    readBuf_.clear();
    readBufPos_ = 0;
    return true;
}

bool SegmentReader::refillBuffer()
{
    readBuf_ = device_->read(512 * 1024);
    readBufPos_ = 0;
    if (!readBuf_.isEmpty()) return true;
    if (!device_->atEnd()) {
        error_ = text("读取文本内容失败：") + name_;
        failed_ = true;
    }
    return false;
}

bool SegmentReader::read(TextSegment* segment)
{
    const bool isUtf16 = (encoding_ == textcodec::Encoding::Utf16Le
                          || encoding_ == textcodec::Encoding::Utf16Be);
    if (isUtf16) {
        if (device_->atEnd()) return false;
        const qint64 offset = device_->pos();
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
        const QByteArray data = textcodec::decodeLine(rawUtf16, encoding_).toUtf8();
        segment->lineNumber = lineNumber_;
        segment->offset = static_cast<quint64>(offset);
        splitLineEnding(data, &segment->rawBody, &segment->rawEol);
        segment->normalized = normalize(segment->rawBody, segment->rawEol,
                                        options_, ignoreRegexes_, replacementRules_,
                                        language_, &commentState_);
        segment->preview.clear();
        bytesRead_ = static_cast<quint64>(device_->pos());
        if (data.endsWith('\n') || data.endsWith('\r')) ++lineNumber_;
        return true;
    }

    if (readBufPos_ >= readBuf_.size() && !refillBuffer()) {
        return false;
    }
    const qint64 offset = logicalPos_;
    const qint64 limit = qMax<qint64>(1, options_.maxSegmentBytes);
    QByteArray data;
    bool endedOnEol = false;
    while (data.size() < limit) {
        if (readBufPos_ >= readBuf_.size() && !refillBuffer()) {
            if (failed_) return false;
            break;
        }
        const char* base = readBuf_.constData();
        const int avail = readBuf_.size() - readBufPos_;
        const int maxTake = static_cast<int>(qMin<qint64>(avail, limit - data.size()));
        int scan = 0;
        bool foundCr = false;
        bool foundLf = false;
        while (scan < maxTake) {
            const char c = base[readBufPos_ + scan];
            if (c == '\n') { foundLf = true; ++scan; break; }
            if (c == '\r') { foundCr = true; ++scan; break; }
            ++scan;
        }
        if (data.isEmpty() && (foundLf || foundCr || scan == limit)) {
            data = QByteArray(base + readBufPos_, scan);
        } else {
            data.append(base + readBufPos_, scan);
        }
        readBufPos_ += scan;
        logicalPos_ += scan;
        if (foundLf) {
            endedOnEol = true;
            break;
        }
        if (foundCr) {
            endedOnEol = true;
            if (data.size() < limit) {
                if (readBufPos_ < readBuf_.size() || refillBuffer()) {
                    if (!failed_ && readBufPos_ < readBuf_.size() && readBuf_.at(readBufPos_) == '\n') {
                        data.append('\n');
                        ++readBufPos_;
                        ++logicalPos_;
                    }
                }
            }
            break;
        }
    }
    if (failed_) return false;
    if (data.isEmpty()) return false;

    segment->lineNumber = lineNumber_;
    segment->offset = static_cast<quint64>(offset);
    splitLineEnding(data, &segment->rawBody, &segment->rawEol);
    if ((encoding_ == textcodec::Encoding::Gb18030
         || encoding_ == textcodec::Encoding::Windows1252)
        && !segment->rawBody.isEmpty()) {
        segment->rawBody = textcodec::decodeLine(segment->rawBody, encoding_).toUtf8();
    }
    segment->normalized = normalize(segment->rawBody, segment->rawEol,
                                    options_, ignoreRegexes_, replacementRules_,
                                    language_, &commentState_);
    segment->preview.clear();
    bytesRead_ = static_cast<quint64>(logicalPos_);
    if (endedOnEol) {
        ++lineNumber_;
    }
    return true;
}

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

} // namespace detail

namespace {

bool inlineCharactersEqual(QChar left,
                           QChar right,
                           const TextCompareOptions& options)
{
    if (options.ignoreWhitespace && left.isSpace() && right.isSpace()) return true;
    if (options.ignoreCase) {
        return QString(left).toCaseFolded() == QString(right).toCaseFolded();
    }
    return left == right;
}

bool containsVisibleDifference(const QString& value,
                               const TextCompareOptions& options)
{
    if (!options.ignoreWhitespace) return !value.isEmpty();
    for (QChar character : value) {
        if (!character.isSpace()) return true;
    }
    return false;
}

void appendInlineRange(QVector<InlineDifferenceRange>* ranges,
                       const QString& textValue,
                       int start,
                       int length,
                       const TextCompareOptions& options)
{
    if (length <= 0 || !containsVisibleDifference(textValue.mid(start, length), options)) {
        return;
    }
    InlineDifferenceRange range;
    range.start = start;
    range.length = length;
    ranges->append(range);
}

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

} // namespace

namespace detail {

namespace {

QVector<QByteArray> extractNormalizedKeys(const QVector<TextSegment>& segs)
{
    QVector<QByteArray> keys;
    keys.reserve(segs.size());
    for (const TextSegment& seg : segs) {
        keys.append(seg.normalized);
    }
    return keys;
}

} // namespace

void myersMatches(const QVector<TextSegment>& segsA,
                  int a0,
                  int a1,
                  const QVector<TextSegment>& segsB,
                  int b0,
                  int b1,
                  int maxSteps,
                  const CancelCallback& shouldCancel,
                  bool* canceled,
                  QVector<AlignPair>* out)
{
    const QVector<QByteArray> keysA = extractNormalizedKeys(segsA);
    const QVector<QByteArray> keysB = extractNormalizedKeys(segsB);
    QVector<linediff::MatchPair> pairs;
    linediff::myersMatches(keysA, a0, a1, keysB, b0, b1, maxSteps, shouldCancel, canceled, &pairs);
    out->reserve(out->size() + pairs.size());
    for (const linediff::MatchPair& pair : pairs) {
        out->append({pair.a, pair.b});
    }
}

void patienceMatches(const QVector<TextSegment>& segsA,
                     int a0,
                     int a1,
                     const QVector<TextSegment>& segsB,
                     int b0,
                     int b1,
                     int maxSteps,
                     const CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<AlignPair>* out)
{
    const QVector<QByteArray> keysA = extractNormalizedKeys(segsA);
    const QVector<QByteArray> keysB = extractNormalizedKeys(segsB);
    QVector<linediff::MatchPair> pairs;
    linediff::patienceMatches(keysA, a0, a1, keysB, b0, b1, maxSteps, shouldCancel, canceled, &pairs);
    out->reserve(out->size() + pairs.size());
    for (const linediff::MatchPair& pair : pairs) {
        out->append({pair.a, pair.b});
    }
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

void annotateMovedBlocks(QVector<TextDifference>* differences)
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
    auto collectRuns = [&](DifferenceKind kind) {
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
            quint64 prevLine = (kind == LeftOnly) ? differences->at(i).lineA
                                                  : differences->at(i).lineB;
            const quint64 firstLine = prevLine;
            while (i < n && differences->at(i).kind == kind) {
                const auto& d = differences->at(i);
                const quint64 curLine = (kind == LeftOnly) ? d.lineA : d.lineB;
                if (i > start && curLine != prevLine + 1) {
                    break;
                }
                prevLine = curLine;
                const QString t = ((kind == LeftOnly) ? d.textA : d.textB).trimmed();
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
    QVector<Run> leftRuns = collectRuns(LeftOnly);
    QVector<Run> rightRuns = collectRuns(RightOnly);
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

} // namespace detail

namespace {

struct InlineToken {
    int start = 0;
    int length = 0;
};

bool isAsciiWordChar(QChar ch)
{
    const ushort u = ch.unicode();
    return (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z')
        || (u >= '0' && u <= '9') || u == '_';
}

QVector<InlineToken> tokenizeInlineWords(const QString& text)
{
    QVector<InlineToken> tokens;
    const int n = text.size();
    tokens.reserve(n / 2 + 4);
    int i = 0;
    while (i < n) {
        const QChar ch = text.at(i);
        if (isAsciiWordChar(ch)) {
            int p = i + 1;
            while (p < n && isAsciiWordChar(text.at(p))) ++p;
            tokens.append(InlineToken{ i, p - i });
            i = p;
        } else if (ch.isSpace()) {
            int p = i + 1;
            while (p < n && text.at(p).isSpace()) ++p;
            tokens.append(InlineToken{ i, p - i });
            i = p;
        } else {
            tokens.append(InlineToken{ i, 1 });
            ++i;
        }
    }
    return tokens;
}

bool inlineTokensEqual(const QString& textA,
                       const InlineToken& tokA,
                       const QString& textB,
                       const InlineToken& tokB,
                       const TextCompareOptions& options)
{
    if (options.ignoreWhitespace && textA.at(tokA.start).isSpace() && textB.at(tokB.start).isSpace()) {
        return true;
    }
    if (tokA.length != tokB.length) return false;
    for (int k = 0; k < tokA.length; ++k) {
        if (!inlineCharactersEqual(textA.at(tokA.start + k), textB.at(tokB.start + k), options)) {
            return false;
        }
    }
    return true;
}

InlineDifference compareInlineWordTokens(const QString& textA,
                                         const QString& textB,
                                         const TextCompareOptions& options)
{
    InlineDifference result;
    const QVector<InlineToken> toksA = tokenizeInlineWords(textA);
    const QVector<InlineToken> toksB = tokenizeInlineWords(textB);
    int prefix = 0;
    while (prefix < toksA.size() && prefix < toksB.size()
           && inlineTokensEqual(textA, toksA.at(prefix), textB, toksB.at(prefix), options)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < toksA.size() - prefix && suffix < toksB.size() - prefix
           && inlineTokensEqual(textA, toksA.at(toksA.size() - suffix - 1),
                                textB, toksB.at(toksB.size() - suffix - 1), options)) {
        ++suffix;
    }
    const int lenA = toksA.size() - prefix - suffix;
    const int lenB = toksB.size() - prefix - suffix;
    if (lenA == 0 && lenB == 0) return result;

    const quint64 matrixCells = static_cast<quint64>(lenA + 1) * static_cast<quint64>(lenB + 1);
    const quint64 maximumMatrixCells = 1000000;
    if (matrixCells > maximumMatrixCells) {
        result.boundedFallback = true;
        if (lenA > 0) {
            const int sA = toksA.at(prefix).start;
            const int eA = toksA.at(prefix + lenA - 1).start + toksA.at(prefix + lenA - 1).length;
            appendInlineRange(&result.rangesA, textA, sA, eA - sA, options);
        }
        if (lenB > 0) {
            const int sB = toksB.at(prefix).start;
            const int eB = toksB.at(prefix + lenB - 1).start + toksB.at(prefix + lenB - 1).length;
            appendInlineRange(&result.rangesB, textB, sB, eB - sB, options);
        }
        return result;
    }

    QVector<int> lengths(static_cast<int>(matrixCells), 0);
    const int cols = lenB + 1;
    for (int i = lenA - 1; i >= 0; --i) {
        for (int j = lenB - 1; j >= 0; --j) {
            const int idx = i * cols + j;
            if (inlineTokensEqual(textA, toksA.at(prefix + i), textB, toksB.at(prefix + j), options)) {
                lengths[idx] = lengths[(i + 1) * cols + j + 1] + 1;
            } else {
                lengths[idx] = qMax(lengths[(i + 1) * cols + j], lengths[i * cols + j + 1]);
            }
        }
    }

    int i = 0;
    int j = 0;
    int runA = -1;
    int runB = -1;
    const auto flush = [&]() {
        if (runA >= 0 && i > runA) {
            const int sA = toksA.at(prefix + runA).start;
            const int eA = toksA.at(prefix + i - 1).start + toksA.at(prefix + i - 1).length;
            appendInlineRange(&result.rangesA, textA, sA, eA - sA, options);
        }
        if (runB >= 0 && j > runB) {
            const int sB = toksB.at(prefix + runB).start;
            const int eB = toksB.at(prefix + j - 1).start + toksB.at(prefix + j - 1).length;
            appendInlineRange(&result.rangesB, textB, sB, eB - sB, options);
        }
        runA = -1;
        runB = -1;
    };
    while (i < lenA || j < lenB) {
        if (i < lenA && j < lenB
            && inlineTokensEqual(textA, toksA.at(prefix + i), textB, toksB.at(prefix + j), options)) {
            flush();
            ++i;
            ++j;
        } else if (j >= lenB
                   || (i < lenA && lengths[(i + 1) * cols + j] >= lengths[i * cols + j + 1])) {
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

bool hasOversizedWordToken(const QString& text)
{
    int run = 0;
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        const bool isAsciiWord = (ch.unicode() < 128) && (ch.isLetterOrNumber() || ch == QLatin1Char('_'));
        if (isAsciiWord) {
            if (++run > 64) return true;
        } else {
            run = 0;
        }
    }
    return false;
}

} // namespace

InlineDifference compareInlineText(const QString& textA,
                                   const QString& textB,
                                   const TextCompareOptions& options)
{
    if (options.inlineDiffMode == InlineDiffMode::Word
        && !hasOversizedWordToken(textA)
        && !hasOversizedWordToken(textB)) {
        return compareInlineWordTokens(textA, textB, options);
    }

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

} // namespace textcompare
