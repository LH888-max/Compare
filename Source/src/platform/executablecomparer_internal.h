#ifndef BFC_EXECUTABLECOMPARER_INTERNAL_H
#define BFC_EXECUTABLECOMPARER_INTERNAL_H

#include "executablecomparer.h"

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QVector>

namespace executablecompare {
namespace detail {

struct PeSectionRange {
    QString name;
    quint32 virtualAddress = 0;
    quint32 virtualSize = 0;
    quint32 rawOffset = 0;
    quint32 rawSize = 0;
};

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline quint16 little16(const QByteArray& data, int offset)
{
    return static_cast<quint16>(static_cast<unsigned char>(data.at(offset)))
        | (static_cast<quint16>(static_cast<unsigned char>(data.at(offset + 1))) << 8);
}

inline quint32 little32(const QByteArray& data, int offset)
{
    return static_cast<quint32>(little16(data, offset))
        | (static_cast<quint32>(little16(data, offset + 2)) << 16);
}

inline quint64 little64(const QByteArray& data, int offset)
{
    return static_cast<quint64>(little32(data, offset))
        | (static_cast<quint64>(little32(data, offset + 4)) << 32);
}

inline QString hexValue(quint32 value, int width)
{
    return text("0x") + QString::number(value, 16).toUpper().rightJustified(width, QLatin1Char('0'));
}

inline QString hexValue64(quint64 value, int width)
{
    return text("0x") + QString::number(value, 16).toUpper().rightJustified(width, QLatin1Char('0'));
}

void insertField(ExecutableMetadata* metadata,
                 FieldGroup group,
                 const QString& key,
                 const QString& value);

bool rvaToFileOffset(const QVector<PeSectionRange>& sections,
                     quint64 fileSize,
                     quint32 rva,
                     quint64* outOffset);

QString readAsciiAt(QFile& file, quint64 fileSize, quint64 offset, int maxLen);

void parseExportTable(QFile& file,
                      quint64 fileSize,
                      const QVector<PeSectionRange>& sections,
                      quint32 exportRva,
                      quint32 exportSize,
                      ExecutableMetadata* metadata);

void parseImportTable(QFile& file,
                      quint64 fileSize,
                      const QVector<PeSectionRange>& sections,
                      quint32 importRva,
                      quint32 importSize,
                      bool isPe64,
                      ExecutableMetadata* metadata);

void diffExportTables(const ExecutableMetadata& left,
                      const ExecutableMetadata& right,
                      QVector<SymbolDifference>* out);

void diffImportTables(const ExecutableMetadata& left,
                      const ExecutableMetadata& right,
                      QVector<SymbolDifference>* out);

} // namespace detail
} // namespace executablecompare

#endif // BFC_EXECUTABLECOMPARER_INTERNAL_H
