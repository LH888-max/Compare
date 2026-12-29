#ifndef BFC_CRASHDUMP_H
#define BFC_CRASHDUMP_H

#include <QString>

namespace crashdump {

QString dumpDirectory();
QString lastInstalledDumpDirectory();
QString latestCrashDumpPath(qint64 newerThanMs = 0);

// Installs a zero-allocation Windows unhandled exception filter that writes a
// MiniDump (.dmp) into customDir (or dumpDirectory() when empty).
// No-op on non-Windows platforms.
void installUnhandledExceptionFilter(const QString& customDir = QString());
void uninstallUnhandledExceptionFilter();

// Explicitly writes a MiniDump of the current process to dumpFilePath using
// dynamically loaded dbghelp.dll (zero hard link dependency).
[[nodiscard]] bool writeMiniDumpForCurrentProcess(const QString& dumpFilePath,
                                                  QString* error = nullptr);

} // namespace crashdump

#endif // BFC_CRASHDUMP_H
