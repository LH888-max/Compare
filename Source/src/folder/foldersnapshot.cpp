#include "foldercomparer_internal.h"
#include "atomicdocumentwriter.h"
#include "folderwinfs.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtZlib/zlib.h>

namespace {

inline uLong calcFileCrc32(uLong crc, const Bytef* buf, uInt len)
{
    return crc32(crc, buf, len);
}
#ifdef crc32
#undef crc32
#endif

constexpr qint64 kMaxSnapshotBytes = 64ll * 1024ll * 1024ll;
constexpr int kMaxSnapshotEntries = 500000;

} // namespace

namespace foldercompare {

namespace detail {

bool addSnapshotEntries(const QString& snapshotPath,
                        bool left,
                        const FolderCompareOptions& options,
                        ScannedBatch* outBatch,
                        FolderCompareResult* result,
                        CancelCallback shouldCancel,
                        ProgressCallback onProgress)
{
    Q_UNUSED(left);
    if (outBatch) {
        outBatch->clear();
    }
    QVector<SnapshotEntry> entries;
    QString err;
    if (!loadFolderSnapshot(snapshotPath, &entries, &err)) {
        result->error = err;
        return false;
    }
    if (outBatch) {
        outBatch->items.reserve(entries.size());
        outBatch->extras.reserve(entries.size());
    }
    for (const SnapshotEntry& se : entries) {
        if (shouldCancel && shouldCancel()) {
            result->canceled = true;
            return false;
        }
        if (se.isDirectory) {
            if (!options.compareEmptyDirs) {
                continue;
            }
            const QString cleanRel = QDir::cleanPath(QDir::fromNativeSeparators(se.relativePath));
            if (!shouldInclude(options, cleanRel)) {
                continue;
            }
            const QString relDir = cleanRel.endsWith(QLatin1Char('/'))
                ? cleanRel
                : (cleanRel + QLatin1Char('/'));
            if (outBatch) {
                ScannedItem item;
                item.relativePath = relDir;
                item.flags = ScanIsDirectory | ScanIsVirtual;
                item.extraIdx = outBatch->extras.size();
                ScannedItemExtra ex;
                ex.virtualPath = snapshotPath + QLatin1Char('#') + relDir;
                outBatch->extras.append(std::move(ex));
                outBatch->items.append(std::move(item));
            }
            continue;
        }
        const QString cleanRel = QDir::cleanPath(QDir::fromNativeSeparators(se.relativePath));
        if (!shouldInclude(options, cleanRel)) {
            continue;
        }
        if (outBatch) {
            ScannedItem item;
            item.relativePath = cleanRel;
            item.size = se.size;
            item.modifiedMs = se.modifiedMs;
            item.flags = ScanIsVirtual | ScanHasCrc;
            item.extraIdx = outBatch->extras.size();
            ScannedItemExtra ex;
            ex.virtualPath = snapshotPath + QLatin1Char('#') + cleanRel;
            ex.crc32 = se.crc32;
            outBatch->extras.append(std::move(ex));
            outBatch->items.append(std::move(item));
        }
        ++result->progress.filesProcessed;
        if (onProgress) {
            onProgress(result->progress);
        }
    }
    return true;
}

} // namespace detail

bool isSnapshotPath(const QString& path)
{
    if (!path.toLower().endsWith(QLatin1String(".bfcsnap"))) {
        return false;
    }
    const QFileInfo info(path);
    return info.exists() && info.isFile();
}

bool computeFileCrc32(const QString& filePath,
                      quint32* crcOut,
                      QString* error,
                      CancelCallback shouldCancel)
{
    if (!crcOut) {
        if (error) *error = QStringLiteral("CRC32 输出指针为空。");
        return false;
    }
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取文件以计算校验和：%1").arg(filePath);
        return false;
    }
    uLong crc = calcFileCrc32(0L, Z_NULL, 0);
    QByteArray buffer(64 * 1024, Qt::Uninitialized);
    while (!file.atEnd()) {
        if (shouldCancel && shouldCancel()) {
            if (error) *error = QStringLiteral("已取消计算校验和。");
            return false;
        }
        const qint64 readLen = file.read(buffer.data(), buffer.size());
        if (readLen < 0) {
            if (error) *error = QStringLiteral("读取文件失败：%1").arg(filePath);
            return false;
        }
        if (readLen == 0) {
            break;
        }
        crc = calcFileCrc32(crc,
                            reinterpret_cast<const Bytef*>(buffer.constData()),
                            static_cast<uInt>(readLen));
    }
    *crcOut = static_cast<quint32>(crc);
    return true;
}

bool saveFolderSnapshot(const QString& rootDir,
                        const QString& snapshotPath,
                        const FolderCompareOptions& options,
                        QString* error,
                        CancelCallback shouldCancel)
{
    const QFileInfo rootInfo(rootDir);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        if (error) *error = QStringLiteral("目录不存在，无法生成快照：%1").arg(rootDir);
        return false;
    }
    if (snapshotPath.isEmpty()) {
        if (error) *error = QStringLiteral("快照保存路径为空。");
        return false;
    }

    const QString cleanRoot = QDir::fromNativeSeparators(QDir::cleanPath(rootInfo.absoluteFilePath()));

    struct PendingDir {
        QString absPath;
        QString relPrefix;
    };
    QVector<PendingDir> stack;
    stack.append(PendingDir{cleanRoot, QString()});
    QVector<winfs::RawDirEntry> rawChildren;

    QJsonArray arr;
    int count = 0;
    while (!stack.isEmpty()) {
        if (shouldCancel && shouldCancel()) {
            if (error) *error = QStringLiteral("已取消生成目录快照。");
            return false;
        }
        const PendingDir cur = stack.takeLast();
        if (!winfs::enumerateDirectory(cur.absPath, &rawChildren)) {
            continue;
        }
        int visibleCount = 0;
        for (const winfs::RawDirEntry& raw : std::as_const(rawChildren)) {
            if (shouldCancel && shouldCancel()) {
                if (error) *error = QStringLiteral("已取消生成目录快照。");
                return false;
            }
            if (!options.includeHidden && raw.isHidden) {
                continue;
            }
            ++visibleCount;
            const QString rel = cur.relPrefix.isEmpty()
                ? raw.name
                : (cur.relPrefix + QLatin1Char('/') + raw.name);
            const QString absPath = cur.absPath.endsWith(QLatin1Char('/'))
                ? (cur.absPath + raw.name)
                : (cur.absPath + QLatin1Char('/') + raw.name);
            const bool isLink = raw.isReparsePoint && isReparseLinkKind(raw.linkKind);
            if (raw.isDirectory) {
                if (isLink || shouldExcludeDirectory(options, rel)) {
                    continue;
                }
                stack.append(PendingDir{absPath, rel});
                continue;
            }
            if (isLink) {
                continue;
            }
            if (!detail::shouldInclude(options, rel)) {
                continue;
            }
            if (count >= kMaxSnapshotEntries) {
                if (error) *error = QStringLiteral("目录条目超过快照安全上限（500000 项）。");
                return false;
            }
            quint32 crc = 0;
            QString crcErr;
            if (!computeFileCrc32(absPath, &crc, &crcErr, shouldCancel)) {
                if (error) *error = crcErr;
                return false;
            }
            QJsonObject obj;
            obj.insert(QStringLiteral("relativePath"), rel);
            obj.insert(QStringLiteral("size"), QString::number(raw.size));
            obj.insert(QStringLiteral("modifiedMs"), QString::number(raw.modifiedMs));
            obj.insert(QStringLiteral("crc32"), QString::number(crc));
            obj.insert(QStringLiteral("isDirectory"), false);
            arr.append(obj);
            ++count;
        }
        if (options.compareEmptyDirs && visibleCount == 0 && !cur.relPrefix.isEmpty()
            && detail::shouldInclude(options, cur.relPrefix)) {
            QJsonObject obj;
            obj.insert(QStringLiteral("relativePath"), cur.relPrefix + QLatin1Char('/'));
            obj.insert(QStringLiteral("size"), QStringLiteral("0"));
            obj.insert(QStringLiteral("modifiedMs"), QStringLiteral("-1"));
            obj.insert(QStringLiteral("crc32"), QStringLiteral("0"));
            obj.insert(QStringLiteral("isDirectory"), true);
            arr.append(obj);
        }
    }

    QJsonObject docObj;
    docObj.insert(QStringLiteral("format"), QStringLiteral("compare-folder-snapshot"));
    docObj.insert(QStringLiteral("version"), 1);
    docObj.insert(QStringLiteral("createdUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    docObj.insert(QStringLiteral("rootPath"), rootInfo.absoluteFilePath());
    docObj.insert(QStringLiteral("entries"), arr);

    const QByteArray payload = QJsonDocument(docObj).toJson(QJsonDocument::Compact);
    if (!QDir().mkpath(QFileInfo(snapshotPath).absolutePath())) {
        if (error) *error = QStringLiteral("无法创建快照保存目录：%1").arg(QFileInfo(snapshotPath).absolutePath());
        return false;
    }
    QString writeErr;
    if (!atomicwriter::writeBytes(snapshotPath, payload, &writeErr)) {
        if (error) *error = QStringLiteral("无法保存快照文件：%1（%2）").arg(snapshotPath, writeErr);
        return false;
    }
    return true;
}

bool loadFolderSnapshot(const QString& snapshotPath,
                        QVector<SnapshotEntry>* entries,
                        QString* error)
{
    if (!entries) {
        if (error) *error = QStringLiteral("快照条目输出目标为空。");
        return false;
    }
    entries->clear();
    const QFileInfo info(snapshotPath);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = QStringLiteral("目录快照文件不存在：%1").arg(snapshotPath);
        return false;
    }
    if (info.size() <= 0 || info.size() > kMaxSnapshotBytes) {
        if (error) *error = QStringLiteral("目录快照文件为空或超过 64 MiB 安全上限：%1").arg(snapshotPath);
        return false;
    }
    QByteArray raw;
    QString readErr;
    if (!atomicwriter::readBoundedFile(snapshotPath, kMaxSnapshotBytes, &raw, &readErr)) {
        if (error) *error = readErr.isEmpty() ? QStringLiteral("无法打开目录快照文件：%1").arg(snapshotPath) : readErr;
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("目录快照格式无效：%1").arg(parseErr.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1String("compare-folder-snapshot")
        || root.value(QStringLiteral("version")).toInt() != 1
        || !root.value(QStringLiteral("entries")).isArray()) {
        if (error) *error = QStringLiteral("不支持的目录快照格式或版本。");
        return false;
    }
    const QJsonArray arr = root.value(QStringLiteral("entries")).toArray();
    if (arr.size() > kMaxSnapshotEntries) {
        if (error) *error = QStringLiteral("目录快照条目超过安全上限。");
        return false;
    }
    entries->reserve(arr.size());
    for (const QJsonValue& val : arr) {
        const QJsonObject item = val.toObject();
        const QString rel = item.value(QStringLiteral("relativePath")).toString();
        if (!detail::isSafeRelativePath(rel)) {
            if (error) *error = QStringLiteral("目录快照包含非法相对路径：%1").arg(rel);
            return false;
        }
        SnapshotEntry se;
        se.relativePath = rel;
        bool okSize = false;
        se.size = item.value(QStringLiteral("size")).toString().toLongLong(&okSize);
        if (!okSize || se.size < 0) se.size = 0;
        bool okMs = false;
        se.modifiedMs = item.value(QStringLiteral("modifiedMs")).toString().toLongLong(&okMs);
        if (!okMs) se.modifiedMs = -1;
        bool okCrc = false;
        se.crc32 = item.value(QStringLiteral("crc32")).toString().toUInt(&okCrc);
        if (!okCrc) se.crc32 = 0;
        se.isDirectory = item.value(QStringLiteral("isDirectory")).toBool(false);
        entries->append(se);
    }
    return true;
}

} // namespace foldercompare
