#include "archivewriter.h"
#include "atomicdocumentwriter.h"

#include "archive.h"
#include "archive_entry.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>

#include <string>

namespace archivewriter {
namespace detail {

namespace {

constexpr quint64 kMaxTarBytes = 256ull * 1024ull * 1024ull;
constexpr qint64 kIoChunk = 64 * 1024;

struct ScopedArchiveRead {
    struct archive* a = nullptr;
    ~ScopedArchiveRead() { if (a) archive_read_free(a); }
};

struct ScopedArchiveWrite {
    struct archive* a = nullptr;
    ~ScopedArchiveWrite() { if (a) archive_write_free(a); }
};

struct ScopedArchiveEntry {
    struct archive_entry* e = nullptr;
    ~ScopedArchiveEntry() { if (e) archive_entry_free(e); }
};

bool isGzipTarPath(const QString& path)
{
    const QString lower = path.trimmed().toLower();
    return lower.endsWith(QStringLiteral(".tar.gz")) || lower.endsWith(QStringLiteral(".tgz"));
}

bool normalizeExistingTarPath(const QString& raw, QString* normalizedOut, bool* isRootDot)
{
    if (isRootDot) *isRootDot = false;
    QString p = raw;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (p.contains(QLatin1Char(':')) || p.contains(QChar(0)) || p.startsWith(QLatin1Char('/'))) {
        return false;
    }
    const QStringList rawParts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList parts;
    parts.reserve(rawParts.size());
    for (const QString& seg : rawParts) {
        if (seg == QLatin1String(".")) continue;
        if (seg == QLatin1String("..")) return false;
        parts.append(seg);
    }
    if (parts.isEmpty()) {
        if (isRootDot) *isRootDot = true;
        return false;
    }
    QString clean = parts.join(QLatin1Char('/'));
    if (p.endsWith(QLatin1Char('/'))) clean.append(QLatin1Char('/'));
    if (normalizedOut) *normalizedOut = clean;
    return true;
}

bool matchesTarDelete(const QString& entryPath, const QString& deleteTarget, bool dirPrefix)
{
    if (entryPath.compare(deleteTarget, Qt::CaseSensitive) == 0) return true;
    if (dirPrefix) {
        QString prefix = deleteTarget;
        if (!prefix.endsWith(QLatin1Char('/'))) prefix.append(QLatin1Char('/'));
        return entryPath.startsWith(prefix, Qt::CaseSensitive);
    }
    return false;
}

QString decodeEntryPath(struct archive_entry* entry)
{
    if (const char* u8 = archive_entry_pathname_utf8(entry)) {
        return QString::fromUtf8(u8);
    }
    if (const wchar_t* wp = archive_entry_pathname_w(entry)) {
        return QString::fromWCharArray(wp);
    }
    if (const char* mb = archive_entry_pathname(entry)) {
        return QString::fromUtf8(mb);
    }
    return QString();
}

struct WriteStreamContext {
    QIODevice* out = nullptr;
    QString error;
};

la_ssize_t writeDeviceCallback(struct archive* /*a*/, void* clientData, const void* buffer, size_t length)
{
    auto* ctx = static_cast<WriteStreamContext*>(clientData);
    if (!ctx || !ctx->out) return -1;
    const qint64 written = ctx->out->write(static_cast<const char*>(buffer), static_cast<qint64>(length));
    if (written != static_cast<qint64>(length)) {
        ctx->error = QStringLiteral("写入 TAR 归档数据失败。");
        return -1;
    }
    return static_cast<la_ssize_t>(written);
}

bool writeNewRegularEntry(struct archive* aw,
                          const QString& entryPath,
                          const QByteArray& payload,
                          qint64 mtimeSec,
                          QString* error)
{
    ScopedArchiveEntry ae;
    ae.e = archive_entry_new();
    if (!ae.e) {
        if (error) *error = QStringLiteral("无法分配 TAR 条目对象。");
        return false;
    }
    const std::wstring wpath = entryPath.toStdWString();
    archive_entry_copy_pathname_w(ae.e, wpath.c_str());
    archive_entry_set_filetype(ae.e, AE_IFREG);
    archive_entry_set_perm(ae.e, 0644);
    archive_entry_set_size(ae.e, static_cast<la_int64_t>(payload.size()));
    if (mtimeSec > 0) {
        archive_entry_set_mtime(ae.e, static_cast<time_t>(mtimeSec), 0);
    }
    if (archive_write_header(aw, ae.e) != ARCHIVE_OK) {
        const char* raw = archive_error_string(aw);
        if (error) *error = QStringLiteral("写入 TAR 条目头失败：") + (raw ? QString::fromUtf8(raw) : entryPath);
        return false;
    }
    if (!payload.isEmpty()) {
        const la_ssize_t written = archive_write_data(
            aw, payload.constData(), static_cast<size_t>(payload.size()));
        if (written != static_cast<la_ssize_t>(payload.size())) {
            const char* raw = archive_error_string(aw);
            if (error) *error = QStringLiteral("写入 TAR 条目数据失败：") + (raw ? QString::fromUtf8(raw) : entryPath);
            return false;
        }
    }
    return true;
}

} // namespace

bool isTarArchivePath(const QString& archivePath)
{
    const QString lower = archivePath.trimmed().toLower();
    return lower.endsWith(QStringLiteral(".tar"))
           || lower.endsWith(QStringLiteral(".tar.gz"))
           || lower.endsWith(QStringLiteral(".tgz"));
}

bool modifyTarArchive(const QString& archivePath,
                      const QVector<WriteOperation>& operations,
                      QString* error)
{
    if (operations.isEmpty()) return true;

    struct PreparedPut {
        QString path;
        QByteArray payload;
        qint64 mtimeSec = 0;
    };
    struct PreparedDel {
        QString path;
        bool dirPrefix = false;
    };
    QVector<PreparedPut> puts;
    QVector<PreparedDel> dels;
    QHash<QString, int> putIndexByPath;
    quint64 totalPreparedPutBytes = 0;

    for (const WriteOperation& op : operations) {
        QString norm;
        if (!validateEntryPath(op.entryPath, &norm, error)) return false;
        if (op.kind == WriteOperation::DeletePath) {
            dels.append({norm, op.deleteDirectoryPrefix || norm.endsWith(QLatin1Char('/'))});
            continue;
        }
        PreparedPut put;
        put.path = norm;
        if (op.kind == WriteOperation::PutFile) {
            QFile f(op.localSourcePath);
            if (!f.open(QIODevice::ReadOnly)) {
                if (error) *error = QStringLiteral("无法读取要添加的本地文件：") + op.localSourcePath;
                return false;
            }
            const quint64 fileSz = static_cast<quint64>(qMax<qint64>(0, f.size()));
            if (fileSz > kMaxTarBytes || fileSz > kMaxTarBytes - totalPreparedPutBytes) {
                if (error) *error = QStringLiteral("待写入 TAR 归档总体积超过 256 MiB 上限。");
                return false;
            }
            put.payload = f.read(static_cast<qint64>(kMaxTarBytes - totalPreparedPutBytes) + 1);
            if (static_cast<quint64>(put.payload.size()) > kMaxTarBytes - totalPreparedPutBytes) {
                if (error) *error = QStringLiteral("待写入 TAR 归档总体积超过 256 MiB 上限。");
                return false;
            }
            const QDateTime dt = op.modifiedUtc.isValid()
                ? op.modifiedUtc.toUTC()
                : QFileInfo(op.localSourcePath).lastModified().toUTC();
            put.mtimeSec = dt.toSecsSinceEpoch();
        } else {
            if (static_cast<quint64>(op.payload.size()) > kMaxTarBytes
                || static_cast<quint64>(op.payload.size()) > kMaxTarBytes - totalPreparedPutBytes) {
                if (error) *error = QStringLiteral("待写入 TAR 归档总体积超过 256 MiB 上限。");
                return false;
            }
            put.payload = op.payload;
            put.mtimeSec = (op.modifiedUtc.isValid() ? op.modifiedUtc.toUTC() : QDateTime::currentDateTimeUtc())
                               .toSecsSinceEpoch();
        }
        if (putIndexByPath.contains(norm)) {
            const int prevIdx = putIndexByPath.value(norm);
            const quint64 prevSz = static_cast<quint64>(puts.at(prevIdx).payload.size());
            if (totalPreparedPutBytes >= prevSz) totalPreparedPutBytes -= prevSz;
            totalPreparedPutBytes += static_cast<quint64>(put.payload.size());
            puts[prevIdx] = std::move(put);
        } else {
            totalPreparedPutBytes += static_cast<quint64>(put.payload.size());
            putIndexByPath.insert(norm, puts.size());
            puts.append(std::move(put));
        }
    }

    const bool exists = QFileInfo::exists(archivePath);
    atomicwriter::FileSnapshot snap;
    if (exists) {
        if (!atomicwriter::captureSnapshot(archivePath, &snap)) {
            if (error) *error = QStringLiteral("无法读取目标归档文件快照：") + archivePath;
            return false;
        }
        if (static_cast<quint64>(QFileInfo(archivePath).size()) > kMaxTarBytes) {
            if (error) *error = QStringLiteral("目标 TAR 归档超过 256 MiB 写入上限。");
            return false;
        }
    }

    const bool gzip = isGzipTarPath(archivePath);
    const auto writer = [&](QIODevice& out, QString* writeErr) -> bool {
        ScopedArchiveWrite aw;
        aw.a = archive_write_new();
        if (!aw.a) {
            if (writeErr) *writeErr = QStringLiteral("无法初始化 TAR 写入引擎。");
            return false;
        }
        if (gzip) {
            if (archive_write_add_filter_gzip(aw.a) != ARCHIVE_OK) {
                if (writeErr) *writeErr = QStringLiteral("无法初始化 GZIP 压缩过滤器。");
                return false;
            }
        }
        if (archive_write_set_format_pax_restricted(aw.a) != ARCHIVE_OK) {
            if (writeErr) *writeErr = QStringLiteral("无法配置 PAX TAR 输出格式。");
            return false;
        }
        WriteStreamContext ctx;
        ctx.out = &out;
        if (archive_write_open(aw.a, &ctx, nullptr, &writeDeviceCallback, nullptr) != ARCHIVE_OK) {
            if (writeErr) *writeErr = QStringLiteral("无法打开 TAR 输出流。");
            return false;
        }

        quint64 totalWrittenPayload = 0;
        if (exists) {
            ScopedArchiveRead ar;
            ar.a = archive_read_new();
            if (!ar.a) {
                if (writeErr) *writeErr = QStringLiteral("无法初始化 TAR 读取引擎。");
                return false;
            }
            archive_read_support_filter_all(ar.a);
            archive_read_support_format_tar(ar.a);
            archive_read_set_options(ar.a, "hdrcharset=UTF-8");
            const std::wstring wsrc = QDir::toNativeSeparators(archivePath).toStdWString();
            if (archive_read_open_filename_w(ar.a, wsrc.c_str(), static_cast<size_t>(kIoChunk)) != ARCHIVE_OK) {
                const char* raw = archive_error_string(ar.a);
                if (writeErr) {
                    *writeErr = QStringLiteral("无法读取目标 TAR 归档：")
                        + (raw ? QString::fromUtf8(raw) : archivePath);
                }
                return false;
            }

            QByteArray ioBuf(static_cast<int>(kIoChunk), Qt::Uninitialized);
            struct archive_entry* srcEntry = nullptr;
            while (true) {
                const int rc = archive_read_next_header(ar.a, &srcEntry);
                if (rc == ARCHIVE_EOF) break;
                if (rc == ARCHIVE_RETRY) continue;
                if (rc != ARCHIVE_OK && rc != ARCHIVE_WARN) {
                    const char* raw = archive_error_string(ar.a);
                    if (writeErr) {
                        *writeErr = QStringLiteral("目标 TAR 归档已损坏或无法解析：")
                            + (raw ? QString::fromUtf8(raw) : archivePath);
                    }
                    return false;
                }

                const QString rawName = decodeEntryPath(srcEntry);
                bool isRootDot = false;
                QString norm;
                if (!normalizeExistingTarPath(rawName, &norm, &isRootDot)) {
                    if (isRootDot) {
                        norm = QStringLiteral(".");
                    } else {
                        if (writeErr) {
                            *writeErr = QStringLiteral("TAR 归档包含不安全路径条目，已中止修改以防数据损坏：")
                                + rawName;
                        }
                        return false;
                    }
                }

                bool drop = putIndexByPath.contains(norm);
                if (!drop) {
                    for (const PreparedDel& d : dels) {
                        if (matchesTarDelete(norm, d.path, d.dirPrefix)) {
                            drop = true;
                            break;
                        }
                    }
                }
                if (drop) {
                    archive_read_data_skip(ar.a);
                    continue;
                }

                if (archive_write_header(aw.a, srcEntry) != ARCHIVE_OK) {
                    const char* raw = archive_error_string(aw.a);
                    if (writeErr) {
                        *writeErr = !ctx.error.isEmpty()
                            ? ctx.error
                            : (QStringLiteral("复制 TAR 条目头失败：") + (raw ? QString::fromUtf8(raw) : rawName));
                    }
                    return false;
                }

                if (archive_entry_filetype(srcEntry) == AE_IFREG) {
                    while (true) {
                        const la_ssize_t n = archive_read_data(
                            ar.a, ioBuf.data(), static_cast<size_t>(ioBuf.size()));
                        if (n < 0) {
                            if (writeErr) *writeErr = QStringLiteral("读取 TAR 条目数据失败：") + rawName;
                            return false;
                        }
                        if (n == 0) break;
                        const quint64 chunk = static_cast<quint64>(n);
                        if (totalWrittenPayload > kMaxTarBytes || chunk > kMaxTarBytes - totalWrittenPayload) {
                            if (writeErr) *writeErr = QStringLiteral("输出 TAR 归档体积超过 256 MiB 上限。");
                            return false;
                        }
                        totalWrittenPayload += chunk;
                        if (archive_write_data(aw.a, ioBuf.constData(), static_cast<size_t>(n)) != n) {
                            if (writeErr) {
                                *writeErr = !ctx.error.isEmpty()
                                    ? ctx.error
                                    : QStringLiteral("写出 TAR 条目数据失败：") + rawName;
                            }
                            return false;
                        }
                    }
                }
            }
        }

        for (const PreparedPut& put : puts) {
            const quint64 sz = static_cast<quint64>(put.payload.size());
            if (totalWrittenPayload > kMaxTarBytes || sz > kMaxTarBytes - totalWrittenPayload) {
                if (writeErr) *writeErr = QStringLiteral("输出 TAR 归档体积超过 256 MiB 上限。");
                return false;
            }
            totalWrittenPayload += sz;
            if (!writeNewRegularEntry(aw.a, put.path, put.payload, put.mtimeSec, writeErr)) {
                return false;
            }
        }

        if (archive_write_close(aw.a) != ARCHIVE_OK) {
            const char* raw = archive_error_string(aw.a);
            if (writeErr) {
                *writeErr = !ctx.error.isEmpty()
                    ? ctx.error
                    : (QStringLiteral("完成 TAR 归档写入失败：") + (raw ? QString::fromUtf8(raw) : archivePath));
            }
            return false;
        }
        return true;
    };

    return atomicwriter::writeStream(archivePath, writer, exists ? &snap : nullptr, error);
}

} // namespace detail
} // namespace archivewriter
