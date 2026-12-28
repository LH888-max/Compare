#include "tabletextarena.h"
#include "tablecomparer.h"

#include <QStringDecoder>

#include <algorithm>
#include <cstring>

namespace tablecompare {

namespace {

inline QString decodeUtf8Cell(std::string_view view)
{
    if (view.empty()) {
        return QString();
    }
    return QString::fromUtf8(view.data(), static_cast<qsizetype>(view.size()));
}

inline char asciiLower(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

bool asciiContainsCaseInsensitive(std::string_view haystack, const QByteArray& needleLower)
{
    const size_t nLen = static_cast<size_t>(needleLower.size());
    const size_t hLen = haystack.size();
    if (nLen == 0) return true;
    if (nLen > hLen) return false;
    const char* h = haystack.data();
    const char* n = needleLower.constData();
    const char first = n[0];
    const size_t limit = hLen - nLen;
    for (size_t i = 0; i <= limit; ++i) {
        if (asciiLower(h[i]) != first) continue;
        size_t j = 1;
        while (j < nLen && asciiLower(h[i + j]) == n[j]) {
            ++j;
        }
        if (j == nLen) return true;
    }
    return false;
}

bool isPureAscii(const QString& s)
{
    for (const QChar ch : s) {
        if (ch.unicode() >= 0x80) return false;
    }
    return true;
}

} // namespace

void TableTextArena::clear()
{
    bytes_.clear();
    cellEndRel_.clear();
}

void TableTextArena::reserveBytes(quint64 bytes)
{
    if (bytes > bytes_.capacity()) {
        bytes_.reserve(static_cast<size_t>(bytes));
    }
}

void TableTextArena::reserveCells(quint64 cells)
{
    if (cells > cellEndRel_.capacity()) {
        cellEndRel_.reserve(static_cast<size_t>(cells));
    }
}

TableTextArena::Span TableTextArena::appendUtf8(std::string_view utf8)
{
    Span span;
    if (utf8.empty()) {
        return span;
    }
    span.byteOffset = static_cast<quint64>(bytes_.size());
    span.byteLength = static_cast<quint32>(utf8.size());
    const size_t oldSize = bytes_.size();
    bytes_.resize(oldSize + utf8.size());
    std::memcpy(bytes_.data() + oldSize, utf8.data(), utf8.size());
    return span;
}

TableTextArena::Span TableTextArena::appendString(const QString& text)
{
    if (text.isEmpty()) {
        return Span{};
    }
    const QByteArray utf8 = text.toUtf8();
    return appendUtf8(std::string_view(utf8.constData(), static_cast<size_t>(utf8.size())));
}

void TableTextArena::appendNormalizedCell(std::string_view rawUtf8, bool* sawNewline)
{
    if (rawUtf8.empty()) {
        return;
    }
    const char* data = rawUtf8.data();
    const size_t len = rawUtf8.size();

    // Fast path: pure ASCII without '\r' and within kMaxGridCellChars -> zero QString allocation.
    bool fastAscii = (len <= static_cast<size_t>(kMaxGridCellChars));
    bool localHasNl = false;
    if (fastAscii) {
        for (size_t i = 0; i < len; ++i) {
            const unsigned char c = static_cast<unsigned char>(data[i]);
            if (c >= 0x80u || c == '\r') {
                fastAscii = false;
                break;
            }
            if (c == '\n') {
                localHasNl = true;
            }
        }
    }
    if (fastAscii) {
        if (localHasNl && sawNewline) *sawNewline = true;
        const size_t oldSize = bytes_.size();
        bytes_.resize(oldSize + len);
        std::memcpy(bytes_.data() + oldSize, data, len);
        return;
    }

    // Slow path: decode UTF-8 (preserving internal U+FEFF), normalize CR/CRLF -> LF, cap length.
    QStringDecoder decode(QStringDecoder::Utf8, QStringConverter::Flag::ConvertInitialBom
                                                | QStringConverter::Flag::Stateless);
    QString value = decode(QByteArray::fromRawData(rawUtf8.data(), static_cast<qsizetype>(rawUtf8.size())));
    value.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    value.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (value.size() > kMaxGridCellChars) {
        value = value.left(kMaxGridCellChars) + QChar(0x2026);
    }
    if (sawNewline && value.contains(QLatin1Char('\n'))) {
        *sawNewline = true;
    }
    const QByteArray utf8 = value.toUtf8();
    if (!utf8.isEmpty()) {
        const size_t oldSize = bytes_.size();
        bytes_.resize(oldSize + static_cast<size_t>(utf8.size()));
        std::memcpy(bytes_.data() + oldSize, utf8.constData(), static_cast<size_t>(utf8.size()));
    }
}

TableTextArena::RowSlice TableTextArena::appendFields(const QVector<QByteArray>& fields, int maxCols)
{
    RowSlice slice;
    const int count = qMin(fields.size(), qMin(maxCols, 65535));
    if (count <= 0) {
        return slice;
    }
    slice.byteOffset = static_cast<quint64>(bytes_.size());
    slice.cellStart = static_cast<quint32>(cellEndRel_.size());
    slice.cellCount = static_cast<quint16>(count);
    bool sawNewline = false;
    for (int i = 0; i < count; ++i) {
        const QByteArray& f = fields.at(i);
        appendNormalizedCell(std::string_view(f.constData(), static_cast<size_t>(f.size())), &sawNewline);
        const quint64 rel = static_cast<quint64>(bytes_.size()) - slice.byteOffset;
        cellEndRel_.push_back(static_cast<quint32>(rel));
    }
    if (sawNewline) {
        slice.flags |= kRowFlagHasNewline;
    }
    return slice;
}

TableTextArena::RowSlice TableTextArena::appendStrings(const QStringList& cells, int maxCols)
{
    RowSlice slice;
    const int count = qMin(cells.size(), qMin(maxCols, 65535));
    if (count <= 0) {
        return slice;
    }
    slice.byteOffset = static_cast<quint64>(bytes_.size());
    slice.cellStart = static_cast<quint32>(cellEndRel_.size());
    slice.cellCount = static_cast<quint16>(count);
    bool sawNewline = false;
    for (int i = 0; i < count; ++i) {
        QString value = cells.at(i);
        value.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        value.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        if (value.size() > kMaxGridCellChars) {
            value = value.left(kMaxGridCellChars) + QChar(0x2026);
        }
        if (value.contains(QLatin1Char('\n'))) {
            sawNewline = true;
        }
        const QByteArray utf8 = value.toUtf8();
        if (!utf8.isEmpty()) {
            const size_t oldSize = bytes_.size();
            bytes_.resize(oldSize + static_cast<size_t>(utf8.size()));
            std::memcpy(bytes_.data() + oldSize, utf8.constData(), static_cast<size_t>(utf8.size()));
        }
        const quint64 rel = static_cast<quint64>(bytes_.size()) - slice.byteOffset;
        cellEndRel_.push_back(static_cast<quint32>(rel));
    }
    if (sawNewline) {
        slice.flags |= kRowFlagHasNewline;
    }
    return slice;
}

std::string_view TableTextArena::spanUtf8(Span span) const
{
    if (span.byteLength == 0
        || span.byteOffset > bytes_.size()
        || static_cast<quint64>(span.byteLength) > bytes_.size() - span.byteOffset) {
        return {};
    }
    return std::string_view(bytes_.data() + span.byteOffset, static_cast<size_t>(span.byteLength));
}

QString TableTextArena::spanText(Span span) const
{
    return decodeUtf8Cell(spanUtf8(span));
}

std::string_view TableTextArena::cellUtf8(RowSlice slice, int col) const
{
    if (col < 0 || col >= static_cast<int>(slice.cellCount)) {
        return {};
    }
    const size_t idx = static_cast<size_t>(slice.cellStart) + static_cast<size_t>(col);
    if (idx >= cellEndRel_.size()) {
        return {};
    }
    const quint32 relStart = (col == 0) ? 0u : cellEndRel_[idx - 1];
    const quint32 relEnd = cellEndRel_[idx];
    if (relEnd < relStart) {
        return {};
    }
    const quint64 absStart = slice.byteOffset + relStart;
    const quint32 len = relEnd - relStart;
    if (absStart > bytes_.size() || static_cast<quint64>(len) > bytes_.size() - absStart) {
        return {};
    }
    return std::string_view(bytes_.data() + absStart, static_cast<size_t>(len));
}

QString TableTextArena::cellText(RowSlice slice, int col) const
{
    return decodeUtf8Cell(cellUtf8(slice, col));
}

QString TableTextArena::rowPreview(RowSlice slice, int maxChars) const
{
    if (slice.cellCount == 0 || maxChars <= 0) {
        return QString();
    }
    QString out;
    out.reserve(qMin(maxChars + 8, 256));
    bool truncated = false;
    for (int col = 0; col < static_cast<int>(slice.cellCount); ++col) {
        if (col > 0) {
            out.append(QStringLiteral(" | "));
        }
        QString cell = cellText(slice, col);
        cell.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
        cell.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
        out.append(cell);
        if (out.size() > maxChars) {
            out.truncate(maxChars);
            truncated = true;
            break;
        }
    }
    if (truncated) {
        out.append(QChar(0x2026));
    }
    return out;
}

QString TableTextArena::fieldPreview(RowSlice slice, int col, int maxChars) const
{
    if (col < 0 || col >= static_cast<int>(slice.cellCount) || maxChars <= 0) {
        return QString();
    }
    QString value = cellText(slice, col);
    value.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    value.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    return value.size() > maxChars ? value.left(maxChars) + QChar(0x2026) : value;
}

int TableTextArena::maxCellLineCount(RowSlice slice, int cap) const
{
    if (slice.cellCount == 0 || !slice.hasNewline()) {
        return 1;
    }
    int maxLines = 1;
    for (int col = 0; col < static_cast<int>(slice.cellCount); ++col) {
        const std::string_view view = cellUtf8(slice, col);
        int lines = 1;
        for (char c : view) {
            if (c == '\n') {
                ++lines;
                if (lines >= cap) return cap;
            }
        }
        if (lines > maxLines) {
            maxLines = lines;
        }
    }
    return maxLines;
}

bool TableTextArena::rowContains(RowSlice slice,
                                 const QByteArray& asciiNeedleLower,
                                 const QString& needle) const
{
    if (needle.isEmpty()) return true;
    if (slice.cellCount == 0) return false;
    const bool useAsciiFast = !asciiNeedleLower.isEmpty() && isPureAscii(needle);
    for (int col = 0; col < static_cast<int>(slice.cellCount); ++col) {
        const std::string_view view = cellUtf8(slice, col);
        if (view.empty()) continue;
        if (useAsciiFast) {
            if (asciiContainsCaseInsensitive(view, asciiNeedleLower)) {
                return true;
            }
        } else {
            if (decodeUtf8Cell(view).contains(needle, Qt::CaseInsensitive)) {
                return true;
            }
        }
    }
    return false;
}

quint64 TableTextArena::memoryBytes() const
{
    return static_cast<quint64>(bytes_.capacity()) * sizeof(char)
        + static_cast<quint64>(cellEndRel_.capacity()) * sizeof(quint32);
}

} // namespace tablecompare
