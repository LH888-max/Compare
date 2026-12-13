#include "folderoperation_internal.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#undef CopyFile
#undef MoveFile
#undef DeleteFile
#undef CreateDirectory
#else
#include <sys/stat.h>
#endif

namespace folderoperation {
namespace detail {

namespace {

Qt::CaseSensitivity pathCaseSensitivity()
{
#ifdef Q_OS_WIN
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

bool pathIsInside(const QString& path, const QString& root)
{
    const QString cleanPath = QDir::fromNativeSeparators(QDir::cleanPath(path));
    const QString cleanRoot = QDir::fromNativeSeparators(QDir::cleanPath(root));
    if (cleanPath.isEmpty() || cleanRoot.isEmpty()) {
        return false;
    }
    if (cleanPath.compare(cleanRoot, pathCaseSensitivity()) == 0) {
        return true;
    }
    const QString prefix = cleanRoot.endsWith(QLatin1Char('/'))
        ? cleanRoot
        : (cleanRoot + QLatin1Char('/'));
    return cleanPath.startsWith(prefix, pathCaseSensitivity());
}

bool unsupportedLink(const QFileInfo& info)
{
    return info.isSymLink() || info.isSymbolicLink() || info.isJunction();
}

QString fileId(const QFileInfo& info)
{
#ifdef Q_OS_WIN
    const auto path = info.filesystemAbsoluteFilePath();
    HANDLE handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION data{};
    const bool ok = GetFileInformationByHandle(handle, &data);
    CloseHandle(handle);
    if (ok) return QStringLiteral("%1:%2:%3:%4:%5").arg(data.dwVolumeSerialNumber)
        .arg(data.nFileIndexHigh).arg(data.nFileIndexLow)
        .arg(data.ftLastWriteTime.dwHighDateTime).arg(data.ftLastWriteTime.dwLowDateTime);
#else
    struct stat data;
    if (::stat(QFile::encodeName(info.absoluteFilePath()).constData(), &data) == 0)
        return QStringLiteral("%1:%2").arg(quint64(data.st_dev)).arg(quint64(data.st_ino));
#endif
    return {};
}

bool canonicalRoot(const QString& path, QString* canonical, QString* error)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isDir()) {
        if (error) *error = text("文件操作根目录不存在：") + path;
        return false;
    }
    if (unsupportedLink(info)) {
        if (error) *error = text("文件操作不支持符号链接或 Junction 根目录：") + path;
        return false;
    }
    *canonical = QDir::cleanPath(info.canonicalFilePath());
    if (canonical->isEmpty()) {
        if (error) *error = text("无法解析文件操作根目录：") + path;
        return false;
    }
    return true;
}

bool existingAncestorIsInside(const QString& path,
                              const QString& canonicalRootPath,
                              QString* error)
{
    QString ancestor = QFileInfo(path).absolutePath();
    for (;;) {
        const QFileInfo info(ancestor);
        if (info.exists()) {
            if (unsupportedLink(info)) {
                if (error) *error = text("目标路径经过符号链接或 Junction：") + ancestor;
                return false;
            }
            const QString canonical = QDir::cleanPath(info.canonicalFilePath());
            if (canonical.isEmpty() || !pathIsInside(canonical, canonicalRootPath)) {
                if (error) *error = text("目标路径超出允许的文件夹：") + path;
                return false;
            }
            return true;
        }
        const QString parent = QFileInfo(ancestor).absolutePath();
        if (parent == ancestor) {
            if (error) *error = text("无法解析目标路径：") + path;
            return false;
        }
        ancestor = parent;
    }
}

bool validateRelativePath(const QString& relativePath, QString* error)
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(relativePath));
    if (clean.isEmpty() || clean == QStringLiteral(".") || QDir::isAbsolutePath(clean)
        || clean == QStringLiteral("..") || clean.startsWith(QStringLiteral("../"))) {
        if (error) *error = text("文件操作的相对路径无效：") + relativePath;
        return false;
    }
    return true;
}

bool pathMatchesEitherRoot(const QString& path,
                           const QString& left,
                           const QString& right)
{
    return pathIsInside(path, left) || pathIsInside(path, right);
}

} // namespace

QString absoluteCleanPath(const QString& path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool checkTarget(const Operation& op, QString* error, Operation* snapshot)
{
    if (op.type != CopyFile && op.type != MoveFile) return true;
    const QFileInfo info(op.destinationPath);
    const qint64 size = info.exists() ? info.size() : -1;
    const qint64 modified = size >= 0 ? info.lastModified().toMSecsSinceEpoch() : -1;
    const QString id = size >= 0 ? fileId(info) : QString();
    if ((!snapshot && (op.targetSize == -2 || (op.targetSize >= 0 && op.targetId.isEmpty())))
        || unsupportedLink(info) || (size >= 0 && (!info.isFile() || id.isEmpty()))
        || (op.targetSize != -2 && size != op.targetSize)
        || (op.targetModifiedMs != -1 && modified != op.targetModifiedMs)
        || (!op.targetId.isEmpty() && id != op.targetId)) {
        if (error) *error = text("目标文件发生变化或无法核对，请重新比较并预览：") + op.destinationPath;
        return false;
    }
    if (snapshot) {
        snapshot->targetSize = size;
        snapshot->targetModifiedMs = modified;
        snapshot->targetId = id;
    }
    return true;
}

bool canonicalRoots(const Plan& plan,
                    QString* left,
                    QString* right,
                    QString* error)
{
    if (!canonicalRoot(plan.leftRoot, left, error)
        || !canonicalRoot(plan.rightRoot, right, error)) {
        return false;
    }
    if (pathIsInside(*left, *right) || pathIsInside(*right, *left)) {
        if (error) {
            *error = text("左右文件夹不能相同，也不能互相包含：")
                + plan.leftRoot + text(" ↔ ") + plan.rightRoot;
        }
        return false;
    }
    return true;
}

bool operationAlreadyCommitted(const Operation& operation)
{
    if (QFileInfo::exists(operation.sourcePath)) {
        return false;
    }
    if (!operation.stagedSourcePath.isEmpty()
        && QFileInfo::exists(operation.stagedSourcePath)) {
        return false;
    }
    if (operation.type == DeleteFile || operation.type == DeleteDirectory) {
        return true;
    }
    if (operation.type == CreateDirectory) {
        return QFileInfo(operation.destinationPath).isDir();
    }
    if (operation.type != MoveFile && operation.type != RenameFile) {
        return false;
    }
    const QFileInfo destination(operation.destinationPath);
    if (!destination.exists() || !destination.isFile()
        || unsupportedLink(destination)
        || operation.expectedSize < 0
        || destination.size() != operation.expectedSize) {
        return false;
    }
    if (operation.type == MoveFile && !operation.targetId.isEmpty()) {
        const QString currentId = fileId(destination);
        if (currentId.isEmpty() || currentId == operation.targetId) {
            return false;
        }
    }
    return true;
}

bool validateOperation(const Operation& operation,
                       const QString& left,
                       const QString& right,
                       QString* error)
{
    if (!validateRelativePath(operation.relativePath, error)) {
        return false;
    }
    if (operation.type == CreateDirectory) {
        if (operation.destinationPath.trimmed().isEmpty()) {
            if (error) *error = text("创建目录的目标路径为空。");
            return false;
        }
        const QString destination = absoluteCleanPath(operation.destinationPath);
        const QString leftAbsolute = absoluteCleanPath(left);
        const QString rightAbsolute = absoluteCleanPath(right);
        if (!pathMatchesEitherRoot(destination, leftAbsolute, rightAbsolute)) {
            if (error) *error = text("目录操作目标超出左右根目录：") + destination;
            return false;
        }
        const QString destinationRoot = pathIsInside(destination, leftAbsolute) ? left : right;
        if (!existingAncestorIsInside(destination, destinationRoot, error)) {
            return false;
        }
        const QFileInfo destInfo(destination);
        if (destInfo.exists() && (!destInfo.isDir() || unsupportedLink(destInfo))) {
            if (error) *error = text("目标路径已存在且不是普通文件夹：") + destination;
            return false;
        }
        return true;
    }
    if (operation.type == DeleteDirectory) {
        const QFileInfo source(operation.sourcePath);
        if (!source.exists() || !source.isDir()) {
            if (error) *error = text("待删除文件夹不存在：") + operation.sourcePath;
            return false;
        }
        if (unsupportedLink(source)) {
            if (error) *error = text("文件夹操作不支持符号链接或 Junction：") + operation.sourcePath;
            return false;
        }
        const QString canonicalSource = QDir::cleanPath(source.canonicalFilePath());
        if (canonicalSource.isEmpty() || !pathMatchesEitherRoot(canonicalSource, left, right)) {
            if (error) *error = text("待删除文件夹超出左右根目录：") + operation.sourcePath;
            return false;
        }
        return true;
    }
    const QFileInfo source(operation.sourcePath);
    if (!source.exists() || !source.isFile()) {
        if (error) *error = text("文件操作源不存在或不是普通文件：") + operation.sourcePath;
        return false;
    }
    if (unsupportedLink(source)) {
        if (error) *error = text("文件操作不支持符号链接、快捷方式或 Junction：")
            + operation.sourcePath;
        return false;
    }
    const QString canonicalSource = QDir::cleanPath(source.canonicalFilePath());
    if (canonicalSource.isEmpty() || !pathMatchesEitherRoot(canonicalSource, left, right)) {
        if (error) *error = text("文件操作源超出左右根目录：") + operation.sourcePath;
        return false;
    }
    if (operation.expectedSize >= 0 && source.size() != operation.expectedSize) {
        if (error) *error = text("执行前源文件大小发生变化：") + operation.sourcePath;
        return false;
    }
    if (operation.expectedModifiedMs >= 0
        && source.lastModified().toMSecsSinceEpoch() != operation.expectedModifiedMs) {
        if (error) *error = text("执行前源文件修改时间发生变化：") + operation.sourcePath;
        return false;
    }
    if (operation.type == DeleteFile) {
        return true;
    }

    if (operation.destinationPath.trimmed().isEmpty()) {
        if (error) *error = text("文件操作目标路径为空。");
        return false;
    }
    const QString destination = absoluteCleanPath(operation.destinationPath);
    const QString sourceAbsolute = absoluteCleanPath(operation.sourcePath);
    const bool isCaseOnlyRename = operation.type == RenameFile
        && destination.compare(sourceAbsolute, Qt::CaseInsensitive) == 0
        && destination != sourceAbsolute;
    if (!isCaseOnlyRename && destination.compare(sourceAbsolute, pathCaseSensitivity()) == 0) {
        if (error) *error = text("文件操作目标不能与源文件相同：") + destination;
        return false;
    }
    const QString leftAbsolute = absoluteCleanPath(left);
    const QString rightAbsolute = absoluteCleanPath(right);
    if (!pathMatchesEitherRoot(destination, leftAbsolute, rightAbsolute)) {
        if (error) *error = text("文件操作目标超出左右根目录：") + destination;
        return false;
    }
    const QString destinationRoot = pathIsInside(destination, leftAbsolute) ? left : right;
    if (!existingAncestorIsInside(destination, destinationRoot, error)) {
        return false;
    }
    const QFileInfo destinationInfo(destination);
    if (destinationInfo.exists()) {
        if (!destinationInfo.isFile() || unsupportedLink(destinationInfo)) {
            if (error) *error = text("文件操作目标不是普通文件：") + destination;
            return false;
        }
        const QString canonicalDestination = QDir::cleanPath(
            destinationInfo.canonicalFilePath());
        if (canonicalDestination.isEmpty()
            || !pathMatchesEitherRoot(canonicalDestination, left, right)) {
            if (error) *error = text("文件操作目标超出左右根目录：") + destination;
            return false;
        }
        if (operation.type == RenameFile && !isCaseOnlyRename) {
            if (error) *error = text("重命名目标已经存在：") + destination;
            return false;
        }
    }
    return true;
}

} // namespace detail
} // namespace folderoperation
