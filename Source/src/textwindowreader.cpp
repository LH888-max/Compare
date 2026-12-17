#include "textwindowreader.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace textwindow {

namespace {

QString trText(const char* value)
{
    return QString::fromUtf8(value);
}

bool isUtf16Encoding(textcodec::Encoding enc)
{
    return enc == textcodec::Encoding::Utf16Le || enc == textcodec::Encoding::Utf16Be;
}

int charByteStride(textcodec::Encoding enc)
{
    return isUtf16Encoding(enc) ? 2 : 1;
}

bool matchAsciiAt(const QByteArray& bytes, int pos, char ch, textcodec::Encoding enc)
{
    if (enc == textcodec::Encoding::Utf16Le) {
        return pos + 1 < bytes.size()
            && static_cast<unsigned char>(bytes.at(pos)) == static_cast<unsigned char>(ch)
            && bytes.at(pos + 1) == '\0';
    }
    if (enc == textcodec::Encoding::Utf16Be) {
        return pos + 1 < bytes.size()
            && bytes.at(pos) == '\0'
            && static_cast<unsigned char>(bytes.at(pos + 1)) == static_cast<unsigned char>(ch);
    }
    return pos < bytes.size() && bytes.at(pos) == ch;
}

struct RawLineSpan {
    int start = 0;
    int textLength = 0;
    int fullLength = 0;
    quint8 ending = LineEndingNone;
};

QVector<RawLineSpan> splitRawLines(const QByteArray& chunk, textcodec::Encoding enc)
{
    QVector<RawLineSpan> spans;
    const int stride = charByteStride(enc);
    const int limit = chunk.size() - (chunk.size() % stride);
    int pos = 0;
    while (pos < limit) {
        const int lineStart = pos;
        quint8 ending = LineEndingNone;
        int textEnd = pos;
        while (pos < limit) {
            if (matchAsciiAt(chunk, pos, '\n', enc)) {
                textEnd = pos;
                pos += stride;
                ending = LineEndingLf;
                break;
            }
            if (matchAsciiAt(chunk, pos, '\r', enc)) {
                textEnd = pos;
                pos += stride;
                if (pos < limit && matchAsciiAt(chunk, pos, '\n', enc)) {
                    pos += stride;
                    ending = LineEndingCrLf;
                } else {
                    ending = LineEndingCr;
                }
                break;
            }
            pos += stride;
            textEnd = pos;
        }
        RawLineSpan span;
        span.start = lineStart;
        span.textLength = textEnd - lineStart;
        span.fullLength = pos - lineStart;
        span.ending = ending;
        spans.append(span);
    }
    if (spans.isEmpty()) {
        RawLineSpan empty;
        spans.append(empty);
    }
    return spans;
}

} // namespace

LineEndingKind lineEndingKindFromBytes(const QByteArray& lineEnding)
{
    if (lineEnding == QByteArray("\r\n")) return LineEndingCrLf;
    if (lineEnding == QByteArray("\r")) return LineEndingCr;
    if (lineEnding == QByteArray("\n")) return LineEndingLf;
    return LineEndingNone;
}

QVector<quint8> extractPerLineEndings(const QString& decodedText)
{
    QVector<quint8> endings;
    if (decodedText.isEmpty()) {
        endings.append(LineEndingNone);
        return endings;
    }
    const QChar* data = decodedText.constData();
    const int len = decodedText.size();
    int i = 0;
    while (i < len) {
        quint8 kind = LineEndingNone;
        while (i < len) {
            const QChar ch = data[i];
            if (ch == QLatin1Char('\n')) {
                kind = LineEndingLf;
                ++i;
                break;
            }
            if (ch == QLatin1Char('\r')) {
                ++i;
                if (i < len && data[i] == QLatin1Char('\n')) {
                    kind = LineEndingCrLf;
                    ++i;
                } else {
                    kind = LineEndingCr;
                }
                break;
            }
            ++i;
        }
        endings.append(kind);
    }
    if (len > 0 && (data[len - 1] == QLatin1Char('\n') || data[len - 1] == QLatin1Char('\r'))) {
        endings.append(LineEndingNone);
    }
    return endings;
}

TextWindowSlice readWindowAroundOffset(const QString& path,
                                       quint64 targetByteOffset,
                                       quint64 targetLineHint,
                                       int contextLinesBefore,
                                       int contextLinesAfter,
                                       quint64 maxWindowBytes,
                                       const QString& encodingOverride)
{
    TextWindowSlice result;
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0) {
        result.error = trText("找不到要预览的文本文件。");
        return result;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = trText("无法打开文本文件以读取预览窗口。");
        return result;
    }

    const quint64 fileSize = static_cast<quint64>(info.size());
    result.fileSize = fileSize;

    const QByteArray headerSample = file.read(4096);
    textcodec::Encoding enc = textcodec::Encoding::Utf8;
    bool hasBom = false;
    textcodec::Encoding forcedEnc = textcodec::Encoding::Utf8;
    if (textcodec::parseEncodingName(encodingOverride, &forcedEnc)) {
        enc = forcedEnc;
    } else {
        bool win1252 = false;
        if (!textcodec::detectFileEncoding(path, &enc, &hasBom, &win1252) && win1252) {
            enc = textcodec::Encoding::Windows1252;
        }
    }
    result.encoding = enc;

    const quint64 bomBytes = static_cast<quint64>(textcodec::bomLength(headerSample, enc));
    const quint64 clampedTarget = (std::min)(targetByteOffset, fileSize);
    const quint64 effectiveMax = (std::max)(quint64(4096), (std::min)(maxWindowBytes, quint64(1024 * 1024)));
    const quint64 halfWindow = effectiveMax / 2;

    quint64 startOffset = clampedTarget > halfWindow ? clampedTarget - halfWindow : 0;
    if (startOffset < bomBytes) {
        startOffset = bomBytes;
    }
    const quint64 stride = static_cast<quint64>(charByteStride(enc));
    if (stride > 1 && startOffset > bomBytes) {
        const quint64 delta = (startOffset - bomBytes) % stride;
        startOffset -= delta;
    }

    if (!file.seek(static_cast<qint64>(startOffset))) {
        result.error = trText("无法定位到目标文本位置。");
        return result;
    }
    const quint64 bytesToRead = (std::min)(effectiveMax, fileSize > startOffset ? fileSize - startOffset : quint64(0));
    QByteArray chunk = file.read(static_cast<qint64>(bytesToRead));
    const quint64 endOffset = startOffset + static_cast<quint64>(chunk.size());
    if (stride > 1 && (chunk.size() % static_cast<int>(stride)) != 0) {
        chunk.chop(chunk.size() % static_cast<int>(stride));
    }

    QVector<RawLineSpan> spans = splitRawLines(chunk, enc);
    const int relTarget = clampedTarget >= startOffset
        ? static_cast<int>((std::min)(clampedTarget - startOffset, static_cast<quint64>(chunk.size())))
        : 0;
    const bool canTrimHead = (startOffset > bomBytes) && spans.size() > 1
        && relTarget >= spans.first().start + spans.first().fullLength;
    const bool canTrimTail = (endOffset < fileSize) && spans.size() > (canTrimHead ? 2 : 1)
        && relTarget < spans.last().start;
    int firstSpan = canTrimHead ? 1 : 0;
    int lastSpan = canTrimTail ? spans.size() - 2 : spans.size() - 1;
    if (firstSpan > lastSpan) {
        firstSpan = 0;
        lastSpan = spans.size() - 1;
    }

    int hitSpan = firstSpan;
    for (int i = firstSpan; i <= lastSpan; ++i) {
        const RawLineSpan& s = spans.at(i);
        if (relTarget >= s.start && relTarget < s.start + (std::max)(1, s.fullLength)) {
            hitSpan = i;
            break;
        }
        if (s.start <= relTarget) {
            hitSpan = i;
        }
    }

    const int keepBefore = (std::max)(0, contextLinesBefore);
    const int keepAfter = (std::max)(0, contextLinesAfter);
    const int sliceFirst = (std::max)(firstSpan, hitSpan - keepBefore);
    const int sliceLast = (std::min)(lastSpan, hitSpan + keepAfter);

    const int count = sliceLast - sliceFirst + 1;
    result.lines.reserve(count);
    result.lineNumbers.reserve(count);
    result.lineEndings.reserve(count);

    quint64 anchorLine = targetLineHint;
    if (anchorLine == 0) {
        if (startOffset == bomBytes) {
            anchorLine = static_cast<quint64>(hitSpan) + 1;
        } else {
            const quint64 spanBytes = static_cast<quint64>(
                (std::max)(1, spans.at(sliceLast).start + spans.at(sliceLast).fullLength - spans.at(sliceFirst).start));
            const quint64 avgBytesPerLine = (std::max)(quint64(1), spanBytes / static_cast<quint64>(count));
            const quint64 targetAbs = startOffset + static_cast<quint64>(spans.at(hitSpan).start);
            anchorLine = (targetAbs > bomBytes ? (targetAbs - bomBytes) / avgBytesPerLine : 0) + 1;
        }
    }
    const quint64 firstLineNum = anchorLine > static_cast<quint64>(hitSpan - sliceFirst)
        ? anchorLine - static_cast<quint64>(hitSpan - sliceFirst)
        : 1;

    constexpr int kMaxPreviewLineChars = 16384;
    const bool isUtf8Like = (enc == textcodec::Encoding::Utf8 || enc == textcodec::Encoding::Utf8Bom);
    for (int i = sliceFirst; i <= sliceLast; ++i) {
        const RawLineSpan& s = spans.at(i);
        QByteArray lineRaw = chunk.mid(s.start, s.textLength);
        quint8 ending = s.ending;
        // Trim broken leading/trailing UTF-8 multi-byte sequence when an oversized line was sliced mid-line.
        if (isUtf8Like && i == 0 && startOffset > bomBytes && !canTrimHead) {
            int drop = 0;
            while (drop < lineRaw.size() && drop < 4
                   && (static_cast<unsigned char>(lineRaw.at(drop)) & 0xC0u) == 0x80u) {
                ++drop;
            }
            if (drop > 0) lineRaw.remove(0, drop);
        }
        if (isUtf8Like && i == spans.size() - 1 && endOffset < fileSize && !canTrimTail) {
            if (ending == LineEndingCr) ending = LineEndingNone; // Avoid misreporting split CRLF at chunk edge
            int keep = lineRaw.size();
            int back = 0;
            while (keep > 0 && back < 4 && (static_cast<unsigned char>(lineRaw.at(keep - 1)) & 0xC0u) == 0x80u) {
                --keep;
                ++back;
            }
            if (keep > 0) {
                const unsigned char lead = static_cast<unsigned char>(lineRaw.at(keep - 1));
                int expected = 1;
                if ((lead & 0xE0u) == 0xC0u) expected = 2;
                else if ((lead & 0xF0u) == 0xE0u) expected = 3;
                else if ((lead & 0xF8u) == 0xF0u) expected = 4;
                if (expected > back + 1) {
                    lineRaw.truncate(keep - 1);
                }
            }
        }
        QString decodedLine = textcodec::decodeLine(lineRaw, enc);
        if (decodedLine.size() > kMaxPreviewLineChars) {
            decodedLine.truncate(kMaxPreviewLineChars);
            decodedLine.append(QString::fromUtf8(" …"));
        }
        result.lines.append(decodedLine);
        result.lineEndings.append(ending);
        result.lineNumbers.append(firstLineNum + static_cast<quint64>(i - sliceFirst));
    }

    result.targetLineIndex = hitSpan - sliceFirst;
    result.windowStartOffset = startOffset + static_cast<quint64>(spans.at(sliceFirst).start);
    result.windowEndOffset = startOffset
        + static_cast<quint64>(spans.at(sliceLast).start + spans.at(sliceLast).fullLength);
    result.ok = true;
    return result;
}

} // namespace textwindow
