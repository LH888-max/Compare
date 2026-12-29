#include "textcomparer_internal.h"
#include "linediff.h"
#include "i18n.h"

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
                *error = i18n::tr("不重要文本正则表达式无效（%1）：%2")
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
            if (error) *error = i18n::tr("等价替换规则格式无效（应为“原模式 => 目标文本”）：") + trimmed;
            return false;
        }
        const QString pat = trimmed.left(sep).trimmed();
        const QString rep = trimmed.mid(sep + sepLen).trimmed();
        QRegularExpression rx(pat);
        if (!rx.isValid()) {
            if (error) *error = i18n::tr("等价替换规则正则无效：") + pat + i18n::tr("（") + rx.errorString() + i18n::tr("）");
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

QByteArray normalizeSegmentLine(const QByteArray& rawBody,
                                const QByteArray& rawEol,
                                const TextCompareOptions& options,
                                const QVector<QRegularExpression>& ignoreRegexes,
                                const QVector<CompiledReplacement>& replacementRules,
                                textlexer::Language language,
                                textlexer::LexState* commentState)
{
    return normalize(rawBody, rawEol, options, ignoreRegexes, replacementRules, language, commentState);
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
        error_ = i18n::tr("无法打开文本内容：%1。请检查读取权限或关闭独占文件的程序。").arg(name_);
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
        error_ = i18n::tr("读取文本内容失败：") + name_;
        failed_ = true;
    }
    return false;
}

bool SegmentReader::read(TextSegment* segment)
{
    const int unit = textcodec::codeUnitBytes(encoding_);
    if (unit > 1) {
        if (device_->atEnd()) return false;
        const qint64 offset = device_->pos();
        QByteArray rawWide;
        const qint64 limit = qMax<qint64>(unit, options_.maxSegmentBytes - (options_.maxSegmentBytes % unit));
        char buf[4];
        while (rawWide.size() < limit && !device_->atEnd()) {
            const qint64 got = device_->read(buf, unit);
            if (got <= 0) break;
            rawWide.append(buf, static_cast<int>(got));
            if (got < unit) break;
            const quint32 ch = textcodec::readWideCodeUnit(buf, encoding_);
            if (ch == 0x000Au) break;
            if (ch == 0x000Du) {
                char nextBuf[4];
                if (device_->peek(nextBuf, unit) == unit
                    && textcodec::readWideCodeUnit(nextBuf, encoding_) == 0x000Au
                    && rawWide.size() + unit <= limit) {
                    device_->read(nextBuf, unit);
                    rawWide.append(nextBuf, unit);
                }
                break;
            }
        }
        if (rawWide.isEmpty() && !device_->atEnd()) {
            error_ = i18n::tr("读取文本内容失败：") + name_;
            failed_ = true;
            return false;
        }
        const QByteArray data = textcodec::decodeLine(rawWide, encoding_).toUtf8();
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
    if (encoding_ != textcodec::Encoding::Utf8
        && encoding_ != textcodec::Encoding::Utf8Bom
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

} // namespace textcompare
