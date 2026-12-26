#ifndef BFC_FORMATUTILS_H
#define BFC_FORMATUTILS_H

#include <QString>
#include <QtGlobal>

namespace formatutils {

enum class ByteUnitStyle {
    Iec,   // B, KiB, MiB, GiB, TiB
    Short  // B, KB, MB, GB, TB
};

QString formatBytes(qint64 bytes,
                    ByteUnitStyle style = ByteUnitStyle::Iec,
                    int precision = 2);

QString formatBytes(quint64 bytes,
                    ByteUnitStyle style = ByteUnitStyle::Iec,
                    int precision = 2);

QString formatTimestampMs(qint64 modifiedMs,
                          const QString& emptyPlaceholder = QStringLiteral("-"));

QString formatTimestampCached(qint64 modifiedMs,
                              const QString& emptyPlaceholder = QStringLiteral("-"));

} // namespace formatutils

#endif // BFC_FORMATUTILS_H
