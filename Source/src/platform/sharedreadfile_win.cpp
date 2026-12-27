#include "sharedreadfile_win.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <string>
#endif

namespace bfcplatform {

namespace {

#ifdef Q_OS_WIN
std::wstring toWinExtendedPath(const QString& path)
{
    QString native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    if (native.isEmpty()) {
        native = QDir::toNativeSeparators(path);
    }
    if (native.startsWith(QStringLiteral("\\\\?\\"))) {
        return native.toStdWString();
    }
    if (native.startsWith(QStringLiteral("\\\\"))) {
        return (QStringLiteral("\\\\?\\UNC\\") + native.mid(2)).toStdWString();
    }
    if (native.size() >= 2 && native.at(1) == QLatin1Char(':')) {
        return (QStringLiteral("\\\\?\\") + native).toStdWString();
    }
    return native.toStdWString();
}
#endif

} // namespace

bool openSharedReadOnlyFile(QFile* file, const QString& path)
{
    if (!file || path.isEmpty()) {
        return false;
    }
    if (file->isOpen()) {
        file->close();
    }
    file->setFileName(path);

#ifdef Q_OS_WIN
    const std::wstring wpath = toWinExtendedPath(path);
    if (!wpath.empty()) {
        const HANDLE handle = CreateFileW(
            wpath.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS,
            nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_RDONLY | _O_BINARY);
            if (fd != -1) {
                if (file->open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
                    return true;
                }
                _close(fd);
            } else {
                CloseHandle(handle);
            }
        }
    }
#endif
    return file->open(QIODevice::ReadOnly);
}

} // namespace bfcplatform
