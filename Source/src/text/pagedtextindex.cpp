#include "pagedtextindex.h"
#include "sharedreadfile_win.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <cstring>

namespace textwindow {

namespace {

constexpr qint64 kScanChunkBytes = 512 * 1024;

inline QString trText(const char* value)
{
    return QString::fromUtf8(value);
}

QString lineEndingString(quint8 kind)
{
    switch (kind) {
    case LineEndingCrLf: return QStringLiteral("\r\n");
    case LineEndingCr: return QStringLiteral("\r");
    case LineEndingLf: return QStringLiteral("\n");
    default: return QString();
    }
}

void trimIncompleteUtf8Tail(QByteArray* raw)
{
    if (!raw || raw->isEmpty()) return;
    int keep = raw->size();
    int cont = 0;
    while (keep > 0 && cont < 4 && (static_cast<unsigned char>(raw->at(keep - 1)) & 0xC0u) == 0x80u) {
        --keep;
        ++cont;
    }
    if (keep > 0) {
        const unsigned char lead = static_cast<unsigned char>(raw->at(keep - 1));
        int expected = 1;
        if ((lead & 0xE0u) == 0xC0u) expected = 2;
        else if ((lead & 0xF0u) == 0xE0u) expected = 3;
        else if ((lead & 0xF8u) == 0xF0u) expected = 4;
        if (expected > cont + 1) {
            raw->truncate(keep - 1);
        }
    }
}

bool decodePageRange(QFile& file,
                     textcodec::Encoding encoding,
                     quint64 fileSize,
                     const QVector<quint64>& checkpoints,
                     quint64 totalLines,
                     quint64 pageIndex,
                     QVector<PagedLineInfo>* outLines)
{
    outLines->clear();
    if (pageIndex >= static_cast<quint64>(checkpoints.size()) || !file.isOpen()) {
        return false;
    }
    const quint64 pageStartOffset = checkpoints.at(static_cast<qsizetype>(pageIndex));
    const quint64 pageEndOffset = (pageIndex + 1 < static_cast<quint64>(checkpoints.size()))
        ? checkpoints.at(static_cast<qsizetype>(pageIndex + 1))
        : fileSize;
    if (pageStartOffset > fileSize || pageEndOffset < pageStartOffset) {
        return false;
    }

    const quint64 firstLine0 = pageIndex * PagedTextIndex::kLinesPerPage;
    const quint64 expectedCount = (std::min)(
        PagedTextIndex::kLinesPerPage,
        totalLines > firstLine0 ? totalLines - firstLine0 : quint64(0));
    if (expectedCount == 0) {
        return true;
    }

    const quint64 rawSpan = pageEndOffset - pageStartOffset;
    const quint64 stride = static_cast<quint64>(textcodec::codeUnitBytes(encoding));
    const bool isUtf8Like = (encoding == textcodec::Encoding::Utf8
                             || encoding == textcodec::Encoding::Utf8Bom);
    const int maxDecodeBytes = static_cast<int>(PagedTextIndex::kMaxLineChars * (stride == 1 ? 4 : stride));
    constexpr quint64 kSkipChunkBytes = 256ull * 1024ull;

    QByteArray chunk;
    quint64 chunkFileOffset = pageStartOffset;
    int pos = 0;
    int limit = 0;
    bool ioError = false;
    const int step = static_cast<int>(stride);

    const auto refillFrom = [&](quint64 absOffset, quint64 maxRead) -> bool {
        if (absOffset >= pageEndOffset) {
            chunk.clear();
            chunkFileOffset = pageEndOffset;
            pos = 0;
            limit = 0;
            return false;
        }
        quint64 toRead = (std::min)(pageEndOffset - absOffset, maxRead);
        if (stride > 1) {
            toRead -= (toRead % stride);
        }
        if (toRead == 0) {
            chunk.clear();
            chunkFileOffset = absOffset;
            pos = 0;
            limit = 0;
            return false;
        }
        if (!file.seek(static_cast<qint64>(absOffset))) {
            ioError = true;
            return false;
        }
        chunk = file.read(static_cast<qint64>(toRead));
        chunkFileOffset = absOffset;
        pos = 0;
        limit = chunk.size() - (stride > 1 ? (chunk.size() % step) : 0);
        return limit > 0;
    };

    if (rawSpan > 0) {
        refillFrom(pageStartOffset, PagedTextIndex::kMaxPageReadBytes);
        if (ioError) {
            return false;
        }
    }

    outLines->reserve(static_cast<qsizetype>(expectedCount));

    for (quint64 idx = 0; idx < expectedCount; ++idx) {
        PagedLineInfo info;
        info.lineNumber1 = firstLine0 + idx + 1;
        if (pos >= limit) {
            const quint64 nextAbs = chunkFileOffset + static_cast<quint64>(pos);
            if (nextAbs < pageEndOffset) {
                refillFrom(nextAbs, PagedTextIndex::kMaxPageReadBytes);
                if (ioError) return false;
            }
        }
        const quint64 lineStartAbs = chunkFileOffset + static_cast<quint64>(pos);
        info.byteOffset = lineStartAbs;
        if (pos >= limit) {
            outLines->append(std::move(info));
            continue;
        }

        QByteArray lineRaw;
        bool lineClipped = false;
        quint8 ending = LineEndingNone;

        const auto appendSegment = [&](const char* ptr, int segLen) {
            if (segLen <= 0) return;
            if (lineRaw.size() < maxDecodeBytes) {
                const int avail = maxDecodeBytes - lineRaw.size();
                int take = (std::min)(segLen, avail);
                if (stride > 1) take -= (take % step);
                if (take > 0) lineRaw.append(ptr, take);
                if (take < segLen) lineClipped = true;
            } else {
                lineClipped = true;
            }
        };

        while (true) {
            const char* data = chunk.constData();
            const int segStart = pos;
            bool foundEnding = false;
            if (stride == 1) {
                if (lineClipped) {
                    const int rem = limit - pos;
                    const void* nl = std::memchr(data + pos, '\n', static_cast<size_t>(rem));
                    const void* cr = std::memchr(data + pos, '\r', static_cast<size_t>(rem));
                    if (nl && cr) {
                        pos = static_cast<int>((std::min)(static_cast<const char*>(nl),
                                                          static_cast<const char*>(cr)) - data);
                    } else if (nl) {
                        pos = static_cast<int>(static_cast<const char*>(nl) - data);
                    } else if (cr) {
                        pos = static_cast<int>(static_cast<const char*>(cr) - data);
                    } else {
                        pos = limit;
                    }
                }
                while (pos < limit) {
                    const char c = data[pos];
                    if (c == '\n') {
                        appendSegment(data + segStart, pos - segStart);
                        ++pos;
                        ending = LineEndingLf;
                        foundEnding = true;
                        break;
                    }
                    if (c == '\r') {
                        appendSegment(data + segStart, pos - segStart);
                        ++pos;
                        if (pos < limit) {
                            if (data[pos] == '\n') {
                                ++pos;
                                ending = LineEndingCrLf;
                            } else {
                                ending = LineEndingCr;
                            }
                        } else {
                            const quint64 afterCr = chunkFileOffset + static_cast<quint64>(pos);
                            if (afterCr < pageEndOffset && refillFrom(afterCr, PagedTextIndex::kMaxPageReadBytes)) {
                                if (chunk.constData()[0] == '\n') {
                                    pos = 1;
                                    ending = LineEndingCrLf;
                                } else {
                                    ending = LineEndingCr;
                                }
                            } else {
                                if (ioError) return false;
                                ending = LineEndingCr;
                            }
                        }
                        foundEnding = true;
                        break;
                    }
                    ++pos;
                }
            } else {
                while (pos + step <= limit) {
                    const quint32 cu = textcodec::readWideCodeUnit(data + pos, encoding);
                    if (cu == '\n') {
                        appendSegment(data + segStart, pos - segStart);
                        pos += step;
                        ending = LineEndingLf;
                        foundEnding = true;
                        break;
                    }
                    if (cu == '\r') {
                        appendSegment(data + segStart, pos - segStart);
                        pos += step;
                        if (pos + step <= limit) {
                            if (textcodec::readWideCodeUnit(data + pos, encoding) == '\n') {
                                pos += step;
                                ending = LineEndingCrLf;
                            } else {
                                ending = LineEndingCr;
                            }
                        } else {
                            const quint64 afterCr = chunkFileOffset + static_cast<quint64>(pos);
                            if (afterCr < pageEndOffset && refillFrom(afterCr, PagedTextIndex::kMaxPageReadBytes)) {
                                if (limit >= step && textcodec::readWideCodeUnit(chunk.constData(), encoding) == '\n') {
                                    pos = step;
                                    ending = LineEndingCrLf;
                                } else {
                                    ending = LineEndingCr;
                                }
                            } else {
                                if (ioError) return false;
                                ending = LineEndingCr;
                            }
                        }
                        foundEnding = true;
                        break;
                    }
                    pos += step;
                }
            }

            if (foundEnding) {
                break;
            }
            appendSegment(data + segStart, pos - segStart);
            const quint64 nextAbs = chunkFileOffset + static_cast<quint64>(pos);
            if (nextAbs >= pageEndOffset) {
                break;
            }
            if (!refillFrom(nextAbs, lineClipped ? kSkipChunkBytes : PagedTextIndex::kMaxPageReadBytes)) {
                if (ioError) return false;
                break;
            }
        }

        const quint64 lineEndAbs = chunkFileOffset + static_cast<quint64>(pos);
        info.byteLength = lineEndAbs >= lineStartAbs ? (lineEndAbs - lineStartAbs) : 0;
        info.lineEnding = ending;
        if (lineClipped && isUtf8Like) {
            trimIncompleteUtf8Tail(&lineRaw);
        }
        info.text = textcodec::decodeLine(lineRaw, encoding);
        if (info.text.size() > PagedTextIndex::kMaxLineChars) {
            info.text.truncate(PagedTextIndex::kMaxLineChars);
            lineClipped = true;
        }
        if (lineClipped) {
            info.text.append(trText(" …"));
            info.truncated = true;
        }
        outLines->append(std::move(info));
    }
    return true;
}

bool buildRegexForFind(const PagedFindOptions& opts, QRegularExpression* outRe, QString* outErr)
{
    QRegularExpression::PatternOptions ro = QRegularExpression::NoPatternOption;
    if (!opts.caseSensitive) ro |= QRegularExpression::CaseInsensitiveOption;
    if (opts.useRegex) {
        const QString pat = opts.wholeWord
            ? QStringLiteral("\\b(?:%1)\\b").arg(opts.needle)
            : opts.needle;
        QRegularExpression re(pat, ro);
        if (!re.isValid()) {
            if (outErr) *outErr = re.errorString();
            return false;
        }
        *outRe = re;
        return true;
    }
    const QString escaped = QRegularExpression::escape(opts.needle);
    *outRe = QRegularExpression(
        opts.wholeWord ? QStringLiteral("\\b%1\\b").arg(escaped) : escaped, ro);
    return true;
}

bool matchInLine(const QString& lineText,
                 const PagedFindOptions& opts,
                 const QRegularExpression& re,
                 bool useFastLiteral,
                 int minCol,
                 int maxColExclusive,
                 bool backwards,
                 int* hitColOut,
                 int* hitLenOut)
{
    const int len = lineText.size();
    const int from = (std::max)(0, minCol);
    const int to = (std::min)(len, maxColExclusive);
    if (from > to) return false;

    if (useFastLiteral) {
        const Qt::CaseSensitivity cs = opts.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        if (!backwards) {
            const int pos = lineText.indexOf(opts.needle, from, cs);
            if (pos >= 0 && pos + opts.needle.size() <= to) {
                *hitColOut = pos;
                *hitLenOut = opts.needle.size();
                return true;
            }
            return false;
        }
        const int searchLimit = to - opts.needle.size();
        if (searchLimit < from) return false;
        const int pos = lineText.lastIndexOf(opts.needle, searchLimit, cs);
        if (pos >= from) {
            *hitColOut = pos;
            *hitLenOut = opts.needle.size();
            return true;
        }
        return false;
    }

    auto it = re.globalMatch(lineText, from);
    int bestCol = -1;
    int bestLen = 0;
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedLength() <= 0) continue;
        const int s = static_cast<int>(m.capturedStart());
        const int l = static_cast<int>(m.capturedLength());
        if (s < from || s + l > to) {
            if (s >= to) break;
            continue;
        }
        if (!backwards) {
            *hitColOut = s;
            *hitLenOut = l;
            return true;
        }
        bestCol = s;
        bestLen = l;
    }
    if (bestCol >= 0) {
        *hitColOut = bestCol;
        *hitLenOut = bestLen;
        return true;
    }
    return false;
}

} // namespace

PagedTextIndex::PagedTextIndex() = default;

PagedTextIndex::~PagedTextIndex()
{
    close();
}

void PagedTextIndex::close()
{
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (file_.isOpen()) {
        file_.close();
    }
    filePath_.clear();
    fileSize_ = 0;
    bomBytes_ = 0;
    totalLines_ = 0;
    checkpoints_.clear();
    checkpoints_.squeeze();
    cache_.clear();
    cache_.squeeze();
    lruCounter_ = 0;
}

void PagedTextIndex::releaseFileHandle()
{
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (file_.isOpen()) file_.close();
}

bool PagedTextIndex::reopenFileHandle(QString* errorOut)
{
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (file_.isOpen()) return true;
    if (filePath_.isEmpty()) {
        if (errorOut) *errorOut = QString::fromUtf8("分页索引路径为空，无法重新打开。");
        return false;
    }
    if (!bfcplatform::openSharedReadOnlyFile(&file_, filePath_)) {
        if (errorOut) *errorOut = QString::fromUtf8("无法重新打开源文件：%1").arg(file_.errorString());
        return false;
    }
    ++openCount_;
    return true;
}

bool PagedTextIndex::isOpen() const
{
    std::lock_guard<std::mutex> lock(ioMutex_);
    return file_.isOpen();
}

int PagedTextIndex::cachedPageCount() const
{
    std::lock_guard<std::mutex> lock(ioMutex_);
    return static_cast<int>(cache_.size());
}

bool PagedTextIndex::buildIndex(const QString& path,
                                const QString& encodingOverride,
                                const std::atomic_bool* canceled,
                                QString* errorOut)
{
    close();

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0) {
        if (errorOut) *errorOut = trText("找不到要浏览的文本文件。");
        return false;
    }

    if (!bfcplatform::openSharedReadOnlyFile(&file_, path)) {
        if (errorOut) *errorOut = trText("无法以共享只读方式打开超大文本文件。");
        return false;
    }
    ++openCount_;
    filePath_ = path;
    fileSize_ = static_cast<quint64>(info.size());

    const QByteArray header = file_.read(4096);
    textcodec::Encoding forcedEnc = textcodec::Encoding::Utf8;
    if (textcodec::parseEncodingName(encodingOverride, &forcedEnc)) {
        encoding_ = forcedEnc;
    } else {
        bool hasBom = false;
        bool win1252 = false;
        if (!textcodec::detectFileEncoding(path, &encoding_, &hasBom, &win1252) && win1252) {
            encoding_ = textcodec::Encoding::Windows1252;
        }
    }
    bomBytes_ = static_cast<quint64>(textcodec::bomLength(header, encoding_));

    if (fileSize_ <= bomBytes_) {
        totalLines_ = 0;
        return true;
    }

    if (!file_.seek(static_cast<qint64>(bomBytes_))) {
        if (errorOut) *errorOut = trText("无法定位超大文本起始位置。");
        close();
        return false;
    }

    const quint64 stride = static_cast<quint64>(textcodec::codeUnitBytes(encoding_));
    checkpoints_.reserve(static_cast<qsizetype>((fileSize_ / (kLinesPerPage * 64ull)) + 16));
    checkpoints_.append(bomBytes_);

    quint64 lineCount = 1;
    quint64 nextLineOffset = bomBytes_;
    bool pendingLineStart = false;
    bool pendingCr = false;
    quint64 filePos = bomBytes_;
    QByteArray buf;
    buf.resize(static_cast<qsizetype>(kScanChunkBytes));

    while (filePos < fileSize_) {
        if (canceled && canceled->load(std::memory_order_acquire)) {
            close();
            if (errorOut) *errorOut = trText("已取消超大文本索引构建。");
            return false;
        }
        const qint64 want = static_cast<qint64>((std::min)(
            static_cast<quint64>(kScanChunkBytes), fileSize_ - filePos));
        const qint64 got = file_.read(buf.data(), want);
        if (got <= 0) break;

        const char* p = buf.constData();
        const int n = static_cast<int>(got);

        if (stride == 1) {
            int i = 0;
            if (pendingCr) {
                pendingCr = false;
                if (p[0] == '\n') {
                    ++i;
                    nextLineOffset = filePos + 1;
                }
            }
            const char* nextNl = i < n
                ? static_cast<const char*>(std::memchr(p + i, '\n', static_cast<size_t>(n - i)))
                : nullptr;
            const char* nextCr = i < n
                ? static_cast<const char*>(std::memchr(p + i, '\r', static_cast<size_t>(n - i)))
                : nullptr;
            while (i < n) {
                if (pendingLineStart) {
                    pendingLineStart = false;
                    if ((lineCount % kLinesPerPage) == 0) {
                        checkpoints_.append(nextLineOffset);
                    }
                    ++lineCount;
                }
                if (nextNl && nextNl < p + i) {
                    nextNl = static_cast<const char*>(std::memchr(p + i, '\n', static_cast<size_t>(n - i)));
                }
                if (nextCr && nextCr < p + i) {
                    nextCr = static_cast<const char*>(std::memchr(p + i, '\r', static_cast<size_t>(n - i)));
                }
                const char* hit = nullptr;
                if (nextNl && nextCr) hit = nextNl < nextCr ? nextNl : nextCr;
                else hit = nextNl ? nextNl : nextCr;
                if (!hit) break;

                const int idx = static_cast<int>(hit - p);
                if (*hit == '\n') {
                    i = idx + 1;
                    nextLineOffset = filePos + static_cast<quint64>(i);
                    pendingLineStart = true;
                } else {
                    if (idx + 1 < n) {
                        i = (p[idx + 1] == '\n') ? (idx + 2) : (idx + 1);
                        nextLineOffset = filePos + static_cast<quint64>(i);
                        pendingLineStart = true;
                    } else {
                        i = n;
                        nextLineOffset = filePos + static_cast<quint64>(n);
                        pendingCr = true;
                        pendingLineStart = true;
                    }
                }
            }
        } else {
            const int step = static_cast<int>(stride);
            const int alignedN = n - (n % step);
            int i = 0;
            if (pendingCr && alignedN >= step) {
                pendingCr = false;
                if (textcodec::readWideCodeUnit(p, encoding_) == '\n') {
                    i += step;
                    nextLineOffset = filePos + static_cast<quint64>(step);
                }
            }
            while (i + step <= alignedN) {
                if (pendingLineStart) {
                    pendingLineStart = false;
                    if ((lineCount % kLinesPerPage) == 0) {
                        checkpoints_.append(nextLineOffset);
                    }
                    ++lineCount;
                }
                const quint32 cu = textcodec::readWideCodeUnit(p + i, encoding_);
                if (cu == '\n') {
                    i += step;
                    nextLineOffset = filePos + static_cast<quint64>(i);
                    pendingLineStart = true;
                } else if (cu == '\r') {
                    if (i + 2 * step <= alignedN
                        && textcodec::readWideCodeUnit(p + i + step, encoding_) == '\n') {
                        i += 2 * step;
                        nextLineOffset = filePos + static_cast<quint64>(i);
                        pendingLineStart = true;
                    } else if (i + step < alignedN) {
                        i += step;
                        nextLineOffset = filePos + static_cast<quint64>(i);
                        pendingLineStart = true;
                    } else {
                        i = alignedN;
                        nextLineOffset = filePos + static_cast<quint64>(alignedN);
                        pendingCr = true;
                        pendingLineStart = true;
                    }
                } else {
                    i += step;
                }
            }
        }
        filePos += static_cast<quint64>(got);
    }

    totalLines_ = lineCount;
    return true;
}

const PagedTextIndex::CachedPage* PagedTextIndex::fetchPage(quint64 pageIndex) const
{
    if (!file_.isOpen() || pageIndex >= static_cast<quint64>(checkpoints_.size())) {
        return nullptr;
    }
    for (int i = 0; i < cache_.size(); ++i) {
        if (cache_.at(i).pageIndex == pageIndex) {
            cache_[i].lruTick = ++lruCounter_;
            return &cache_.at(i);
        }
    }

    CachedPage fresh;
    fresh.pageIndex = pageIndex;
    fresh.lruTick = ++lruCounter_;
    if (!decodePageFromFile(file_, pageIndex, &fresh)) {
        return nullptr;
    }

    if (cache_.size() < kMaxCachedPages) {
        cache_.append(std::move(fresh));
        return &cache_.last();
    }
    int victim = 0;
    quint64 oldest = cache_.at(0).lruTick;
    for (int i = 1; i < cache_.size(); ++i) {
        if (cache_.at(i).lruTick < oldest) {
            oldest = cache_.at(i).lruTick;
            victim = i;
        }
    }
    cache_[victim] = std::move(fresh);
    return &cache_.at(victim);
}

bool PagedTextIndex::decodePageFromFile(QFile& file, quint64 pageIndex, CachedPage* out) const
{
    return decodePageRange(file, encoding_, fileSize_, checkpoints_, totalLines_, pageIndex, &out->lines);
}

bool PagedTextIndex::readLine(quint64 lineIndex0, PagedLineInfo* out) const
{
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (!out || lineIndex0 >= totalLines_) return false;
    const quint64 pageIndex = lineIndex0 / kLinesPerPage;
    const quint64 within = lineIndex0 % kLinesPerPage;
    const CachedPage* page = fetchPage(pageIndex);
    if (!page || within >= static_cast<quint64>(page->lines.size())) return false;
    *out = page->lines.at(static_cast<qsizetype>(within));
    return true;
}

quint64 PagedTextIndex::lineForByteOffset(quint64 byteOffset) const
{
    std::lock_guard<std::mutex> lock(ioMutex_);
    if (totalLines_ == 0 || checkpoints_.isEmpty()) return 0;
    if (byteOffset <= bomBytes_) return 0;
    if (byteOffset >= fileSize_) return totalLines_ - 1;
    const auto it = std::upper_bound(checkpoints_.constBegin(), checkpoints_.constEnd(), byteOffset);
    const quint64 pageIndex = it == checkpoints_.constBegin()
        ? 0
        : static_cast<quint64>(std::distance(checkpoints_.constBegin(), it) - 1);
    const CachedPage* page = fetchPage(pageIndex);
    if (!page || page->lines.isEmpty()) return (std::min)(pageIndex * kLinesPerPage, totalLines_ - 1);
    const quint64 baseLine = pageIndex * kLinesPerPage;
    for (int i = 0; i < page->lines.size(); ++i) {
        const PagedLineInfo& li = page->lines.at(i);
        const quint64 endOff = li.byteOffset + (std::max)(quint64(1), li.byteLength);
        if (byteOffset < endOff) {
            return baseLine + static_cast<quint64>(i);
        }
    }
    return baseLine + static_cast<quint64>(page->lines.size() - 1);
}

quint64 PagedTextIndex::byteOffsetForLine(quint64 lineIndex0) const
{
    if (totalLines_ == 0 || checkpoints_.isEmpty()) {
        return 0;
    }
    if (lineIndex0 >= totalLines_) {
        return fileSize_;
    }
    const quint64 pageIndex = lineIndex0 / kLinesPerPage;
    const quint64 within = lineIndex0 % kLinesPerPage;
    if (within == 0 && pageIndex < static_cast<quint64>(checkpoints_.size())) {
        return checkpoints_.at(static_cast<qsizetype>(pageIndex));
    }
    PagedLineInfo info;
    if (readLine(lineIndex0, &info)) {
        return info.byteOffset;
    }
    return checkpoints_.value(static_cast<qsizetype>(pageIndex), bomBytes_);
}

QString PagedTextIndex::copyRange(quint64 startLine0,
                                  int startCol,
                                  quint64 endLine0,
                                  int endCol,
                                  qint64 maxBytes,
                                  bool* truncatedOut) const
{
    if (truncatedOut) *truncatedOut = false;
    if (totalLines_ == 0 || !isOpen()) return QString();

    if (startLine0 > endLine0 || (startLine0 == endLine0 && startCol > endCol)) {
        std::swap(startLine0, endLine0);
        std::swap(startCol, endCol);
    }
    if (startLine0 >= totalLines_) return QString();
    endLine0 = (std::min)(endLine0, totalLines_ - 1);
    const qint64 limitBytes = (std::max)(qint64(1024), maxBytes);

    QString out;
    qint64 approxBytes = 0;
    PagedLineInfo info;
    for (quint64 line = startLine0; line <= endLine0; ++line) {
        if (!readLine(line, &info)) break;
        const int len = info.text.size();
        const int sCol = (line == startLine0) ? qBound(0, startCol, len) : 0;
        const int eCol = (line == endLine0) ? qBound(0, endCol, len) : len;
        if (eCol > sCol) {
            const qint64 addBytes = static_cast<qint64>(eCol - sCol) * 2;
            if (approxBytes + addBytes > limitBytes) {
                const int allowChars = static_cast<int>((std::max)(qint64(0), (limitBytes - approxBytes) / 2));
                if (allowChars > 0) {
                    out.append(info.text.mid(sCol, allowChars));
                }
                if (truncatedOut) *truncatedOut = true;
                break;
            }
            out.append(info.text.mid(sCol, eCol - sCol));
            approxBytes += addBytes;
        }
        if (line < endLine0) {
            const QString eol = info.lineEnding != LineEndingNone
                ? lineEndingString(info.lineEnding)
                : QStringLiteral("\n");
            out.append(eol);
            approxBytes += eol.size() * 2;
        }
    }
    return out;
}

PagedFindMatch PagedTextIndex::findStreaming(const QString& path,
                                             textcodec::Encoding encoding,
                                             quint64 bomBytes,
                                             quint64 fileSize,
                                             const QVector<quint64>& checkpoints,
                                             quint64 totalLines,
                                             quint64 startLine0,
                                             int startCol,
                                             const PagedFindOptions& options,
                                             const std::atomic_bool& canceled)
{
    Q_UNUSED(bomBytes);
    PagedFindMatch res;
    if (options.needle.isEmpty() || totalLines == 0 || checkpoints.isEmpty()) {
        return res;
    }

    QRegularExpression re;
    QString err;
    const bool useFastLiteral = !options.useRegex && !options.wholeWord;
    if (!useFastLiteral && !buildRegexForFind(options, &re, &err)) {
        res.error = trText("正则无效：") + err;
        return res;
    }

    QFile file;
    if (!bfcplatform::openSharedReadOnlyFile(&file, path)) {
        res.error = trText("无法打开超大文本文件执行流式查找。");
        return res;
    }

    const quint64 pageCount = static_cast<quint64>(checkpoints.size());
    const quint64 clampedStart = (std::min)(startLine0, totalLines - 1);
    const quint64 startPage = clampedStart / kLinesPerPage;
    QVector<PagedLineInfo> pageLines;

    const auto scanRange = [&](quint64 fromPage, quint64 toPageInclusive, bool wrappedPass) -> bool {
        if (!options.backwards) {
            for (quint64 p = fromPage; p <= toPageInclusive; ++p) {
                if (canceled.load(std::memory_order_acquire)) {
                    res.canceled = true;
                    return true;
                }
                if (!decodePageRange(file, encoding, fileSize, checkpoints, totalLines, p, &pageLines)) {
                    continue;
                }
                const quint64 baseLine = p * kLinesPerPage;
                for (int i = 0; i < pageLines.size(); ++i) {
                    const quint64 curLine = baseLine + static_cast<quint64>(i);
                    if (!wrappedPass && curLine < clampedStart) continue;
                    if (wrappedPass && curLine > clampedStart) return false;
                    const PagedLineInfo& li = pageLines.at(i);
                    const int minC = (!wrappedPass && curLine == clampedStart) ? (std::max)(0, startCol) : 0;
                    const int maxC = (wrappedPass && curLine == clampedStart)
                        ? (std::min)(li.text.size(), (std::max)(0, startCol) + options.needle.size())
                        : li.text.size();
                    int hitCol = -1, hitLen = 0;
                    if (matchInLine(li.text, options, re, useFastLiteral, minC, maxC, false, &hitCol, &hitLen)) {
                        res.found = true;
                        res.wrapped = wrappedPass;
                        res.lineIndex0 = curLine;
                        res.column = hitCol;
                        res.length = hitLen;
                        res.byteOffset = li.byteOffset;
                        return true;
                    }
                }
            }
            return false;
        }

        for (quint64 p = fromPage + 1; p > toPageInclusive; --p) {
            const quint64 pageIdx = p - 1;
            if (canceled.load(std::memory_order_acquire)) {
                res.canceled = true;
                return true;
            }
            if (!decodePageRange(file, encoding, fileSize, checkpoints, totalLines, pageIdx, &pageLines)) {
                continue;
            }
            const quint64 baseLine = pageIdx * kLinesPerPage;
            for (int i = pageLines.size() - 1; i >= 0; --i) {
                const quint64 curLine = baseLine + static_cast<quint64>(i);
                if (!wrappedPass && curLine > clampedStart) continue;
                if (wrappedPass && curLine < clampedStart) return false;
                const PagedLineInfo& li = pageLines.at(i);
                const int minC = (wrappedPass && curLine == clampedStart) ? (std::max)(0, startCol) : 0;
                const int maxC = (!wrappedPass && curLine == clampedStart)
                    ? qBound(0, startCol, li.text.size())
                    : li.text.size();
                int hitCol = -1, hitLen = 0;
                if (matchInLine(li.text, options, re, useFastLiteral, minC, maxC, true, &hitCol, &hitLen)) {
                    res.found = true;
                    res.wrapped = wrappedPass;
                    res.lineIndex0 = curLine;
                    res.column = hitCol;
                    res.length = hitLen;
                    res.byteOffset = li.byteOffset;
                    return true;
                }
            }
        }
        return false;
    };

    if (!options.backwards) {
        if (!scanRange(startPage, pageCount - 1, false) && !res.canceled) {
            scanRange(0, startPage, true);
        }
    } else {
        if (!scanRange(startPage, 0, false) && !res.canceled) {
            scanRange(pageCount - 1, startPage, true);
        }
    }
    return res;
}

} // namespace textwindow
