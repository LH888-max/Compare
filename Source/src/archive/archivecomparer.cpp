#include "archivecomparer.h"
#include "archivecomparer_internal.h"
#include "i18n.h"

#include <QDate>
#include <QDateTime>
#include <QFileInfo>
#include <QTime>
#include <QTimeZone>

#include <algorithm>
#include <utility>

using archivecompare::detail::extractLibArchiveEntry;
using archivecompare::detail::isZipArchivePathOrMagic;
using archivecompare::detail::readLibArchiveBoundedEntries;
using archivecompare::detail::readLibArchiveEntries;

namespace {

bool entryEqual(const archivecompare::ArchiveEntry& left,
                const archivecompare::ArchiveEntry& right,
                const archivecompare::ArchiveCompareOptions& options,
                bool leftLocked,
                bool rightLocked)
{
    if (!left.directory && !right.directory
        && ((leftLocked && archivecompare::isEntryEncrypted(left))
            || (rightLocked && archivecompare::isEntryEncrypted(right)))) {
        // Encrypted entries whose data was skipped (no password) cannot be verified equal.
        return false;
    }
    bool timeEqual = true;
    if (options.compareTimestamps) {
        const qint64 leftMs = left.modifiedMs >= 0
            ? left.modifiedMs
            : archivecompare::dosTimestampToMs(left.dosTimestamp);
        const qint64 rightMs = right.modifiedMs >= 0
            ? right.modifiedMs
            : archivecompare::dosTimestampToMs(right.dosTimestamp);
        if (leftMs >= 0 || rightMs >= 0) {
            timeEqual = (leftMs == rightMs);
        } else {
            timeEqual = (left.dosTimestamp == right.dosTimestamp);
        }
    }
    return left.directory == right.directory
        && left.uncompressedSize == right.uncompressedSize
        && left.crc32 == right.crc32
        && timeEqual;
}

} // namespace

namespace archivecompare {

ArchiveEntry::ArchiveEntry()
    : compressedSize(0),
      uncompressedSize(0),
      localHeaderOffset(0),
      crc32(0),
      dosTimestamp(0),
      modifiedMs(-1),
      compressionMethod(0),
      flags(0),
      directory(false)
{
}

ArchiveDifference::ArchiveDifference()
    : status(Equal),
      hasLeft(false),
      hasRight(false)
{
}

ArchiveCompareOptions::ArchiveCompareOptions()
    : compareTimestamps(false)
{
}

ArchiveProgress::ArchiveProgress()
    : entriesTotal(0),
      entriesProcessed(0)
{
}

ArchiveCompareResult::ArchiveCompareResult()
    : ok(false),
      canceled(false),
      authStatus(ArchiveAuthStatus::None),
      leftNeedsPassword(false),
      rightNeedsPassword(false)
{
}

QString statusName(DifferenceStatus status)
{
    switch (status) {
    case Equal:
        return i18n::tr("相同");
    case Different:
        return i18n::tr("不同");
    case LeftOnly:
        return i18n::tr("仅左侧");
    case RightOnly:
        return i18n::tr("仅右侧");
    }
    return QString();
}

QString archiveFormatName(const QString& path)
{
    const QString lower = QFileInfo(path).fileName().toLower();
    if (lower.isEmpty()) return QString();
    if (lower.endsWith(QLatin1String(".tar.gz")) || lower.endsWith(QLatin1String(".tgz"))) {
        return QStringLiteral("TAR.GZ");
    }
    if (lower.endsWith(QLatin1String(".tar.bz2")) || lower.endsWith(QLatin1String(".tbz2"))) {
        return QStringLiteral("TAR.BZ2");
    }
    if (lower.endsWith(QLatin1String(".tar.xz")) || lower.endsWith(QLatin1String(".txz"))) {
        return QStringLiteral("TAR.XZ");
    }
    if (lower.endsWith(QLatin1String(".tar.zst")) || lower.endsWith(QLatin1String(".tzst"))) {
        return QStringLiteral("TAR.ZST");
    }
    if (lower.endsWith(QLatin1String(".tar.lz4"))) {
        return QStringLiteral("TAR.LZ4");
    }
    if (lower.endsWith(QLatin1String(".tar"))) return QStringLiteral("TAR");
    if (lower.endsWith(QLatin1String(".gz"))) return QStringLiteral("GZ");
    if (lower.endsWith(QLatin1String(".zst"))) return QStringLiteral("ZST");
    if (lower.endsWith(QLatin1String(".lz4"))) return QStringLiteral("LZ4");
    if (lower.endsWith(QLatin1String(".7z"))) return QStringLiteral("7z");
    if (lower.endsWith(QLatin1String(".rar"))) return QStringLiteral("RAR");
    if (isZipArchivePathOrMagic(path)) return QStringLiteral("ZIP");
    return QStringLiteral("Archive");
}

QString compressionMethodName(quint16 method)
{
    switch (method) {
    case 0: return QStringLiteral("Store");
    case 1: return QStringLiteral("Shrink");
    case 6: return QStringLiteral("Implode");
    case 8: return QStringLiteral("Deflate");
    case 9: return QStringLiteral("Deflate64");
    case 12: return QStringLiteral("BZip2");
    case 14: return QStringLiteral("LZMA");
    case 20:
    case 93: return QStringLiteral("Zstd");
    case 95: return QStringLiteral("XZ");
    case 98: return QStringLiteral("PPMd");
    case 99: return QStringLiteral("AES");
    default: return i18n::tr("方法 #%1").arg(method);
    }
}

bool isSupportedArchivePath(const QString& path)
{
    const QString lower = path.toLower();
    return lower.endsWith(QLatin1String(".zip"))
        || lower.endsWith(QLatin1String(".tar"))
        || lower.endsWith(QLatin1String(".tgz"))
        || lower.endsWith(QLatin1String(".tar.gz"))
        || lower.endsWith(QLatin1String(".tbz2"))
        || lower.endsWith(QLatin1String(".tar.bz2"))
        || lower.endsWith(QLatin1String(".txz"))
        || lower.endsWith(QLatin1String(".tar.xz"))
        || lower.endsWith(QLatin1String(".tzst"))
        || lower.endsWith(QLatin1String(".tar.zst"))
        || lower.endsWith(QLatin1String(".tar.lz4"))
        || lower.endsWith(QLatin1String(".gz"))
        || lower.endsWith(QLatin1String(".zst"))
        || lower.endsWith(QLatin1String(".lz4"))
        || lower.endsWith(QLatin1String(".7z"))
        || lower.endsWith(QLatin1String(".rar"));
}

bool isEntryEncrypted(const ArchiveEntry& entry)
{
    return (entry.flags & 0x0001u) != 0;
}

qint64 dosTimestampToMs(quint32 dosTimestamp)
{
    if (dosTimestamp == 0) {
        return -1;
    }
    const quint16 dosDate = static_cast<quint16>((dosTimestamp >> 16) & 0xffffu);
    const quint16 dosTime = static_cast<quint16>(dosTimestamp & 0xffffu);
    const int year = 1980 + ((dosDate >> 9) & 0x7f);
    const int month = (dosDate >> 5) & 0x0f;
    const int day = dosDate & 0x1f;
    const int hour = (dosTime >> 11) & 0x1f;
    const int minute = (dosTime >> 5) & 0x3f;
    const int second = (dosTime & 0x1f) * 2;
    const QDate date(year, month, day);
    const QTime time(hour, minute, second);
    if (!date.isValid() || !time.isValid()) {
        return -1;
    }
    // ZIP DOS timestamps are stored in local wall-clock time per APPNOTE.TXT.
    return QDateTime(date, time, QTimeZone::systemTimeZone()).toMSecsSinceEpoch();
}

bool listArchiveEntries(const QString& archivePath,
                        QVector<ArchiveEntry>* entries,
                        QString* error,
                        CancelCallback shouldCancel,
                        bool* canceled,
                        const QString& passphrase,
                        PassphraseCallback passphraseCallback,
                        ArchiveAuthStatus* authStatusOut)
{
    if (authStatusOut) *authStatusOut = ArchiveAuthStatus::None;
    if (!entries) {
        if (error) *error = i18n::tr("归档条目输出目标为空。");
        return false;
    }
    entries->clear();
    bool localCanceled = false;
    QString localError;
    const bool ok = readLibArchiveEntries(archivePath,
                                          i18n::tr("读取归档条目"),
                                          entries,
                                          &localError,
                                          shouldCancel,
                                          ProgressCallback(),
                                          &localCanceled,
                                          passphrase,
                                          passphraseCallback,
                                          authStatusOut);
    if (canceled) *canceled = localCanceled;
    if (!ok) {
        if (error) *error = localError;
        return false;
    }
    return true;
}

bool listArchiveEntryMetadata(const QString& archivePath,
                              QVector<ArchiveEntry>* entries,
                              QString* error,
                              CancelCallback shouldCancel,
                              bool* canceled,
                              ArchiveAuthStatus* authStatusOut)
{
    if (authStatusOut) *authStatusOut = ArchiveAuthStatus::None;
    if (!entries) {
        if (error) *error = i18n::tr("归档条目输出目标为空。");
        return false;
    }
    entries->clear();
    bool localCanceled = false;
    QString localError;
    const bool ok = readLibArchiveEntries(archivePath,
                                          i18n::tr("读取归档结构"),
                                          entries,
                                          &localError,
                                          shouldCancel,
                                          ProgressCallback(),
                                          &localCanceled,
                                          QString(),
                                          PassphraseCallback(),
                                          authStatusOut,
                                          false);
    if (canceled) *canceled = localCanceled;
    if (!ok) {
        if (error) *error = localError;
        return false;
    }
    return true;
}

ArchiveCompareResult compareArchives(const QString& leftPath,
                                     const QString& rightPath,
                                     const ArchiveCompareOptions& options,
                                     CancelCallback shouldCancel,
                                     ProgressCallback onProgress)
{
    ArchiveCompareResult result;
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    if (!leftInfo.exists() || !leftInfo.isFile()
        || !rightInfo.exists() || !rightInfo.isFile()) {
        result.error = i18n::tr("左侧或右侧压缩包文件不存在。");
        return result;
    }

    QVector<ArchiveEntry> left;
    QVector<ArchiveEntry> right;
    bool canceled = false;
    ArchiveAuthStatus leftAuth = ArchiveAuthStatus::None;
    ArchiveAuthStatus rightAuth = ArchiveAuthStatus::None;
    if (!readLibArchiveEntries(leftPath,
                               i18n::tr("读取左侧目录"),
                               &left,
                               &result.error,
                               shouldCancel,
                               onProgress,
                               &canceled,
                               options.leftPassphrase,
                               options.passphraseCallback,
                               &leftAuth)) {
        result.canceled = canceled;
        result.authStatus = leftAuth;
        result.leftNeedsPassword = (leftAuth == ArchiveAuthStatus::PasswordRequired
                                    || leftAuth == ArchiveAuthStatus::WrongPassword);
        return result;
    }
    if (!readLibArchiveEntries(rightPath,
                               i18n::tr("读取右侧目录"),
                               &right,
                               &result.error,
                               shouldCancel,
                               onProgress,
                               &canceled,
                               options.rightPassphrase,
                               options.passphraseCallback,
                               &rightAuth)) {
        result.canceled = canceled;
        result.authStatus = rightAuth;
        result.rightNeedsPassword = (rightAuth == ArchiveAuthStatus::PasswordRequired
                                     || rightAuth == ArchiveAuthStatus::WrongPassword);
        return result;
    }

    result.leftNeedsPassword = (leftAuth == ArchiveAuthStatus::PasswordRequired);
    result.rightNeedsPassword = (rightAuth == ArchiveAuthStatus::PasswordRequired);
    if (result.leftNeedsPassword || result.rightNeedsPassword) {
        result.authStatus = ArchiveAuthStatus::PasswordRequired;
    } else if (leftAuth == ArchiveAuthStatus::Unlocked || rightAuth == ArchiveAuthStatus::Unlocked) {
        result.authStatus = ArchiveAuthStatus::Unlocked;
    }

    std::stable_sort(left.begin(), left.end(), [](const ArchiveEntry& a, const ArchiveEntry& b) {
        return a.path < b.path;
    });
    std::stable_sort(right.begin(), right.end(), [](const ArchiveEntry& a, const ArchiveEntry& b) {
        return a.path < b.path;
    });

    ArchiveProgress progress;
    progress.phase = i18n::tr("合并比较");
    progress.entriesTotal = static_cast<quint64>(left.size())
        + static_cast<quint64>(right.size());
    result.differences.reserve(qMax(left.size(), right.size()));
    int leftIndex = 0;
    int rightIndex = 0;
    while (leftIndex < left.size() || rightIndex < right.size()) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        ArchiveDifference difference;
        if (rightIndex >= right.size()
            || (leftIndex < left.size()
                && left.at(leftIndex).path < right.at(rightIndex).path)) {
            difference.status = LeftOnly;
            difference.hasLeft = true;
            difference.left = std::move(left[leftIndex++]);
        } else if (leftIndex >= left.size()
                   || right.at(rightIndex).path < left.at(leftIndex).path) {
            difference.status = RightOnly;
            difference.hasRight = true;
            difference.right = std::move(right[rightIndex++]);
        } else {
            difference.hasLeft = true;
            difference.hasRight = true;
            difference.left = std::move(left[leftIndex++]);
            difference.right = std::move(right[rightIndex++]);
            difference.status = entryEqual(difference.left, difference.right, options,
                                           result.leftNeedsPassword, result.rightNeedsPassword)
                ? Equal
                : Different;
        }
        result.differences.append(std::move(difference));
        progress.entriesProcessed = static_cast<quint64>(leftIndex)
            + static_cast<quint64>(rightIndex);
        if (onProgress && (progress.entriesProcessed % 256 == 0
                           || progress.entriesProcessed == progress.entriesTotal)) {
            onProgress(progress);
        }
    }
    left.clear();
    left.squeeze();
    right.clear();
    right.squeeze();
    result.ok = true;
    return result;
}

bool extractEntry(const QString& archivePath,
                  const QString& entryPath,
                  const QString& outputPath,
                  quint64 maxBytes,
                  QString* error,
                  const QString& passphrase,
                  PassphraseCallback passphraseCallback,
                  ArchiveAuthStatus* authStatusOut)
{
    if (authStatusOut) *authStatusOut = ArchiveAuthStatus::None;
    if (archivePath.isEmpty() || entryPath.isEmpty() || outputPath.isEmpty()) {
        if (error) *error = i18n::tr("压缩包或条目路径为空。");
        return false;
    }
    return extractLibArchiveEntry(archivePath,
                                  entryPath,
                                  outputPath,
                                  maxBytes,
                                  error,
                                  passphrase,
                                  passphraseCallback,
                                  authStatusOut);
}

bool readBoundedZipEntries(const QString& zipPath,
                           const QStringList& entryPaths,
                           quint64 maxEntryBytes,
                           QHash<QString, BoundedZipReadItem>* resultsOut,
                           QString* error,
                           quint64 maxTotalBytes)
{
    if (!resultsOut) {
        if (error) *error = i18n::tr("读取输出参数无效。");
        return false;
    }
    return readLibArchiveBoundedEntries(zipPath,
                                        entryPaths,
                                        maxEntryBytes,
                                        resultsOut,
                                        error,
                                        maxTotalBytes);
}

} // namespace archivecompare
