#ifndef BFC_SHAREDREADFILE_WIN_H
#define BFC_SHAREDREADFILE_WIN_H

#include <QString>

class QFile;

namespace bfcplatform {

// Opens a file read-only with Windows sharing flags
// (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE | FILE_FLAG_RANDOM_ACCESS)
// and \\?\ long-path support so active logs and >260-char paths open without locking errors.
bool openSharedReadOnlyFile(QFile* file, const QString& path);

} // namespace bfcplatform

#endif // BFC_SHAREDREADFILE_WIN_H
