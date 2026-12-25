#ifndef BFC_FOLDERWINFS_H
#define BFC_FOLDERWINFS_H

#include "foldercomparer.h"

#include <QString>
#include <QVector>
#include <QtGlobal>

namespace foldercompare {
namespace winfs {

struct RawDirEntry {
    QString name;
    qint64 size = -1;
    qint64 modifiedMs = -1;
    quint32 attributes = AttrNone;
    LinkKind linkKind = LinkKind::None;
    bool isDirectory = false;
    bool isHidden = false;
    bool isSystem = false;
    bool isReparsePoint = false;
    bool isReadable = true;
};

struct LinkMetadata {
    LinkKind kind = LinkKind::None;
    QString target;
    bool broken = false;
    quint32 volumeSerial = 0;
    quint64 fileIndex = 0;
    quint32 hardLinkCount = 1;
};

struct FileStatResult {
    bool exists = false;
    bool isDirectory = false;
    bool isHidden = false;
    bool isReparsePoint = false;
    LinkKind linkKind = LinkKind::None;
    qint64 size = -1;
    qint64 modifiedMs = -1;
    quint32 attributes = AttrNone;
};

// Enumerates immediate children of dirPath (excluding '.' and '..') using
// Win32 FindFirstFileExW(FindExInfoBasic | FIND_FIRST_EX_LARGE_FETCH) on Windows.
[[nodiscard]] bool enumerateDirectory(const QString& dirPath,
                                      QVector<RawDirEntry>* outEntries,
                                      bool* accessDenied = nullptr);

// Queries single path metadata without following reparse points.
[[nodiscard]] FileStatResult statSinglePath(const QString& path);

// Follows a valid file symlink to resolve target file size and mtime.
[[nodiscard]] bool statFollowedTarget(const QString& path,
                                      qint64* sizeOut,
                                      qint64* modifiedMsOut,
                                      quint32* attributesOut = nullptr);

// Reads symlink / directory junction target via FSCTL_GET_REPARSE_POINT (100% RAII).
[[nodiscard]] bool inspectReparsePoint(const QString& path,
                                       LinkKind hintKind,
                                       LinkMetadata* out);

// Reads hard-link count and volume/file index via GetFileInformationByHandle (100% RAII).
[[nodiscard]] bool inspectHardLinkInfo(const QString& path, LinkMetadata* out);

// Copies NTFS R/H/S/A file attributes from sourcePath to destPath on Windows.
bool preserveNtfsAttributes(const QString& sourcePath, const QString& destPath);

// Computes case-insensitive XXH3_64bits hash for flat hash-join pairing.
[[nodiscard]] quint64 hashRelativeKey(const QString& relativePath, bool isDirectory);

// Case-insensitive relative key equality matching QString::toCaseFolded().
[[nodiscard]] bool equalRelativeKey(const QString& a, bool aIsDir,
                                    const QString& b, bool bIsDir);

// Deterministic ordering identical to legacy QMap("dir:" + rel.toCaseFolded()) order.
[[nodiscard]] bool lessRelativeKey(const QString& a, bool aIsDir,
                                   const QString& b, bool bIsDir);

} // namespace winfs
} // namespace foldercompare

#endif // BFC_FOLDERWINFS_H
