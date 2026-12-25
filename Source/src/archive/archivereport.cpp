#include "archivereport.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"

#include <QJsonArray>
#include <QJsonDocument>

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
    if (!result.ok || result.canceled
        || result.authStatus == ArchiveAuthStatus::PasswordRequired
        || result.leftNeedsPassword || result.rightNeedsPassword) {
        return false;
    }
    for (int i = 0; i < result.differences.size(); ++i) {
        if (result.differences.at(i).status != Equal) {
            return false;
        }
    }
    return true;
}

QJsonObject archiveResultJson(const ArchiveCompareResult& result, int maxEntries)
{
    const bool equal = archiveResultEqual(result);
    const int totalEntries = result.differences.size();
    const bool truncated = (maxEntries > 0 && totalEntries > maxEntries);

    QJsonArray entries;
    const auto appendEntry = [&entries](const ArchiveDifference& difference) {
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
    };

    if (truncated) {
        for (int i = 0; i < totalEntries && entries.size() < maxEntries; ++i) {
            if (result.differences.at(i).status != Equal) {
                appendEntry(result.differences.at(i));
            }
        }
        for (int i = 0; i < totalEntries && entries.size() < maxEntries; ++i) {
            if (result.differences.at(i).status == Equal) {
                appendEntry(result.differences.at(i));
            }
        }
    } else {
        for (int i = 0; i < totalEntries; ++i) {
            appendEntry(result.differences.at(i));
        }
    }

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
    json.insert(QStringLiteral("totalEntries"), totalEntries);
    json.insert(QStringLiteral("entriesRetained"), entries.size());
    if (truncated) {
        json.insert(QStringLiteral("entriesTruncated"), true);
    }
    if (result.authStatus != ArchiveAuthStatus::None) {
        QString authKey;
        switch (result.authStatus) {
        case ArchiveAuthStatus::Unlocked:
            authKey = QStringLiteral("unlocked");
            break;
        case ArchiveAuthStatus::PasswordRequired:
            authKey = QStringLiteral("password_required");
            break;
        case ArchiveAuthStatus::WrongPassword:
            authKey = QStringLiteral("wrong_password");
            break;
        case ArchiveAuthStatus::UnsupportedEncryptedFormat:
            authKey = QStringLiteral("unsupported_encrypted_format");
            break;
        case ArchiveAuthStatus::None:
            break;
        }
        if (!authKey.isEmpty()) {
            json.insert(QStringLiteral("authStatus"), authKey);
        }
        json.insert(QStringLiteral("leftNeedsPassword"), result.leftNeedsPassword);
        json.insert(QStringLiteral("rightNeedsPassword"), result.rightNeedsPassword);
    }
    if (!result.error.isEmpty()) {
        json.insert(QStringLiteral("error"), result.error);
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
    return atomicwriter::writeBytes(path, data, error);
}

} // namespace archivecompare
