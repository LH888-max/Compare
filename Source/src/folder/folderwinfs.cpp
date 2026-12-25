#include "folderwinfs.h"

#include "xxhash.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <cstring>
#include <vector>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#include "winhandle.h"
#endif

namespace foldercompare {
namespace winfs {

namespace {

#ifdef Q_OS_WIN

class ScopedFindHandle final {
public:
    ScopedFindHandle() = default;
    explicit ScopedFindHandle(HANDLE handle) noexcept
        : handle_(handle)
    {
    }

    ~ScopedFindHandle() noexcept { reset(); }

    ScopedFindHandle(const ScopedFindHandle&) = delete;
    ScopedFindHandle& operator=(const ScopedFindHandle&) = delete;

    bool isValid() const noexcept
    {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }

    explicit operator bool() const noexcept { return isValid(); }
    HANDLE get() const noexcept { return handle_; }

    void reset(HANDLE handle = INVALID_HANDLE_VALUE) noexcept
    {
        if (isValid()) {
            FindClose(handle_);
        }
        handle_ = handle;
    }

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

#ifndef IO_REPARSE_TAG_SYMLINK
#define IO_REPARSE_TAG_SYMLINK (0xA000000CL)
#endif
#ifndef IO_REPARSE_TAG_MOUNT_POINT
#define IO_REPARSE_TAG_MOUNT_POINT (0xA0000003L)
#endif
#ifndef SYMLINK_FLAG_RELATIVE
#define SYMLINK_FLAG_RELATIVE 0x00000001
#endif

#pragma pack(push, 1)
struct ReparsePointHeader {
    ULONG reparseTag;
    USHORT reparseDataLength;
    USHORT reserved;
};

struct SymlinkReparsePayload {
    USHORT substituteNameOffset;
    USHORT substituteNameLength;
    USHORT printNameOffset;
    USHORT printNameLength;
    ULONG flags;
};

struct MountPointReparsePayload {
    USHORT substituteNameOffset;
    USHORT substituteNameLength;
    USHORT printNameOffset;
    USHORT printNameLength;
};
#pragma pack(pop)

std::wstring toWinExtendedPath(const QString& inputPath)
{
    QString native = QDir::toNativeSeparators(inputPath);
    while (native.size() > 3 && native.endsWith(QLatin1Char('\\'))) {
        native.chop(1);
    }
    if (native.startsWith(QStringLiteral("\\\\?\\"))
        || native.startsWith(QStringLiteral("\\\\.\\"))) {
        return native.toStdWString();
    }
    if (native.size() >= 240) {
        if (native.startsWith(QStringLiteral("\\\\"))) {
            return (QStringLiteral("\\\\?\\UNC\\") + native.mid(2)).toStdWString();
        }
        if (native.size() >= 2 && native.at(1) == QLatin1Char(':')) {
            return (QStringLiteral("\\\\?\\") + native).toStdWString();
        }
    }
    return native.toStdWString();
}

quint32 mapWinAttributes(DWORD winAttrs)
{
    quint32 out = AttrNone;
    if ((winAttrs & FILE_ATTRIBUTE_READONLY) != 0) out |= AttrReadOnly;
    if ((winAttrs & FILE_ATTRIBUTE_HIDDEN) != 0) out |= AttrHidden;
    if ((winAttrs & FILE_ATTRIBUTE_SYSTEM) != 0) out |= AttrSystem;
    if ((winAttrs & FILE_ATTRIBUTE_ARCHIVE) != 0) out |= AttrArchive;
    return out;
}

qint64 fileTimeToEpochMs(const FILETIME& ft)
{
    const quint64 raw = (static_cast<quint64>(ft.dwHighDateTime) << 32)
        | static_cast<quint64>(ft.dwLowDateTime);
    if (raw == 0) {
        return -1;
    }
    constexpr qint64 kEpochDiff100Ns = 116444736000000000LL;
    return (static_cast<qint64>(raw) - kEpochDiff100Ns) / 10000LL;
}

LinkKind classifyReparseTag(DWORD winAttrs, DWORD reparseTag)
{
    if ((winAttrs & FILE_ATTRIBUTE_REPARSE_POINT) == 0) {
        return LinkKind::None;
    }
    const bool isDir = (winAttrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (reparseTag == IO_REPARSE_TAG_SYMLINK) {
        return isDir ? LinkKind::DirectorySymlink : LinkKind::FileSymlink;
    }
    if (reparseTag == IO_REPARSE_TAG_MOUNT_POINT) {
        return LinkKind::DirectoryJunction;
    }
    return LinkKind::None;
}

QString cleanReparseTargetString(QString raw)
{
    if (raw.startsWith(QStringLiteral("\\??\\UNC\\"), Qt::CaseInsensitive)) {
        raw = QStringLiteral("\\\\") + raw.mid(8);
    } else if (raw.startsWith(QStringLiteral("\\??\\"))) {
        raw.remove(0, 4);
    } else if (raw.startsWith(QStringLiteral("\\\\?\\UNC\\"), Qt::CaseInsensitive)) {
        raw = QStringLiteral("\\\\") + raw.mid(8);
    } else if (raw.startsWith(QStringLiteral("\\\\?\\"))) {
        raw.remove(0, 4);
    }
    return raw;
}

bool isDotOrDotDot(const wchar_t* name)
{
    if (!name || name[0] != L'.') {
        return false;
    }
    return name[1] == L'\0' || (name[1] == L'.' && name[2] == L'\0');
}

#endif // Q_OS_WIN

constexpr int kFastAsciiKeyLimit = 512;

bool isPureAscii(const QString& text)
{
    const QChar* ptr = text.constData();
    const int n = text.size();
    for (int i = 0; i < n; ++i) {
        if (ptr[i].unicode() >= 128u) {
            return false;
        }
    }
    return true;
}

inline char16_t asciiLower16(char16_t ch)
{
    return (ch >= u'A' && ch <= u'Z') ? static_cast<char16_t>(ch + 32u) : ch;
}

} // namespace

bool enumerateDirectory(const QString& dirPath,
                        QVector<RawDirEntry>* outEntries,
                        bool* accessDenied)
{
    if (outEntries) {
        outEntries->clear();
    }
    if (accessDenied) {
        *accessDenied = false;
    }
    if (dirPath.isEmpty() || !outEntries) {
        return false;
    }

#ifdef Q_OS_WIN
    std::wstring searchPattern = toWinExtendedPath(dirPath);
    if (!searchPattern.empty() && searchPattern.back() != L'\\') {
        searchPattern.push_back(L'\\');
    }
    searchPattern.push_back(L'*');

    WIN32_FIND_DATAW ffd{};
    ScopedFindHandle findHandle(FindFirstFileExW(
        searchPattern.c_str(),
        FindExInfoBasic,
        &ffd,
        FindExSearchNameMatch,
        nullptr,
        FIND_FIRST_EX_LARGE_FETCH));

    if (!findHandle) {
        DWORD err = GetLastError();
        if (err == ERROR_INVALID_PARAMETER) {
            findHandle.reset(FindFirstFileExW(
                searchPattern.c_str(),
                FindExInfoBasic,
                &ffd,
                FindExSearchNameMatch,
                nullptr,
                0));
            if (!findHandle) {
                err = GetLastError();
            }
        }
        if (!findHandle) {
            if (err == ERROR_FILE_NOT_FOUND || err == ERROR_NO_MORE_FILES) {
                return true;
            }
            if (accessDenied && (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION)) {
                *accessDenied = true;
            }
            return false;
        }
    }

    do {
        if (isDotOrDotDot(ffd.cFileName)) {
            continue;
        }
        RawDirEntry entry;
        entry.name = QString::fromWCharArray(ffd.cFileName);
        const DWORD attrs = ffd.dwFileAttributes;
        entry.attributes = mapWinAttributes(attrs);
        entry.isDirectory = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
        entry.isHidden = (attrs & FILE_ATTRIBUTE_HIDDEN) != 0;
        entry.isSystem = (attrs & FILE_ATTRIBUTE_SYSTEM) != 0;
        entry.isReparsePoint = (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        entry.linkKind = classifyReparseTag(attrs, ffd.dwReserved0);
        entry.modifiedMs = fileTimeToEpochMs(ffd.ftLastWriteTime);
        if (!entry.isDirectory) {
            const quint64 fileSize = (static_cast<quint64>(ffd.nFileSizeHigh) << 32)
                | static_cast<quint64>(ffd.nFileSizeLow);
            entry.size = static_cast<qint64>(fileSize);
        }
        outEntries->append(std::move(entry));
    } while (FindNextFileW(findHandle.get(), &ffd) != 0);

    const DWORD lastErr = GetLastError();
    if (lastErr != ERROR_NO_MORE_FILES && lastErr != ERROR_SUCCESS) {
        if (accessDenied && lastErr == ERROR_ACCESS_DENIED) {
            *accessDenied = true;
        }
        return false;
    }
    return true;
#else
    const QDir dir(dirPath);
    if (!dir.exists()) {
        return false;
    }
    const QFileInfoList list = dir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
        QDir::NoSort);
    outEntries->reserve(list.size());
    for (const QFileInfo& info : list) {
        RawDirEntry entry;
        entry.name = info.fileName();
        entry.isDirectory = info.isDir();
        entry.isHidden = info.isHidden();
        entry.isReadable = info.isReadable();
        entry.isReparsePoint = info.isSymLink() || info.isSymbolicLink();
        if (entry.isReparsePoint) {
            entry.linkKind = entry.isDirectory ? LinkKind::DirectorySymlink : LinkKind::FileSymlink;
        }
        if (!info.isWritable()) {
            entry.attributes |= AttrReadOnly;
        }
        if (entry.isHidden) {
            entry.attributes |= AttrHidden;
        }
        if (!entry.isDirectory) {
            entry.size = info.size();
        }
        entry.modifiedMs = info.lastModified().toMSecsSinceEpoch();
        outEntries->append(std::move(entry));
    }
    return true;
#endif
}

FileStatResult statSinglePath(const QString& path)
{
    FileStatResult res;
    if (path.isEmpty()) {
        return res;
    }
#ifdef Q_OS_WIN
    const std::wstring winPath = toWinExtendedPath(path);
    WIN32_FIND_DATAW ffd{};
    ScopedFindHandle findHandle(FindFirstFileExW(
        winPath.c_str(),
        FindExInfoBasic,
        &ffd,
        FindExSearchNameMatch,
        nullptr,
        0));
    if (!findHandle) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (!GetFileAttributesExW(winPath.c_str(), GetFileExInfoStandard, &fad)) {
            return res;
        }
        res.exists = true;
        res.attributes = mapWinAttributes(fad.dwFileAttributes);
        res.isDirectory = (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        res.isHidden = (fad.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0;
        res.isReparsePoint = (fad.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        if (!res.isDirectory) {
            res.size = static_cast<qint64>(
                (static_cast<quint64>(fad.nFileSizeHigh) << 32) | static_cast<quint64>(fad.nFileSizeLow));
        }
        res.modifiedMs = fileTimeToEpochMs(fad.ftLastWriteTime);
        return res;
    }
    res.exists = true;
    res.attributes = mapWinAttributes(ffd.dwFileAttributes);
    res.isDirectory = (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    res.isHidden = (ffd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0;
    res.isReparsePoint = (ffd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    res.linkKind = classifyReparseTag(ffd.dwFileAttributes, ffd.dwReserved0);
    if (!res.isDirectory) {
        res.size = static_cast<qint64>(
            (static_cast<quint64>(ffd.nFileSizeHigh) << 32) | static_cast<quint64>(ffd.nFileSizeLow));
    }
    res.modifiedMs = fileTimeToEpochMs(ffd.ftLastWriteTime);
    return res;
#else
    const QFileInfo info(path);
    res.exists = info.exists() || info.isSymLink();
    res.isDirectory = info.isDir();
    res.isHidden = info.isHidden();
    res.isReparsePoint = info.isSymLink() || info.isSymbolicLink();
    if (res.isReparsePoint) {
        res.linkKind = res.isDirectory ? LinkKind::DirectorySymlink : LinkKind::FileSymlink;
    }
    if (!info.isWritable()) res.attributes |= AttrReadOnly;
    if (res.isHidden) res.attributes |= AttrHidden;
    if (!res.isDirectory && info.exists()) res.size = info.size();
    if (info.exists()) res.modifiedMs = info.lastModified().toMSecsSinceEpoch();
    return res;
#endif
}

bool statFollowedTarget(const QString& path,
                        qint64* sizeOut,
                        qint64* modifiedMsOut,
                        quint32* attributesOut)
{
    if (path.isEmpty()) {
        return false;
    }
#ifdef Q_OS_WIN
    const std::wstring winPath = toWinExtendedPath(path);
    const winraii::ScopedWinHandle handle(CreateFileW(
        winPath.c_str(),
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        nullptr));
    if (!handle) {
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle.get(), &info)) {
        return false;
    }
    if (sizeOut) {
        *sizeOut = static_cast<qint64>(
            (static_cast<quint64>(info.nFileSizeHigh) << 32) | static_cast<quint64>(info.nFileSizeLow));
    }
    if (modifiedMsOut) {
        *modifiedMsOut = fileTimeToEpochMs(info.ftLastWriteTime);
    }
    if (attributesOut) {
        *attributesOut = mapWinAttributes(info.dwFileAttributes);
    }
    return true;
#else
    const QFileInfo info(path);
    if (!info.exists()) return false;
    if (sizeOut) *sizeOut = info.size();
    if (modifiedMsOut) *modifiedMsOut = info.lastModified().toMSecsSinceEpoch();
    if (attributesOut) *attributesOut = (!info.isWritable() ? AttrReadOnly : AttrNone);
    return true;
#endif
}

bool inspectReparsePoint(const QString& path,
                         LinkKind hintKind,
                         LinkMetadata* out)
{
    if (!out || path.isEmpty()) {
        return false;
    }
    *out = LinkMetadata{};
    out->kind = hintKind;

#ifdef Q_OS_WIN
    const std::wstring winPath = toWinExtendedPath(path);
    const winraii::ScopedWinHandle handle(CreateFileW(
        winPath.c_str(),
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS,
        nullptr));
    if (!handle) {
        return false;
    }

    std::vector<BYTE> buffer(MAXIMUM_REPARSE_DATA_BUFFER_SIZE, 0);
    DWORD bytesReturned = 0;
    const BOOL ok = DeviceIoControl(
        handle.get(),
        FSCTL_GET_REPARSE_POINT,
        nullptr,
        0,
        buffer.data(),
        static_cast<DWORD>(buffer.size()),
        &bytesReturned,
        nullptr);
    if (!ok || bytesReturned < sizeof(ReparsePointHeader)) {
        return false;
    }

    ReparsePointHeader header{};
    std::memcpy(&header, buffer.data(), sizeof(header));

    auto extractWide = [&](size_t baseOffset, USHORT nameOff, USHORT nameLen) -> QString {
        if (nameLen == 0 || (nameLen % sizeof(wchar_t)) != 0) {
            return QString();
        }
        const size_t start = baseOffset + static_cast<size_t>(nameOff);
        const size_t end = start + static_cast<size_t>(nameLen);
        if (start < baseOffset || end < start || end > static_cast<size_t>(bytesReturned)) {
            return QString();
        }
        const int chars = static_cast<int>(nameLen / sizeof(wchar_t));
        std::wstring ws(static_cast<size_t>(chars), L'\0');
        std::memcpy(ws.data(), buffer.data() + start, nameLen);
        return QString::fromStdWString(ws);
    };

    if (header.reparseTag == IO_REPARSE_TAG_SYMLINK) {
        const size_t payloadBase = sizeof(ReparsePointHeader);
        if (bytesReturned < payloadBase + sizeof(SymlinkReparsePayload)) {
            return false;
        }
        SymlinkReparsePayload sym{};
        std::memcpy(&sym, buffer.data() + payloadBase, sizeof(sym));
        const size_t pathBufBase = payloadBase + sizeof(SymlinkReparsePayload);
        QString target = extractWide(pathBufBase, sym.printNameOffset, sym.printNameLength);
        if (target.isEmpty()) {
            target = extractWide(pathBufBase, sym.substituteNameOffset, sym.substituteNameLength);
        }
        out->target = cleanReparseTargetString(target);
        if (out->kind == LinkKind::None) {
            const DWORD attrs = GetFileAttributesW(winPath.c_str());
            out->kind = (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0)
                ? LinkKind::DirectorySymlink
                : LinkKind::FileSymlink;
        }
    } else if (header.reparseTag == IO_REPARSE_TAG_MOUNT_POINT) {
        const size_t payloadBase = sizeof(ReparsePointHeader);
        if (bytesReturned < payloadBase + sizeof(MountPointReparsePayload)) {
            return false;
        }
        MountPointReparsePayload mp{};
        std::memcpy(&mp, buffer.data() + payloadBase, sizeof(mp));
        const size_t pathBufBase = payloadBase + sizeof(MountPointReparsePayload);
        QString target = extractWide(pathBufBase, mp.printNameOffset, mp.printNameLength);
        if (target.isEmpty()) {
            target = extractWide(pathBufBase, mp.substituteNameOffset, mp.substituteNameLength);
        }
        out->target = cleanReparseTargetString(target);
        out->kind = LinkKind::DirectoryJunction;
    } else {
        return false;
    }

    // Probe resolved target existence without recursing.
    const winraii::ScopedWinHandle targetHandle(CreateFileW(
        winPath.c_str(),
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        nullptr));
    if (!targetHandle) {
        const DWORD err = GetLastError();
        out->broken = (err == ERROR_FILE_NOT_FOUND
                       || err == ERROR_PATH_NOT_FOUND
                       || err == ERROR_CANT_RESOLVE_FILENAME
                       || err == ERROR_INVALID_NAME
                       || err == ERROR_BAD_NETPATH
                       || err == ERROR_NOT_READY);
    } else {
        out->broken = false;
    }
    return true;
#else
    const QFileInfo info(path);
    out->target = info.symLinkTarget();
    out->broken = !info.exists();
    return !out->target.isEmpty();
#endif
}

bool inspectHardLinkInfo(const QString& path, LinkMetadata* out)
{
    if (!out || path.isEmpty()) {
        return false;
    }
#ifdef Q_OS_WIN
    const std::wstring winPath = toWinExtendedPath(path);
    const winraii::ScopedWinHandle handle(CreateFileW(
        winPath.c_str(),
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr));
    if (!handle) {
        return false;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle.get(), &info)) {
        return false;
    }
    out->volumeSerial = static_cast<quint32>(info.dwVolumeSerialNumber);
    out->fileIndex = (static_cast<quint64>(info.nFileIndexHigh) << 32)
        | static_cast<quint64>(info.nFileIndexLow);
    out->hardLinkCount = static_cast<quint32>(info.nNumberOfLinks);
    if (info.nNumberOfLinks > 1) {
        out->kind = LinkKind::HardLink;
    }
    return true;
#else
    Q_UNUSED(path);
    return false;
#endif
}

bool preserveNtfsAttributes(const QString& sourcePath, const QString& destPath)
{
#ifdef Q_OS_WIN
    if (sourcePath.isEmpty() || destPath.isEmpty()) {
        return false;
    }
    const std::wstring srcWin = toWinExtendedPath(sourcePath);
    const std::wstring dstWin = toWinExtendedPath(destPath);
    const DWORD srcAttrs = GetFileAttributesW(srcWin.c_str());
    if (srcAttrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    constexpr DWORD kPreservedMask = FILE_ATTRIBUTE_READONLY
        | FILE_ATTRIBUTE_HIDDEN
        | FILE_ATTRIBUTE_SYSTEM
        | FILE_ATTRIBUTE_ARCHIVE;
    const DWORD dstAttrs = GetFileAttributesW(dstWin.c_str());
    if (dstAttrs == INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    const DWORD merged = (dstAttrs & ~kPreservedMask) | (srcAttrs & kPreservedMask);
    if (merged == dstAttrs) {
        return true;
    }
    return SetFileAttributesW(dstWin.c_str(), merged) != 0;
#else
    Q_UNUSED(sourcePath);
    Q_UNUSED(destPath);
    return true;
#endif
}

quint64 hashRelativeKey(const QString& relativePath, bool isDirectory)
{
    const int n = relativePath.size();
    if (n <= kFastAsciiKeyLimit && isPureAscii(relativePath)) {
        char16_t buf[kFastAsciiKeyLimit + 4];
        int len = 0;
        if (isDirectory) {
            buf[0] = u'd';
            buf[1] = u'i';
            buf[2] = u'r';
            buf[3] = u':';
            len = 4;
        }
        const QChar* ptr = relativePath.constData();
        for (int i = 0; i < n; ++i) {
            buf[len++] = asciiLower16(ptr[i].unicode());
        }
        return static_cast<quint64>(XXH3_64bits(buf, static_cast<size_t>(len) * sizeof(char16_t)));
    }
    const QString folded = (isDirectory ? QStringLiteral("dir:") : QString())
        + relativePath.toCaseFolded();
    return static_cast<quint64>(
        XXH3_64bits(folded.constData(), static_cast<size_t>(folded.size()) * sizeof(QChar)));
}

bool equalRelativeKey(const QString& a, bool aIsDir,
                      const QString& b, bool bIsDir)
{
    if (aIsDir != bIsDir) {
        return false;
    }
    if (a.size() == b.size() && isPureAscii(a) && isPureAscii(b)) {
        const QChar* pa = a.constData();
        const QChar* pb = b.constData();
        const int n = a.size();
        for (int i = 0; i < n; ++i) {
            if (asciiLower16(pa[i].unicode()) != asciiLower16(pb[i].unicode())) {
                return false;
            }
        }
        return true;
    }
    return a.toCaseFolded() == b.toCaseFolded();
}

bool lessRelativeKey(const QString& a, bool aIsDir,
                     const QString& b, bool bIsDir)
{
    if (isPureAscii(a) && isPureAscii(b)) {
        static constexpr char16_t kDirPrefix[4] = {u'd', u'i', u'r', u':'};
        const int aPrefix = aIsDir ? 4 : 0;
        const int bPrefix = bIsDir ? 4 : 0;
        const int aLen = aPrefix + a.size();
        const int bLen = bPrefix + b.size();
        const int minLen = qMin(aLen, bLen);
        const QChar* pa = a.constData();
        const QChar* pb = b.constData();
        for (int i = 0; i < minLen; ++i) {
            const char16_t ca = i < aPrefix ? kDirPrefix[i] : asciiLower16(pa[i - aPrefix].unicode());
            const char16_t cb = i < bPrefix ? kDirPrefix[i] : asciiLower16(pb[i - bPrefix].unicode());
            if (ca != cb) {
                return ca < cb;
            }
        }
        return aLen < bLen;
    }
    const QString ka = (aIsDir ? QStringLiteral("dir:") : QString()) + a.toCaseFolded();
    const QString kb = (bIsDir ? QStringLiteral("dir:") : QString()) + b.toCaseFolded();
    return ka < kb;
}

} // namespace winfs
} // namespace foldercompare
