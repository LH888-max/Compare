#include "foldercopy.h"

#include "atomicdocumentwriter.h"
#include "folderwinfs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QTemporaryFile>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool samePath(const QString& sourcePath, const QString& destinationPath)
{
    const QFileInfo sourceInfo(sourcePath);
    const QFileInfo destinationInfo(destinationPath);
    const QString source = QDir::cleanPath(sourceInfo.canonicalFilePath().isEmpty()
                                                ? sourceInfo.absoluteFilePath()
                                                : sourceInfo.canonicalFilePath());
    const QString destination = QDir::cleanPath(destinationInfo.canonicalFilePath().isEmpty()
                                                     ? destinationInfo.absoluteFilePath()
                                                     : destinationInfo.canonicalFilePath());
    return source.compare(destination, Qt::CaseInsensitive) == 0;
}

} // namespace

namespace foldercopy {

CopyProgress::CopyProgress()
    : filesTotal(0),
      filesCopied(0),
      bytesTotal(0),
      bytesCopied(0)
{
}

CopyResult::CopyResult()
    : ok(false),
      canceled(false)
{
}

CopyResult copyFilesAtomically(const QVector<CopyOperation>& operations,
                               qint64 blockSize,
                               CancelCallback shouldCancel,
                               ProgressCallback onProgress,
                               std::function<bool(QString*)> beforeCommit)
{
    CopyResult result;
    if (operations.isEmpty()) {
        result.error = text("没有可复制的文件。");
        return result;
    }
    if (blockSize <= 0) {
        result.error = text("复制块大小必须大于 0。");
        return result;
    }

    result.progress.filesTotal = static_cast<quint64>(operations.size());
    QVector<qint64> sourceSizes;
    sourceSizes.reserve(operations.size());
    for (int i = 0; i < operations.size(); ++i) {
        const CopyOperation& operation = operations.at(i);
        const QFileInfo sourceInfo(operation.sourcePath);
        if (!sourceInfo.exists() || !sourceInfo.isFile() || sourceInfo.size() < 0) {
            result.error = text("复制源文件不存在或无法读取：") + operation.sourcePath;
            return result;
        }
        if (operation.destinationPath.trimmed().isEmpty()
            || samePath(operation.sourcePath, operation.destinationPath)) {
            result.error = text("复制目标无效或与源文件相同：") + operation.destinationPath;
            return result;
        }
        sourceSizes.append(sourceInfo.size());
        result.progress.bytesTotal += static_cast<quint64>(sourceInfo.size());
    }

    for (int i = 0; i < operations.size(); ++i) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }

        const CopyOperation& operation = operations.at(i);
        result.progress.currentPath = operation.relativePath.isEmpty()
            ? operation.sourcePath
            : operation.relativePath;
        const QFileInfo destinationInfo(operation.destinationPath);
        if (!QDir().mkpath(destinationInfo.absolutePath())) {
            result.error = text("无法创建目标目录：") + destinationInfo.absolutePath();
            return result;
        }

        QFile source(operation.sourcePath);
        if (!source.open(QIODevice::ReadOnly)) {
            result.error = text("无法打开复制源文件：") + operation.sourcePath;
            return result;
        }
        const auto streamCopyTo = [&](QIODevice& destination, QString* copyErr) -> bool {
            qint64 remaining = sourceSizes.at(i);
            while (remaining > 0) {
                if (shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    return false;
                }
                const qint64 want = qMin(remaining, blockSize);
                const QByteArray data = source.read(want);
                if (data.size() != want || destination.write(data) != data.size()) {
                    if (copyErr) *copyErr = text("复制期间读取或写入失败：") + operation.relativePath;
                    return false;
                }
                remaining -= want;
                result.progress.bytesCopied += static_cast<quint64>(want);
                if (onProgress) onProgress(result.progress);
            }
            if (QFileInfo(operation.sourcePath).size() != sourceSizes.at(i)) {
                if (copyErr) *copyErr = text("复制期间源文件大小发生变化：") + operation.sourcePath;
                return false;
            }
            if (beforeCommit && !beforeCommit(copyErr)) return false;
            return true;
        };

        if (operation.createOnly) {
            QTemporaryFile addition(destinationInfo.dir().filePath(QStringLiteral(".compare-XXXXXX")));
            if (!addition.open()) {
                result.error = text("无法打开复制目标文件：") + operation.destinationPath;
                return result;
            }
            if (!streamCopyTo(addition, &result.error)) {
                return result;
            }
            if (!addition.flush() || !addition.rename(operation.destinationPath)) {
                result.error = text("无法新建目标文件，请重新预览：") + operation.destinationPath;
                return result;
            }
            addition.setAutoRemove(false);
        } else {
            QString writeErr;
            if (!atomicwriter::writeStream(operation.destinationPath, streamCopyTo, nullptr, &writeErr)) {
                if (!result.canceled) {
                    result.error = writeErr.isEmpty()
                        ? (text("无法替换目标文件：") + operation.destinationPath)
                        : writeErr;
                }
                return result;
            }
        }
        QFile::setPermissions(operation.destinationPath, QFileInfo(operation.sourcePath).permissions());
        foldercompare::winfs::preserveNtfsAttributes(operation.sourcePath, operation.destinationPath);
        ++result.progress.filesCopied;
        if (onProgress) {
            onProgress(result.progress);
        }
    }

    result.ok = true;
    return result;
}

} // namespace foldercopy
