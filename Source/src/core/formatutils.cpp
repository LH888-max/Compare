#include "formatutils.h"

#include <QDateTime>

#include <mutex>
#include <unordered_map>

namespace formatutils {

QString formatBytes(qint64 bytes, ByteUnitStyle style, int precision)
{
    if (bytes < 0) {
        return QStringLiteral("-");
    }
    return formatBytes(static_cast<quint64>(bytes), style, precision);
}

QString formatBytes(quint64 bytes, ByteUnitStyle style, int precision)
{
    static constexpr const char* kIecUnits[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    static constexpr const char* kShortUnits[] = {"B", "KB", "MB", "GB", "TB"};
    const char* const* units = (style == ByteUnitStyle::Short) ? kShortUnits : kIecUnits;

    if (bytes < 1024ull) {
        return QString::number(bytes) + QLatin1String(" B");
    }

    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }

    const int digits = (precision < 0) ? (unit == 1 ? 1 : 2) : precision;
    return QString::number(value, 'f', digits)
        + QLatin1Char(' ')
        + QLatin1String(units[unit]);
}

QString formatTimestampMs(qint64 modifiedMs, const QString& emptyPlaceholder)
{
    if (modifiedMs < 0) {
        return emptyPlaceholder;
    }
    return QDateTime::fromMSecsSinceEpoch(modifiedMs)
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QString formatTimestampCached(qint64 modifiedMs, const QString& emptyPlaceholder)
{
    if (modifiedMs < 0) {
        return emptyPlaceholder;
    }
    const qint64 sec = modifiedMs / 1000;
    static std::mutex s_mutex;
    static std::unordered_map<qint64, QString> s_cache;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const auto it = s_cache.find(sec);
        if (it != s_cache.end()) {
            return it->second;
        }
    }
    const QString formatted = QDateTime::fromSecsSinceEpoch(sec)
                                  .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        constexpr std::size_t kMaxCachedTimestamps = 2048;
        if (s_cache.size() >= kMaxCachedTimestamps) {
            s_cache.clear();
        }
        s_cache.emplace(sec, formatted);
    }
    return formatted;
}

} // namespace formatutils
