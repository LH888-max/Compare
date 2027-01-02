#include "crashdump.h"

#include "apppaths.h"
#include "winhandle.h"
#include "i18n.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <atomic>
#include <cwchar>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dbghelp.h>
#endif

namespace crashdump {

namespace {

#ifdef Q_OS_WIN
constexpr std::size_t kDumpDirCap = 1024;
wchar_t gDumpDir[kDumpDirCap] = {};
LPTOP_LEVEL_EXCEPTION_FILTER gPreviousFilter = nullptr;
std::atomic_bool gInstalled{false};
std::atomic_bool gWritingDump{false};

using MiniDumpWriteDumpFn = BOOL(WINAPI*)(HANDLE,
                                          DWORD,
                                          HANDLE,
                                          MINIDUMP_TYPE,
                                          PMINIDUMP_EXCEPTION_INFORMATION,
                                          PMINIDUMP_USER_STREAM_INFORMATION,
                                          PMINIDUMP_CALLBACK_INFORMATION);

winraii::ScopedLibrary gDbgHelpModule;
std::atomic<MiniDumpWriteDumpFn> gMiniDumpWriteDump{nullptr};

bool writeMiniDumpWithFn(MiniDumpWriteDumpFn writeFn,
                         const wchar_t* filePath,
                         EXCEPTION_POINTERS* exceptionInfo,
                         DWORD* outErrorCode) noexcept
{
    if (!filePath || filePath[0] == L'\0') {
        if (outErrorCode) {
            *outErrorCode = ERROR_INVALID_PARAMETER;
        }
        return false;
    }
    if (!writeFn) {
        if (outErrorCode) {
            *outErrorCode = ERROR_MOD_NOT_FOUND;
        }
        return false;
    }

    winraii::ScopedWinHandle file(CreateFileW(filePath,
                                              GENERIC_WRITE,
                                              FILE_SHARE_READ,
                                              nullptr,
                                              CREATE_ALWAYS,
                                              FILE_ATTRIBUTE_NORMAL,
                                              nullptr));
    if (!file) {
        if (outErrorCode) {
            *outErrorCode = GetLastError();
        }
        return false;
    }

    MINIDUMP_EXCEPTION_INFORMATION mei{};
    mei.ThreadId = GetCurrentThreadId();
    mei.ExceptionPointers = exceptionInfo;
    mei.ClientPointers = FALSE;

    const auto dumpType = static_cast<MINIDUMP_TYPE>(
        MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
    const BOOL ok = writeFn(GetCurrentProcess(),
                            GetCurrentProcessId(),
                            file.get(),
                            dumpType,
                            exceptionInfo ? &mei : nullptr,
                            nullptr,
                            nullptr);
    const DWORD err = ok ? ERROR_SUCCESS : GetLastError();
    file.reset();
    if (!ok) {
        DeleteFileW(filePath);
        if (outErrorCode) {
            *outErrorCode = err;
        }
        return false;
    }
    return true;
}

bool writeMiniDumpOnDemand(const wchar_t* filePath,
                           EXCEPTION_POINTERS* exceptionInfo,
                           DWORD* outErrorCode) noexcept
{
    if (const MiniDumpWriteDumpFn cached = gMiniDumpWriteDump.load(std::memory_order_acquire)) {
        return writeMiniDumpWithFn(cached, filePath, exceptionInfo, outErrorCode);
    }

    winraii::ScopedLibrary dbgHelp = winraii::ScopedLibrary::loadSystem(L"dbghelp.dll");
    if (!dbgHelp) {
        if (outErrorCode) {
            *outErrorCode = GetLastError();
        }
        return false;
    }

    const auto writeFn = reinterpret_cast<MiniDumpWriteDumpFn>(
        GetProcAddress(dbgHelp.get(), "MiniDumpWriteDump"));
    if (!writeFn) {
        const DWORD err = GetLastError();
        if (outErrorCode) {
            *outErrorCode = err;
        }
        return false;
    }

    return writeMiniDumpWithFn(writeFn, filePath, exceptionInfo, outErrorCode);
}

LONG WINAPI unhandledExceptionHandler(EXCEPTION_POINTERS* exceptionInfo) noexcept
{
    bool expected = false;
    if (gWritingDump.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        const MiniDumpWriteDumpFn cachedFn = gMiniDumpWriteDump.load(std::memory_order_acquire);
        if (cachedFn && gDumpDir[0] != L'\0') {
            CreateDirectoryW(gDumpDir, nullptr);
            SYSTEMTIME st{};
            GetLocalTime(&st);
            wchar_t dumpPath[kDumpDirCap + 96] = {};
            const int written = swprintf_s(
                dumpPath,
                L"%s\\Compare_%04u%02u%02u_%02u%02u%02u_%03u_%lu.dmp",
                gDumpDir,
                st.wYear, st.wMonth, st.wDay,
                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                static_cast<unsigned long>(GetCurrentProcessId()));
            if (written > 0) {
                (void)writeMiniDumpWithFn(cachedFn, dumpPath, exceptionInfo, nullptr);
            }
        }
    }
    if (gPreviousFilter && gPreviousFilter != unhandledExceptionHandler) {
        return gPreviousFilter(exceptionInfo);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

} // namespace

QString dumpDirectory()
{
    QString base = apppaths::appLocalDataDir();
    if (base.isEmpty()) {
        base = QDir::tempPath();
    }
    return QDir::cleanPath(base + QStringLiteral("/crashdumps"));
}

QString lastInstalledDumpDirectory()
{
#ifdef Q_OS_WIN
    return QString::fromWCharArray(gDumpDir);
#else
    return QString();
#endif
}

QString latestCrashDumpPath(qint64 newerThanMs)
{
    const std::optional<CrashDumpInfo> info = latestCrashDumpInfo(newerThanMs);
    return info.has_value() ? info->filePath : QString();
}

std::optional<CrashDumpInfo> latestCrashDumpInfo(qint64 newerThanMs, const QString& customDir)
{
    const QDir dir(customDir.trimmed().isEmpty() ? dumpDirectory() : QDir::cleanPath(customDir));
    if (!dir.exists()) {
        return std::nullopt;
    }
    const QFileInfoList dumps = dir.entryInfoList(
        {QStringLiteral("*.dmp")}, QDir::Files, QDir::Time);
    for (const QFileInfo& info : dumps) {
        if (info.size() <= 0) {
            continue;
        }
        const qint64 modMs = info.lastModified().toMSecsSinceEpoch();
        if (newerThanMs > 0 && modMs < newerThanMs) {
            continue;
        }
        CrashDumpInfo out;
        out.filePath = QDir::toNativeSeparators(info.absoluteFilePath());
        out.fileName = info.fileName();
        out.sizeBytes = info.size();
        out.modifiedMs = modMs;
        return out;
    }
    return std::nullopt;
}

int pruneOldCrashDumps(int maxKeep, const QString& customDir)
{
    const int keep = qMax(0, maxKeep);
    const QDir dir(customDir.trimmed().isEmpty() ? dumpDirectory() : QDir::cleanPath(customDir));
    if (!dir.exists()) {
        return 0;
    }
    const QFileInfoList dumps = dir.entryInfoList(
        {QStringLiteral("*.dmp")}, QDir::Files, QDir::Time);
    int removed = 0;
    for (int i = keep; i < dumps.size(); ++i) {
        if (QFile::remove(dumps.at(i).absoluteFilePath())) {
            ++removed;
        }
    }
    return removed;
}

QString buildCrashRecoveryGuidance(const CrashDumpInfo& info,
                                   const QString& appVersion,
                                   const QString& buildId)
{
    const QString ver = appVersion.trimmed().isEmpty() ? QStringLiteral("unknown") : appVersion.trimmed();
    const QString bld = buildId.trimmed().isEmpty() ? QStringLiteral("unknown") : buildId.trimmed();
    const QString when = info.modifiedMs > 0
        ? QDateTime::fromMSecsSinceEpoch(info.modifiedMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
        : QStringLiteral("-");
    const double kib = static_cast<double>(info.sizeBytes) / 1024.0;
    const QString symbolArchive = QStringLiteral("%1_%2").arg(ver, bld);
    return i18n::tr(
        "已检测到上次异常退出的本地崩溃转储文件（纯本地诊断，零联网上传，不含用户文件正文）：\n"
        "- 转储文件：%1（%2 KiB，%3）\n"
        "- 对应版本：%4（构建号 %5，匹配符号归档：%6）\n"
        "- 恢复建议：可直接恢复异常前会话，或打开转储目录附上该 .dmp 文件与版本号以便快速定位。")
        .arg(info.filePath)
        .arg(kib, 0, 'f', 1)
        .arg(when, ver, bld, symbolArchive);
}

void installUnhandledExceptionFilter(const QString& customDir)
{
#ifdef Q_OS_WIN
    const QString targetDir = QDir::toNativeSeparators(
        customDir.trimmed().isEmpty() ? dumpDirectory() : QDir::cleanPath(customDir));
    QDir().mkpath(targetDir);
    const std::wstring wideDir = targetDir.toStdWString();
    if (!wideDir.empty() && wideDir.size() < kDumpDirCap) {
        std::wmemcpy(gDumpDir, wideDir.c_str(), wideDir.size());
        gDumpDir[wideDir.size()] = L'\0';
    } else {
        gDumpDir[0] = L'\0';
    }
    if (!gInstalled.exchange(true, std::memory_order_acq_rel)) {
        if (!gDbgHelpModule) {
            gDbgHelpModule = winraii::ScopedLibrary::loadSystem(L"dbghelp.dll");
            if (gDbgHelpModule) {
                const auto fn = reinterpret_cast<MiniDumpWriteDumpFn>(
                    GetProcAddress(gDbgHelpModule.get(), "MiniDumpWriteDump"));
                gMiniDumpWriteDump.store(fn, std::memory_order_release);
                if (!fn) {
                    gDbgHelpModule.reset();
                }
            }
        }
        gPreviousFilter = SetUnhandledExceptionFilter(unhandledExceptionHandler);
    }
#else
    Q_UNUSED(customDir);
#endif
}

void uninstallUnhandledExceptionFilter()
{
#ifdef Q_OS_WIN
    if (gInstalled.exchange(false, std::memory_order_acq_rel)) {
        SetUnhandledExceptionFilter(gPreviousFilter);
        gPreviousFilter = nullptr;
        gMiniDumpWriteDump.store(nullptr, std::memory_order_release);
        gDbgHelpModule.reset();
    }
#endif
}

bool writeMiniDumpForCurrentProcess(const QString& dumpFilePath, QString* error)
{
    if (dumpFilePath.trimmed().isEmpty()) {
        if (error) {
            *error = i18n::tr("转储文件路径不能为空。");
        }
        return false;
    }
#ifdef Q_OS_WIN
    const QFileInfo info(dumpFilePath);
    const QString parentDir = info.dir().absolutePath();
    if (!parentDir.isEmpty() && !QDir().mkpath(parentDir)) {
        if (error) {
            *error = i18n::tr("无法创建转储文件目录。");
        }
        return false;
    }
    const std::wstring widePath = QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString();
    DWORD errCode = ERROR_SUCCESS;
    if (!writeMiniDumpOnDemand(widePath.c_str(), nullptr, &errCode)) {
        if (error) {
            *error = i18n::tr("写入崩溃转储文件失败（错误码 %1）。").arg(errCode);
        }
        return false;
    }
    return true;
#else
    Q_UNUSED(dumpFilePath);
    if (error) {
        *error = i18n::tr("当前平台不支持生成 MiniDump 转储文件。");
    }
    return false;
#endif
}

} // namespace crashdump
