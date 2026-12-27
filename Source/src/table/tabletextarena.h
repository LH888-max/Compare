#ifndef BFC_TABLETEXTARENA_H
#define BFC_TABLETEXTARENA_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

#include <string_view>
#include <vector>

namespace tablecompare {

class TableTextArena {
public:
    static constexpr quint16 kRowFlagHasNewline = 0x0001u;

    struct Span {
        quint64 byteOffset = 0;
        quint32 byteLength = 0;
        quint32 flags = 0;

        bool isEmpty() const { return byteLength == 0; }
    };

    struct RowSlice {
        quint64 byteOffset = 0;
        quint32 cellStart = 0;
        quint16 cellCount = 0;
        quint16 flags = 0;

        bool isEmpty() const { return cellCount == 0; }
        bool hasNewline() const { return (flags & kRowFlagHasNewline) != 0; }
    };

    TableTextArena() = default;

    void clear();
    void reserveBytes(quint64 bytes);
    void reserveCells(quint64 cells);
    bool isEmpty() const { return bytes_.empty() && cellEndRel_.empty(); }

    Span appendUtf8(std::string_view utf8);
    Span appendString(const QString& text);
    RowSlice appendFields(const QVector<QByteArray>& fields, int maxCols);
    RowSlice appendStrings(const QStringList& cells, int maxCols);

    std::string_view spanUtf8(Span span) const;
    QString spanText(Span span) const;

    int cellCount(RowSlice slice) const { return static_cast<int>(slice.cellCount); }
    std::string_view cellUtf8(RowSlice slice, int col) const;
    QString cellText(RowSlice slice, int col) const;

    QString rowPreview(RowSlice slice, int maxChars = 240) const;
    QString fieldPreview(RowSlice slice, int col, int maxChars = 96) const;
    int maxCellLineCount(RowSlice slice, int cap = 4) const;
    bool rowContains(RowSlice slice, const QByteArray& asciiNeedleLower, const QString& needle) const;

    quint64 byteStorageSize() const { return static_cast<quint64>(bytes_.size()); }
    quint64 cellIndexCount() const { return static_cast<quint64>(cellEndRel_.size()); }
    quint64 memoryBytes() const;

private:
    void appendNormalizedCell(std::string_view rawUtf8, bool* sawNewline);

    std::vector<char> bytes_;
    std::vector<quint32> cellEndRel_;
};

} // namespace tablecompare

#endif // BFC_TABLETEXTARENA_H
