#ifndef BFC_WORKFLOWID_H
#define BFC_WORKFLOWID_H

#include <QString>

namespace workflowid {

inline constexpr const char* kHome = "home";
inline constexpr const char* kBinary = "binary";
inline constexpr const char* kText = "text";
inline constexpr const char* kTextMerge = "merge";
inline constexpr const char* kFolder = "folder";
inline constexpr const char* kFolderSync = "foldersync";
inline constexpr const char* kFolderMerge = "foldermerge";
inline constexpr const char* kTable = "table";
inline constexpr const char* kImage = "image";
inline constexpr const char* kArchive = "archive";
inline constexpr const char* kExecutable = "executable";
inline constexpr const char* kMedia = "media";
inline constexpr const char* kRegistry = "registry";

inline QString id(const char* value)
{
    return QString::fromLatin1(value);
}

} // namespace workflowid

#endif // BFC_WORKFLOWID_H
