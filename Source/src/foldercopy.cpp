#include "foldercopy.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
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
        QSaveFile replacement(operation.destinationPath);
        QTemporaryFile addition(destinationInfo.dir().filePath(QStringLiteral(".compare-XXXXXX")));
        QFileDevice* destination = operation.createOnly
            ? static_cast<QFileDevice*>(&addition) : static_cast<QFileDevice*>(&replacement);
        if (!(operation.createOnly ? addition.open() : replacement.open(QIODevice::WriteOnly))) {
            result.error = text("无法打开复制目标文件：") + operation.destinationPath;
            return result;
        }

        qint64 remaining = sourceSizes.at(i);
        while (remaining > 0) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                return result;
            }
            const qint64 want = qMin(remaining, blockSize);
            const QByteArray data = source.read(want);
            if (data.size() != want || destination->write(data) != data.size()) {
                result.error = text("复制期间读取或写入失败：") + operation.relativePath;
                return result;
            }
            remaining -= want;
            result.progress.bytesCopied += static_cast<quint64>(want);
            if (onProgress) {
                onProgress(result.progress);
            }
        }

        if (QFileInfo(operation.sourcePath).size() != sourceSizes.at(i)) {
            result.error = text("复制期间源文件大小发生变化：") + operation.sourcePath;
            return result;
        }
        if (beforeCommit && !beforeCommit(&result.error)) return result;
        if (operation.createOnly) {
            if (!addition.flush() || !addition.rename(operation.destinationPath)) {
                result.error = text("无法新建目标文件，请重新预览：") + operation.destinationPath;
                return result;
            }
            addition.setAutoRemove(false);
        } else if (!replacement.commit()) {
            result.error = text("无法原子替换目标文件：") + operation.destinationPath;
            return result;
        }
        QFile::setPermissions(operation.destinationPath, QFileInfo(operation.sourcePath).permissions());
        ++result.progress.filesCopied;
        if (onProgress) {
            onProgress(result.progress);
        }
    }

    result.ok = true;
    return result;
}

} // namespace foldercopy
