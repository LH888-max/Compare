#include "archivereport.h"

#include "appversion.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QJsonObject archiveEntryJson(const archivecompare::ArchiveEntry& entry)
{
    QJsonObject json;
    json.insert(QStringLiteral("path"), entry.path);
    json.insert(QStringLiteral("compressedSize"), QString::number(entry.compressedSize));
    json.insert(QStringLiteral("uncompressedSize"), QString::number(entry.uncompressedSize));
    json.insert(QStringLiteral("localHeaderOffset"), QString::number(entry.localHeaderOffset));
    json.insert(QStringLiteral("crc32"), QString::number(entry.crc32));
    json.insert(QStringLiteral("crc32Hex"),
                QStringLiteral("%1").arg(entry.crc32, 8, 16, QLatin1Char('0')).toUpper());
    json.insert(QStringLiteral("dosTimestamp"), QString::number(entry.dosTimestamp));
    json.insert(QStringLiteral("compressionMethod"), entry.compressionMethod);
    json.insert(QStringLiteral("flags"), entry.flags);
    json.insert(QStringLiteral("directory"), entry.directory);
    return json;
}

} // namespace

namespace archivecompare {

bool archiveResultEqual(const ArchiveCompareResult& result)
{
    if (!result.ok || result.canceled) {
        return false;
    }
    for (int i = 0; i < result.differences.size(); ++i) {
        if (result.differences.at(i).status != Equal) {
            return false;
        }
    }
    return true;
}

QJsonObject archiveResultJson(const ArchiveCompareResult& result)
{
    const bool equal = archiveResultEqual(result);
    QJsonObject json;
    json.insert(QStringLiteral("softwareVersion"),
                QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    json.insert(QStringLiteral("status"),
                result.canceled ? QStringLiteral("canceled")
                                : result.ok ? (equal ? QStringLiteral("equal")
                                                     : QStringLiteral("different"))
                                            : QStringLiteral("error"));
    json.insert(QStringLiteral("mode"), QStringLiteral("archive"));
    json.insert(QStringLiteral("equal"), equal);
    json.insert(QStringLiteral("entriesRetained"), result.differences.size());
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
    }
    QJsonArray entries;
    for (int i = 0; i < result.differences.size(); ++i) {
        const ArchiveDifference& difference = result.differences.at(i);
        QJsonObject item;
        item.insert(QStringLiteral("status"), statusName(difference.status));
        item.insert(QStringLiteral("hasLeft"), difference.hasLeft);
        item.insert(QStringLiteral("hasRight"), difference.hasRight);
        if (difference.hasLeft) {
            item.insert(QStringLiteral("left"), archiveEntryJson(difference.left));
        }
        if (difference.hasRight) {
            item.insert(QStringLiteral("right"), archiveEntryJson(difference.right));
        }
        entries.append(item);
    }
    json.insert(QStringLiteral("entries"), entries);
    return json;
}

bool saveArchiveReportJson(const QString& path,
                           const QString& leftPath,
                           const QString& rightPath,
                           const ArchiveCompareResult& result,
                           QString* error)
{
    if (!result.ok || result.canceled) {
        if (error) {
            *error = text("没有可导出的压缩包比较结果。");
        }
        return false;
    }
    QJsonObject json = archiveResultJson(result);
    json.insert(QStringLiteral("leftArchive"), leftPath);
    json.insert(QStringLiteral("rightArchive"), rightPath);
    const QByteArray data = QJsonDocument(json).toJson(QJsonDocument::Indented);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(data) != data.size()
        || !file.commit()) {
        if (error) {
            *error = text("无法保存压缩包 JSON 报告：") + file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace archivecompare
