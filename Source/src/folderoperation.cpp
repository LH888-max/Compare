#include "folderoperation.h"
#include "folderoperation_internal.h"

#include "atomicdocumentwriter.h"
#include "foldercopy.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QRandomGenerator>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#undef CopyFile
#undef MoveFile
#undef DeleteFile
#undef CreateDirectory
#endif

using folderoperation::detail::absoluteCleanPath;
using folderoperation::detail::canonicalRoots;
using folderoperation::detail::checkTarget;
using folderoperation::detail::operationAlreadyCommitted;
using folderoperation::detail::text;
using folderoperation::detail::validateOperation;

namespace {

const qint64 kMaximumJournalBytes = 32ll * 1024ll * 1024ll;
const int kMaximumJournalOperations = 100000;
const qint64 kJournalSaveIntervalMs = 250;
const int kJournalSaveIntervalOps = 64;

QString typeKey(folderoperation::OperationType type)
{
    switch (type) {
    case folderoperation::CopyFile: return QStringLiteral("copy");
    case folderoperation::MoveFile: return QStringLiteral("move");
    case folderoperation::DeleteFile: return QStringLiteral("delete");
    case folderoperation::RenameFile: return QStringLiteral("rename");
    case folderoperation::CreateDirectory: return QStringLiteral("mkdir");
    case folderoperation::DeleteDirectory: return QStringLiteral("rmdir");
    }
    return QString();
}

bool parseType(const QString& value, folderoperation::OperationType* type)
{
    if (value == QStringLiteral("copy")) *type = folderoperation::CopyFile;
    else if (value == QStringLiteral("move")) *type = folderoperation::MoveFile;
    else if (value == QStringLiteral("delete")) *type = folderoperation::DeleteFile;
    else if (value == QStringLiteral("rename")) *type = folderoperation::RenameFile;
    else if (value == QStringLiteral("mkdir")) *type = folderoperation::CreateDirectory;
    else if (value == QStringLiteral("rmdir")) *type = folderoperation::DeleteDirectory;
    else return false;
    return true;
}

QString stateKey(folderoperation::OperationState state)
{
    switch (state) {
    case folderoperation::Pending: return QStringLiteral("pending");
    case folderoperation::Completed: return QStringLiteral("completed");
    case folderoperation::Failed: return QStringLiteral("failed");
    }
    return QString();
}

bool parseState(const QString& value, folderoperation::OperationState* state)
{
    if (value == QStringLiteral("pending")) *state = folderoperation::Pending;
    else if (value == QStringLiteral("completed")) *state = folderoperation::Completed;
    else if (value == QStringLiteral("failed")) *state = folderoperation::Failed;
    else return false;
    return true;
}

bool renameFilePreservingCase(const QString& sourcePath, const QString& destinationPath)
{
    const QString srcClean = absoluteCleanPath(sourcePath);
    const QString dstClean = absoluteCleanPath(destinationPath);
    const bool caseOnly = srcClean.compare(dstClean, Qt::CaseInsensitive) == 0
        && srcClean != dstClean;
    if (!caseOnly) {
        return QFile::rename(sourcePath, destinationPath);
    }
#ifdef Q_OS_WIN
    const QString nativeSrc = QDir::toNativeSeparators(srcClean);
    const QString nativeDst = QDir::toNativeSeparators(dstClean);
    if (MoveFileExW(reinterpret_cast<LPCWSTR>(nativeSrc.utf16()),
                    reinterpret_cast<LPCWSTR>(nativeDst.utf16()),
                    0) != 0) {
        return true;
    }
#endif
    const QString tempPath = srcClean
        + QStringLiteral(".compare-rename-")
        + QString::number(QRandomGenerator::global()->generate64(), 16)
        + QStringLiteral(".tmp");
    if (!QFile::rename(sourcePath, tempPath)) {
        return false;
    }
    if (!QFile::rename(tempPath, destinationPath)) {
        QFile::rename(tempPath, sourcePath);
        return false;
    }
    return true;
}

bool backupExistingFile(const QString& targetPath,
                        const QString& relativePath,
                        const folderoperation::Plan* plan,
                        QString* error)
{
    if (!plan || !plan->backupBeforeOverwrite) {
        return true;
    }
    const QFileInfo targetInfo(targetPath);
    if (!targetInfo.exists() || !targetInfo.isFile()) {
        return true;
    }
    QString baseDir = plan->backupRootDir.trimmed();
    if (baseDir.isEmpty()) {
        const QString leftCanon = QDir::cleanPath(QFileInfo(plan->leftRoot).absoluteFilePath());
        const QString rightCanon = QDir::cleanPath(QFileInfo(plan->rightRoot).absoluteFilePath());
        const QString absTarget = QDir::cleanPath(targetInfo.absoluteFilePath());
        const auto isInside = [](const QString& path, const QString& root) {
            if (root.isEmpty()) return false;
            if (path.compare(root, Qt::CaseInsensitive) == 0) return true;
            const QString prefix = root.endsWith(QLatin1Char('/'))
                ? root : (root + QLatin1Char('/'));
            return path.startsWith(prefix, Qt::CaseInsensitive);
        };
        if (isInside(absTarget, rightCanon)) {
            baseDir = QDir(rightCanon).filePath(QStringLiteral(".compare_backup"));
        } else if (isInside(absTarget, leftCanon)) {
            baseDir = QDir(leftCanon).filePath(QStringLiteral(".compare_backup"));
        } else {
            baseDir = QDir(targetInfo.absolutePath()).filePath(QStringLiteral(".compare_backup"));
        }
    }
    const QString stamp = plan->backupStamp.isEmpty()
        ? QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"))
        : plan->backupStamp;
    const QString cleanRel = QDir::cleanPath(QDir::fromNativeSeparators(relativePath));
    const QString safeRel = cleanRel.isEmpty() ? targetInfo.fileName() : cleanRel;
    const QString backupPath = QDir(QDir(baseDir).filePath(stamp)).filePath(safeRel);
    if (!QDir().mkpath(QFileInfo(backupPath).absolutePath())) {
        *error = text("无法创建版本备份目录：") + QFileInfo(backupPath).absolutePath();
        return false;
    }
    QFile src(targetPath);
    if (!src.open(QIODevice::ReadOnly)) {
        *error = text("覆盖前备份失败，无法读取原文件：") + targetPath;
        return false;
    }
    QString writeErr;
    const bool ok = atomicwriter::writeStream(
        backupPath,
        [&src, &backupPath](QIODevice& dst, QString* streamErr) {
            QByteArray buf(256 * 1024, Qt::Uninitialized);
            while (!src.atEnd()) {
                const qint64 n = src.read(buf.data(), buf.size());
                if (n < 0 || (n > 0 && dst.write(buf.constData(), n) != n)) {
                    if (streamErr) *streamErr = text("覆盖前备份失败，写入中断：") + backupPath;
                    return false;
                }
            }
            return true;
        },
        nullptr,
        &writeErr);
    if (!ok) {
        *error = text("覆盖前备份失败：") + writeErr;
        return false;
    }
    return true;
}

bool executeOne(folderoperation::Operation* operationPtr,
                folderoperation::Plan* plan,
                const QString& journalFilePath,
                qint64 blockSize,
                folderoperation::CancelCallback shouldCancel,
                folderoperation::Progress* progress,
                folderoperation::ProgressCallback onProgress,
                folderoperation::DeleteCallback deleteFile,
                QString* error,
                bool* canceled)
{
    folderoperation::Operation& operation = *operationPtr;
    if (operation.type == folderoperation::CreateDirectory) {
        if (!QDir().mkpath(operation.destinationPath)) {
            *error = text("无法创建文件夹：") + operation.destinationPath;
            return false;
        }
        return true;
    }
    if (operation.type == folderoperation::DeleteDirectory) {
        const bool removed = deleteFile
            ? deleteFile(operation.sourcePath)
            : QFile::moveToTrash(operation.sourcePath);
        if (!removed) {
            *error = text("无法将空文件夹移入回收站：") + operation.sourcePath;
            return false;
        }
        return true;
    }
    if (operation.type == folderoperation::DeleteFile) {
        if (!backupExistingFile(operation.sourcePath, operation.relativePath, plan, error)) {
            return false;
        }
        const bool removed = deleteFile
            ? deleteFile(operation.sourcePath)
            : QFile::moveToTrash(operation.sourcePath);
        if (!removed) {
            *error = text("无法将文件移入回收站：") + operation.sourcePath;
            return false;
        }
        return true;
    }
    if (operation.type == folderoperation::RenameFile) {
        if (!renameFilePreservingCase(operation.sourcePath, operation.destinationPath)) {
            *error = text("无法重命名文件：") + operation.sourcePath;
            return false;
        }
        return true;
    }

    if (!backupExistingFile(operation.destinationPath, operation.relativePath, plan, error)) {
        return false;
    }

    QString moveStagedSource;
    if (operation.type == folderoperation::MoveFile) {
        const QFileInfo sourceInfo(operation.sourcePath);
        moveStagedSource = sourceInfo.absoluteFilePath()
            + QStringLiteral(".compare-move-")
            + QString::number(QRandomGenerator::global()->generate64(), 16)
            + QStringLiteral(".pending");
        operation.stagedSourcePath = moveStagedSource;
        if (!journalFilePath.isEmpty() && plan) {
            QString journalError;
            if (!folderoperation::savePlan(journalFilePath, *plan, &journalError)) {
                operation.stagedSourcePath.clear();
                *error = journalError;
                return false;
            }
        }
        if (!QFile::rename(operation.sourcePath, moveStagedSource)) {
            operation.stagedSourcePath.clear();
            *error = text("无法锁定移动源文件，已保留源文件：") + operation.sourcePath;
            return false;
        }
    }

    foldercopy::CopyOperation copy;
    copy.sourcePath = moveStagedSource.isEmpty() ? operation.sourcePath : moveStagedSource;
    copy.destinationPath = operation.destinationPath;
    copy.createOnly = operation.targetSize == -1;
    copy.relativePath = operation.relativePath;
    const quint64 bytesBefore = progress->bytesCompleted;
    const foldercopy::CopyResult copyResult = foldercopy::copyFilesAtomically(
        QVector<foldercopy::CopyOperation>() << copy,
        blockSize,
        shouldCancel,
        [progress, bytesBefore, onProgress](const foldercopy::CopyProgress& value) {
            progress->bytesCompleted = bytesBefore + value.bytesCopied;
            if (onProgress) onProgress(*progress);
        }, [&operation](QString* reason) { return checkTarget(operation, reason); });
    if (copyResult.canceled) {
        if (!moveStagedSource.isEmpty() && !QFileInfo::exists(operation.sourcePath)) {
            if (QFile::rename(moveStagedSource, operation.sourcePath)) {
                operation.stagedSourcePath.clear();
            }
        }
        *canceled = true;
        return false;
    }
    if (!copyResult.ok) {
        QString rollbackNote;
        if (!moveStagedSource.isEmpty() && !QFileInfo::exists(operation.sourcePath)) {
            if (QFile::rename(moveStagedSource, operation.sourcePath)) {
                operation.stagedSourcePath.clear();
            } else {
                rollbackNote = text("；源文件仍暂存于 ") + moveStagedSource;
            }
        }
        *error = copyResult.error + rollbackNote;
        return false;
    }
    progress->bytesCompleted = bytesBefore + static_cast<quint64>(operation.expectedSize);
    if (operation.type == folderoperation::MoveFile) {
        // The source was atomically detached before copying. If another process
        // recreated the original path during the copy, never remove that file.
        if (QFileInfo::exists(operation.sourcePath)) {
            *error = text("移动期间源文件路径被替换，已保留新源文件：")
                + operation.sourcePath;
            return false;
        }
        if (moveStagedSource.isEmpty() || !QFile::remove(moveStagedSource)) {
            *error = text("目标文件已写入，但无法清理移动源文件：") + operation.sourcePath;
            return false;
        }
        operation.stagedSourcePath.clear();
    }
    return true;
}

} // namespace

namespace folderoperation {

Operation::Operation()
    : type(CopyFile),
      state(Pending),
      expectedSize(-1),
      expectedModifiedMs(-1)
{
}

Plan::Plan()
    : formatVersion(2),
      backupBeforeOverwrite(false)
{
}

Progress::Progress()
    : operationsTotal(0),
      operationsCompleted(0),
      bytesTotal(0),
      bytesCompleted(0)
{
}

Result::Result()
    : ok(false),
      canceled(false),
      failedIndex(-1)
{
}

QString operationName(OperationType type)
{
    switch (type) {
    case CopyFile: return text("复制");
    case MoveFile: return text("移动");
    case DeleteFile: return text("删除");
    case RenameFile: return text("重命名");
    case CreateDirectory: return text("创建文件夹");
    case DeleteDirectory: return text("删除文件夹");
    }
    return QString();
}

QString journalPath(const QString& leftRoot, const QString& rightRoot)
{
    QString leftKey = absoluteCleanPath(leftRoot);
    QString rightKey = absoluteCleanPath(rightRoot);
#ifdef Q_OS_WIN
    leftKey = leftKey.toCaseFolded();
    rightKey = rightKey.toCaseFolded();
#endif
    const QByteArray key = (leftKey + QChar::Null + rightKey).toUtf8();
    const QString name = QString::fromLatin1(
        QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex().left(20));
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("operation-journals/") + name + QStringLiteral(".json"));
}

int pendingOperationCount(const Plan& plan)
{
    int count = 0;
    for (const Operation& operation : plan.operations) {
        if (operation.state != Completed) ++count;
    }
    return count;
}

bool preparePlan(Plan* plan, QString* error)
{
    if (!plan || plan->operations.isEmpty()) {
        if (error) *error = text("文件操作计划为空。");
        return false;
    }
    QString left;
    QString right;
    if (!canonicalRoots(*plan, &left, &right, error)) {
        return false;
    }
    for (int i = 0; i < plan->operations.size(); ++i) {
        Operation& operation = plan->operations[i];
        const QFileInfo source(operation.sourcePath);
        if (operation.expectedSize < 0 && source.exists()) operation.expectedSize = source.size();
        if (operation.expectedModifiedMs < 0 && source.exists())
            operation.expectedModifiedMs = source.lastModified().toMSecsSinceEpoch();
        operation.state = Pending;
        operation.error.clear();
        if (!validateOperation(operation, left, right, error)
            || !checkTarget(operation, error, &operation)) {
            return false;
        }
    }
    return true;
}

bool savePlan(const QString& path, const Plan& plan, QString* error)
{
    if (plan.operations.size() > kMaximumJournalOperations) {
        if (error) *error = text("文件操作恢复记录条目超过 100000 项安全上限：") + path;
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error) *error = text("无法创建恢复记录目录：") + QFileInfo(path).absolutePath();
        return false;
    }
    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), plan.formatVersion);
    root.insert(QStringLiteral("leftRoot"), plan.leftRoot);
    root.insert(QStringLiteral("rightRoot"), plan.rightRoot);
    if (plan.backupBeforeOverwrite) {
        root.insert(QStringLiteral("backupBeforeOverwrite"), true);
        if (!plan.backupRootDir.isEmpty()) {
            root.insert(QStringLiteral("backupRootDir"), plan.backupRootDir);
        }
        if (!plan.backupStamp.isEmpty()) {
            root.insert(QStringLiteral("backupStamp"), plan.backupStamp);
        }
    }
    root.insert(QStringLiteral("updatedAt"),
                QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    QJsonArray operations;
    for (const Operation& operation : plan.operations) {
        QJsonObject item;
        item.insert(QStringLiteral("type"), typeKey(operation.type));
        item.insert(QStringLiteral("state"), stateKey(operation.state));
        item.insert(QStringLiteral("sourcePath"), operation.sourcePath);
        item.insert(QStringLiteral("destinationPath"), operation.destinationPath);
        item.insert(QStringLiteral("relativePath"), operation.relativePath);
        item.insert(QStringLiteral("expectedSize"), QString::number(operation.expectedSize));
        item.insert(QStringLiteral("expectedModifiedMs"),
                    QString::number(operation.expectedModifiedMs));
        item.insert(QStringLiteral("targetSize"), QString::number(operation.targetSize));
        item.insert(QStringLiteral("targetModifiedMs"), QString::number(operation.targetModifiedMs));
        item.insert(QStringLiteral("targetId"), operation.targetId);
        if (!operation.stagedSourcePath.isEmpty()) {
            item.insert(QStringLiteral("stagedSourcePath"), operation.stagedSourcePath);
        }
        item.insert(QStringLiteral("error"), operation.error);
        operations.append(item);
    }
    root.insert(QStringLiteral("operations"), operations);

    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (data.size() > kMaximumJournalBytes) {
        if (error) *error = text("文件操作恢复记录超过 32 MiB 安全上限：") + path;
        return false;
    }
    QString writeErr;
    if (!atomicwriter::writeBytes(path, data, &writeErr)) {
        if (error) *error = text("无法保存文件操作恢复记录：") + path;
        return false;
    }
    return true;
}

bool loadPlan(const QString& path, Plan* plan, QString* error)
{
    if (!plan) {
        if (error) *error = text("文件操作恢复目标为空。");
        return false;
    }
    const QFileInfo fileInfo(path);
    if (!fileInfo.exists() || fileInfo.size() < 0
        || fileInfo.size() > kMaximumJournalBytes) {
        if (error) *error = text("文件操作恢复记录不存在或超过 32 MiB 安全上限：") + path;
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法读取文件操作恢复记录：") + path;
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) *error = text("文件操作恢复记录格式无效：") + parseError.errorString();
        return false;
    }
    const QJsonObject root = document.object();
    const int version = root.value(QStringLiteral("formatVersion")).toInt();
    if (version != 2
        || !root.value(QStringLiteral("operations")).isArray()) {
        if (error) *error = text("不支持此文件操作恢复记录版本。");
        return false;
    }
    Plan loaded;
    loaded.formatVersion = version;
    loaded.leftRoot = root.value(QStringLiteral("leftRoot")).toString();
    loaded.rightRoot = root.value(QStringLiteral("rightRoot")).toString();
    loaded.backupBeforeOverwrite = root.value(QStringLiteral("backupBeforeOverwrite")).toBool(false);
    loaded.backupRootDir = root.value(QStringLiteral("backupRootDir")).toString();
    loaded.backupStamp = root.value(QStringLiteral("backupStamp")).toString();
    const QJsonArray operations = root.value(QStringLiteral("operations")).toArray();
    if (operations.size() > kMaximumJournalOperations) {
        if (error) *error = text("文件操作恢复记录条目超过 100000 项安全上限：") + path;
        return false;
    }
    for (const QJsonValue& value : operations) {
        const QJsonObject item = value.toObject();
        Operation operation;
        if (!parseType(item.value(QStringLiteral("type")).toString(), &operation.type)
            || !parseState(item.value(QStringLiteral("state")).toString(),
                           &operation.state)) {
            if (error) *error = text("文件操作恢复记录包含未知动作或状态。");
            return false;
        }
        operation.sourcePath = item.value(QStringLiteral("sourcePath")).toString();
        operation.destinationPath = item.value(QStringLiteral("destinationPath")).toString();
        operation.relativePath = item.value(QStringLiteral("relativePath")).toString();
        bool sizeOk = false;
        bool modifiedOk = false;
        operation.expectedSize = item.value(QStringLiteral("expectedSize"))
            .toString().toLongLong(&sizeOk);
        operation.expectedModifiedMs = item.value(QStringLiteral("expectedModifiedMs"))
            .toString().toLongLong(&modifiedOk);
        bool targetOk = false;
        bool timeOk = false;
        operation.targetSize = item.value(QStringLiteral("targetSize")).toString().toLongLong(&targetOk);
        operation.targetModifiedMs = item.value(QStringLiteral("targetModifiedMs")).toString().toLongLong(&timeOk);
        operation.targetId = item.value(QStringLiteral("targetId")).toString();
        operation.stagedSourcePath = item.value(QStringLiteral("stagedSourcePath")).toString();
        if (!targetOk || !timeOk || operation.targetSize < -2) {
            if (error) *error = text("恢复记录中的目标状态无效，请重新预览。");
            return false;
        }
        operation.error = item.value(QStringLiteral("error")).toString();
        if (!sizeOk || !modifiedOk || operation.sourcePath.isEmpty()
            || operation.relativePath.isEmpty()) {
            if (error) *error = text("文件操作恢复记录缺少必要字段。");
            return false;
        }
        loaded.operations.append(operation);
    }
    if (loaded.operations.isEmpty()) {
        if (error) *error = text("文件操作恢复记录没有待处理项。");
        return false;
    }
    *plan = loaded;
    return true;
}

bool discardPlan(const QString& path, QString* error)
{
    if (!QFileInfo::exists(path) || QFile::remove(path)) {
        return true;
    }
    if (error) *error = text("无法删除文件操作恢复记录：") + path;
    return false;
}

Result executePlan(Plan* plan,
                   const QString& path,
                   qint64 blockSize,
                   ContinueCallback waitUntilReady,
                   CancelCallback shouldCancel,
                   ProgressCallback onProgress,
                   DeleteCallback deleteFile)
{
    Result result;
    if (!plan || plan->operations.isEmpty()) {
        result.error = text("文件操作计划为空。");
        return result;
    }
    if (blockSize <= 0) {
        result.error = text("文件操作块大小必须大于 0。");
        return result;
    }
    QString left;
    QString right;
    if (!canonicalRoots(*plan, &left, &right, &result.error)) {
        return result;
    }

    if (plan->backupBeforeOverwrite && plan->backupStamp.isEmpty()) {
        plan->backupStamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    }
    result.progress.operationsTotal = static_cast<quint64>(plan->operations.size());
    for (const Operation& operation : plan->operations) {
        if (operation.state == Completed) {
            ++result.progress.operationsCompleted;
            if (operation.type == CopyFile || operation.type == MoveFile) {
                result.progress.bytesCompleted += static_cast<quint64>(
                    qMax<qint64>(0, operation.expectedSize));
            }
        }
        if (operation.type == CopyFile || operation.type == MoveFile) {
            result.progress.bytesTotal += static_cast<quint64>(
                qMax<qint64>(0, operation.expectedSize));
        }
    }

    QElapsedTimer saveTimer;
    saveTimer.start();
    int unsavedCompletedOps = 0;
    const auto flushJournalIfDirty = [&]() {
        if (!path.isEmpty() && unsavedCompletedOps > 0) {
            QString saveError;
            savePlan(path, *plan, &saveError);
            unsavedCompletedOps = 0;
            saveTimer.restart();
        }
    };

    for (int i = 0; i < plan->operations.size(); ++i) {
        Operation& operation = plan->operations[i];
        if (operation.state == Completed) {
            continue;
        }
        if ((shouldCancel && shouldCancel())
            || (waitUntilReady && !waitUntilReady())) {
            flushJournalIfDirty();
            result.canceled = true;
            result.progress.currentPath = operation.relativePath;
            return result;
        }
        if (operation.type == MoveFile
            && !operation.stagedSourcePath.isEmpty()
            && !QFileInfo::exists(operation.sourcePath)
            && QFileInfo::exists(operation.stagedSourcePath)) {
            if (QFile::rename(operation.stagedSourcePath, operation.sourcePath)) {
                operation.stagedSourcePath.clear();
                ++unsavedCompletedOps;
            }
        }
        if (operationAlreadyCommitted(operation)) {
            operation.state = Completed;
            operation.error.clear();
            operation.stagedSourcePath.clear();
            ++result.progress.operationsCompleted;
            ++unsavedCompletedOps;
            if (!path.isEmpty()
                && (unsavedCompletedOps >= kJournalSaveIntervalOps
                    || saveTimer.elapsed() >= kJournalSaveIntervalMs)) {
                if (!savePlan(path, *plan, &result.error)) {
                    result.failedIndex = i;
                    return result;
                }
                unsavedCompletedOps = 0;
                saveTimer.restart();
            }
            continue;
        }
        if (!validateOperation(operation, left, right, &result.error)
            || !checkTarget(operation, &result.error)) {
            operation.state = Failed;
            operation.error = result.error;
            result.failedIndex = i;
            if (!path.isEmpty()) {
                QString saveError;
                if (!savePlan(path, *plan, &saveError)) {
                    result.error += text("；同时无法更新恢复记录：") + saveError;
                }
            }
            return result;
        }

        operation.state = Pending;
        operation.error.clear();
        result.progress.currentPath = operation.relativePath;
        result.progress.currentAction = operationName(operation.type);
        if (onProgress) onProgress(result.progress);
        bool canceled = false;
        QString operationError;
        if (!executeOne(&operation,
                        plan,
                        path,
                        blockSize,
                        shouldCancel,
                        &result.progress,
                        onProgress,
                        deleteFile,
                        &operationError,
                        &canceled)) {
            if (canceled) {
                if (!path.isEmpty()) {
                    QString saveError;
                    savePlan(path, *plan, &saveError);
                }
                result.canceled = true;
                return result;
            }
            operation.state = Failed;
            operation.error = operationError;
            result.failedIndex = i;
            result.error = operationError;
            if (!path.isEmpty()) {
                QString saveError;
                if (!savePlan(path, *plan, &saveError)) {
                    result.error += text("；同时无法更新恢复记录：") + saveError;
                }
            }
            return result;
        }

        operation.state = Completed;
        operation.error.clear();
        ++result.progress.operationsCompleted;
        if (onProgress) onProgress(result.progress);
        ++unsavedCompletedOps;
        if (!path.isEmpty()
            && (unsavedCompletedOps >= kJournalSaveIntervalOps
                || saveTimer.elapsed() >= kJournalSaveIntervalMs)) {
            if (!savePlan(path, *plan, &result.error)) {
                result.failedIndex = i;
                return result;
            }
            unsavedCompletedOps = 0;
            saveTimer.restart();
        }
    }

    if (!path.isEmpty() && !discardPlan(path, &result.error)) {
        return result;
    }
    result.ok = true;
    return result;
}

} // namespace folderoperation
