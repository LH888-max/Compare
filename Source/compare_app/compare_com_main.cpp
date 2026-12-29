#include "winhandle.h"

#include <atomic>
#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr DWORD kErrorExit = 2;
constexpr DWORD kCanceledExit = 3;

std::atomic<HANDLE> gChildJob{nullptr};
std::atomic<HANDLE> gChildProcess{nullptr};
std::atomic<bool> gCtrlCanceled{false};

BOOL WINAPI consoleCtrlHandler(DWORD ctrlType)
{
    switch (ctrlType) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_SHUTDOWN_EVENT: {
        gCtrlCanceled.store(true, std::memory_order_release);
        if (HANDLE job = gChildJob.load(std::memory_order_acquire)) {
            TerminateJobObject(job, kCanceledExit);
        } else if (HANDLE proc = gChildProcess.load(std::memory_order_acquire)) {
            TerminateProcess(proc, kCanceledExit);
        }
        return TRUE;
    }
    default:
        return FALSE;
    }
}

bool isConsoleHandle(HANDLE h)
{
    if (h == nullptr || h == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD mode = 0;
    return GetConsoleMode(h, &mode) != 0;
}

void writeUtf8ChunkToConsole(HANDLE hConsole, std::string_view utf8)
{
    if (utf8.empty()) {
        return;
    }
    const int wideLen = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (wideLen > 0) {
        std::wstring wide(static_cast<size_t>(wideLen), L'\0');
        MultiByteToWideChar(
            CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), wideLen);
        DWORD written = 0;
        if (WriteConsoleW(hConsole, wide.data(), static_cast<DWORD>(wide.size()), &written, nullptr) != 0) {
            return;
        }
    }
    DWORD written = 0;
    WriteFile(hConsole, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
}

bool isEnglishUiPreferred()
{
    auto parsePref = [](const std::wstring& raw) -> int {
        if (raw.size() >= 2
            && (raw[0] == L'e' || raw[0] == L'E')
            && (raw[1] == L'n' || raw[1] == L'N')) {
            return 1;
        }
        if (raw.size() >= 2
            && (raw[0] == L'z' || raw[0] == L'Z')
            && (raw[1] == L'h' || raw[1] == L'H')) {
            return 0;
        }
        if (_wcsicmp(raw.c_str(), L"auto") == 0 || _wcsicmp(raw.c_str(), L"system") == 0) {
            return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE ? 0 : 1;
        }
        return -1;
    };
    wchar_t envBuf[64] = {};
    const DWORD envLen = GetEnvironmentVariableW(
        L"BFC_FORCE_LANGUAGE", envBuf, static_cast<DWORD>(std::size(envBuf)));
    if (envLen > 0 && envLen < std::size(envBuf)) {
        const int r = parsePref(std::wstring(envBuf, envLen));
        if (r >= 0) {
            return r == 1;
        }
    }
    // Check sibling portable Compare.ini when portable.flag / Compare.ini exists next to Compare.com.
    wchar_t modBuf[MAX_PATH] = {};
    const DWORD modLen = GetModuleFileNameW(nullptr, modBuf, static_cast<DWORD>(std::size(modBuf)));
    if (modLen > 0 && modLen < std::size(modBuf)) {
        std::wstring dir(modBuf, modLen);
        const size_t sep = dir.find_last_of(L"\\/");
        if (sep != std::wstring::npos) {
            dir.resize(sep + 1);
            const std::wstring flagPath = dir + L"portable.flag";
            const std::wstring iniPath = dir + L"Compare.ini";
            if (GetFileAttributesW(flagPath.c_str()) != INVALID_FILE_ATTRIBUTES
                || GetFileAttributesW(iniPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
                wchar_t iniBuf[64] = {};
                const DWORD iniLen = GetPrivateProfileStringW(
                    L"app", L"language", L"", iniBuf, static_cast<DWORD>(std::size(iniBuf)), iniPath.c_str());
                if (iniLen > 0 && iniLen < std::size(iniBuf)) {
                    const int r = parsePref(std::wstring(iniBuf, iniLen));
                    if (r >= 0) {
                        return r == 1;
                    }
                }
            }
        }
    }
    winraii::ScopedRegKey key;
    if (winraii::ScopedRegKey::open(
            HKEY_CURRENT_USER, L"Software\\LiHao\\Compare\\app", KEY_QUERY_VALUE, &key)
        == ERROR_SUCCESS) {
        wchar_t regBuf[64] = {};
        DWORD type = 0;
        DWORD byteSize = sizeof(regBuf);
        if (RegQueryValueExW(key.get(), L"language", nullptr, &type,
                             reinterpret_cast<LPBYTE>(regBuf), &byteSize) == ERROR_SUCCESS
            && (type == REG_SZ || type == REG_EXPAND_SZ)
            && byteSize >= sizeof(wchar_t)) {
            regBuf[std::size(regBuf) - 1] = L'\0';
            const int r = parsePref(regBuf);
            if (r >= 0) {
                return r == 1;
            }
        }
    }
    return false;
}

void writeErrorMessage(std::wstring_view msg)
{
    HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);
    if (hErr == nullptr || hErr == INVALID_HANDLE_VALUE) {
        return;
    }
    if (isConsoleHandle(hErr)) {
        DWORD written = 0;
        WriteConsoleW(hErr, msg.data(), static_cast<DWORD>(msg.size()), &written, nullptr);
        return;
    }
    const int utf8Len = WideCharToMultiByte(
        CP_UTF8, 0, msg.data(), static_cast<int>(msg.size()), nullptr, 0, nullptr, nullptr);
    if (utf8Len > 0) {
        std::string utf8(static_cast<size_t>(utf8Len), '\0');
        WideCharToMultiByte(
            CP_UTF8, 0, msg.data(), static_cast<int>(msg.size()), utf8.data(), utf8Len, nullptr, nullptr);
        DWORD written = 0;
        WriteFile(hErr, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    }
}

size_t utf8IncompleteTailLength(const std::string& data)
{
    if (data.empty()) {
        return 0;
    }
    const size_t n = data.size();
    size_t back = 0;
    while (back < 3 && back < n) {
        const unsigned char c = static_cast<unsigned char>(data[n - 1 - back]);
        if ((c & 0xC0u) != 0x80u) {
            break;
        }
        ++back;
    }
    if (back >= n) {
        return 0;
    }
    const unsigned char lead = static_cast<unsigned char>(data[n - 1 - back]);
    size_t expected = 1;
    if ((lead & 0x80u) == 0x00u) {
        expected = 1;
    } else if ((lead & 0xE0u) == 0xC0u) {
        expected = 2;
    } else if ((lead & 0xF0u) == 0xE0u) {
        expected = 3;
    } else if ((lead & 0xF8u) == 0xF0u) {
        expected = 4;
    } else {
        return 0;
    }
    const size_t available = back + 1;
    return available < expected ? available : 0;
}

void pumpPipeToConsole(winraii::ScopedWinHandle readEnd, HANDLE hConsole)
{
    std::string pending;
    char buf[4096];
    DWORD bytesRead = 0;
    while (ReadFile(readEnd.get(), buf, sizeof(buf), &bytesRead, nullptr) != 0 && bytesRead > 0) {
        pending.append(buf, bytesRead);
        const size_t tail = utf8IncompleteTailLength(pending);
        const size_t flushLen = pending.size() - tail;
        if (flushLen > 0) {
            writeUtf8ChunkToConsole(hConsole, std::string_view(pending.data(), flushLen));
            pending.erase(0, flushLen);
        }
    }
    if (!pending.empty()) {
        writeUtf8ChunkToConsole(hConsole, pending);
    }
}

winraii::ScopedWinHandle duplicateInheritable(HANDLE source)
{
    if (source == nullptr || source == INVALID_HANDLE_VALUE) {
        return {};
    }
    winraii::ScopedWinHandle dup;
    if (DuplicateHandle(GetCurrentProcess(), source, GetCurrentProcess(), dup.put(),
                        0, TRUE, DUPLICATE_SAME_ACCESS) == 0) {
        return {};
    }
    return dup;
}

winraii::ScopedWinHandle openInheritableNul(DWORD desiredAccess)
{
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE h = CreateFileW(L"NUL", desiredAccess, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return {};
    }
    return winraii::ScopedWinHandle(h);
}

std::wstring locateSiblingCompareExe()
{
    std::vector<wchar_t> buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return {};
        }
        if (len < buf.size() - 1) {
            std::wstring path(buf.data(), len);
            const size_t sep = path.find_last_of(L"\\/");
            if (sep == std::wstring::npos) {
                return L"Compare.exe";
            }
            return path.substr(0, sep + 1) + L"Compare.exe";
        }
        if (buf.size() >= 32768) {
            return {};
        }
        buf.resize(buf.size() * 2, L'\0');
    }
}

std::wstring extractRawArgumentTail()
{
    const wchar_t* cmd = GetCommandLineW();
    if (!cmd) {
        return {};
    }
    const wchar_t* p = cmd;
    while (*p == L' ' || *p == L'\t') {
        ++p;
    }
    bool inQuotes = false;
    while (*p != L'\0') {
        if (*p == L'"') {
            inQuotes = !inQuotes;
        } else if (!inQuotes && (*p == L' ' || *p == L'\t')) {
            break;
        }
        ++p;
    }
    return std::wstring(p);
}

bool argEquals(const wchar_t* a, const wchar_t* b)
{
    return std::wcscmp(a, b) == 0;
}

enum class LaunchMode {
    CliSync,
    GuiBlocking,
    GuiDetached
};

LaunchMode classifyArgs(int argc, wchar_t* argv[])
{
    bool isExplorerShell = false;
    bool isCli = false;
    bool isGuiWait = false;
    bool hasSvnLabel = false;

    for (int i = 1; i < argc; ++i) {
        const wchar_t* arg = argv[i];
        if (argEquals(arg, L"--shell-select-left")
            || argEquals(arg, L"--shell-compare-to")
            || argEquals(arg, L"--shell-compare-selected")) {
            isExplorerShell = true;
        }
        if (argEquals(arg, L"--merge") || argEquals(arg, L"--wait")) {
            isGuiWait = true;
        }
        if (argEquals(arg, L"-L")) {
            hasSvnLabel = true;
        }
        if (argEquals(arg, L"--binary-compare")
            || argEquals(arg, L"--text-compare")
            || argEquals(arg, L"--text-merge")
            || argEquals(arg, L"--table-compare")
            || argEquals(arg, L"--executable-compare")
            || argEquals(arg, L"--media-compare")
            || argEquals(arg, L"--registry-compare")
            || argEquals(arg, L"--folder-compare")
            || argEquals(arg, L"--folder-sync")
            || argEquals(arg, L"--folder-merge")
            || argEquals(arg, L"--image-compare")
            || argEquals(arg, L"--archive-compare")
            || argEquals(arg, L"--auto-compare")
            || argEquals(arg, L"--script")
            || (arg[0] == L'@' && arg[1] != L'\0')
            || argEquals(arg, L"--cli-batch-stdin")
            || argEquals(arg, L"--cli-help")
            || argEquals(arg, L"--help")
            || argEquals(arg, L"-h")
            || argEquals(arg, L"-?")
            || argEquals(arg, L"/?")
            || argEquals(arg, L"--cli-version")
            || argEquals(arg, L"--version")
            || argEquals(arg, L"-v")) {
            isCli = true;
        }
    }

    if (!isExplorerShell && isCli) {
        return LaunchMode::CliSync;
    }
    const bool isFiveArgMergeTool = !isExplorerShell && argc == 6 && argv[1][0] != L'-';
    const bool isSvnDiff = !isExplorerShell && argc >= 7 && hasSvnLabel;
    if (isGuiWait || isFiveArgMergeTool || isSvnDiff) {
        return LaunchMode::GuiBlocking;
    }
    return LaunchMode::GuiDetached;
}

struct ScopedCtrlHandler final {
    bool installed = false;
    ScopedCtrlHandler() noexcept { installed = SetConsoleCtrlHandler(consoleCtrlHandler, TRUE) != 0; }
    ~ScopedCtrlHandler() noexcept
    {
        if (installed) {
            SetConsoleCtrlHandler(consoleCtrlHandler, FALSE);
        }
    }
    ScopedCtrlHandler(const ScopedCtrlHandler&) = delete;
    ScopedCtrlHandler& operator=(const ScopedCtrlHandler&) = delete;
};

int runCliForward(const std::wstring& exePath, std::wstring& cmdLine)
{
    HANDLE hStdIn = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE hStdOut = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE hStdErr = GetStdHandle(STD_ERROR_HANDLE);

    const bool outIsConsole = isConsoleHandle(hStdOut);
    const bool errIsConsole = isConsoleHandle(hStdErr);

    winraii::ScopedWinHandle childIn;
    if (!isConsoleHandle(hStdIn)) {
        childIn = duplicateInheritable(hStdIn);
    }
    if (!childIn) {
        childIn = openInheritableNul(GENERIC_READ);
    }

    winraii::ScopedWinHandle outRead;
    winraii::ScopedWinHandle childOut;
    if (outIsConsole) {
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE r = nullptr;
        HANDLE w = nullptr;
        if (CreatePipe(&r, &w, &sa, 0) != 0) {
            SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
            outRead.reset(r);
            childOut.reset(w);
        }
    } else {
        childOut = duplicateInheritable(hStdOut);
    }
    if (!childOut) {
        childOut = openInheritableNul(GENERIC_WRITE);
    }

    winraii::ScopedWinHandle errRead;
    winraii::ScopedWinHandle childErr;
    if (errIsConsole) {
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE r = nullptr;
        HANDLE w = nullptr;
        if (CreatePipe(&r, &w, &sa, 0) != 0) {
            SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
            errRead.reset(r);
            childErr.reset(w);
        }
    } else {
        childErr = duplicateInheritable(hStdErr);
    }
    if (!childErr) {
        childErr = openInheritableNul(GENERIC_WRITE);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = childIn.get();
    si.hStdOutput = childOut.get();
    si.hStdError = childErr.get();

    PROCESS_INFORMATION pi{};
    if (CreateProcessW(exePath.c_str(), cmdLine.data(), nullptr, nullptr, TRUE,
                       CREATE_SUSPENDED, nullptr, nullptr, &si, &pi) == 0) {
        writeErrorMessage(isEnglishUiPreferred()
                              ? L"Compare: failed to launch Compare.exe in the same directory.\n"
                              : L"Compare: 无法启动同目录下的 Compare.exe。\n");
        return static_cast<int>(kErrorExit);
    }

    winraii::ScopedWinHandle hProcess(pi.hProcess);
    winraii::ScopedWinHandle hThread(pi.hThread);

    winraii::ScopedWinHandle job(CreateJobObjectW(nullptr, nullptr));
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &info, sizeof(info)) != 0
            && AssignProcessToJobObject(job.get(), hProcess.get()) != 0) {
            gChildJob.store(job.get(), std::memory_order_release);
        } else {
            job.reset();
        }
    }
    gChildProcess.store(hProcess.get(), std::memory_order_release);
    ScopedCtrlHandler ctrlGuard;

    // Close child pipe write ends in parent before starting relay threads so EOF propagates cleanly.
    childIn.reset();
    childOut.reset();
    childErr.reset();

    ResumeThread(hThread.get());
    hThread.reset();

    {
        std::jthread outThread;
        std::jthread errThread;
        if (outRead) {
            outThread = std::jthread(pumpPipeToConsole, std::move(outRead), hStdOut);
        }
        if (errRead) {
            errThread = std::jthread(pumpPipeToConsole, std::move(errRead), hStdErr);
        }
        WaitForSingleObject(hProcess.get(), INFINITE);
    }

    gChildJob.store(nullptr, std::memory_order_release);
    gChildProcess.store(nullptr, std::memory_order_release);

    if (gCtrlCanceled.load(std::memory_order_acquire)) {
        return static_cast<int>(kCanceledExit);
    }
    DWORD exitCode = 0;
    if (GetExitCodeProcess(hProcess.get(), &exitCode) == 0) {
        return static_cast<int>(kErrorExit);
    }
    return static_cast<int>(exitCode);
}

int runGuiForward(const std::wstring& exePath, std::wstring& cmdLine, bool waitForExit)
{
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const DWORD flags = waitForExit ? 0u : DETACHED_PROCESS;
    if (CreateProcessW(exePath.c_str(), cmdLine.data(), nullptr, nullptr, FALSE,
                       flags, nullptr, nullptr, &si, &pi) == 0) {
        writeErrorMessage(isEnglishUiPreferred()
                              ? L"Compare: failed to launch Compare.exe in the same directory.\n"
                              : L"Compare: 无法启动同目录下的 Compare.exe。\n");
        return static_cast<int>(kErrorExit);
    }
    winraii::ScopedWinHandle hProcess(pi.hProcess);
    winraii::ScopedWinHandle hThread(pi.hThread);
    if (!waitForExit) {
        return 0;
    }
    WaitForSingleObject(hProcess.get(), INFINITE);
    DWORD exitCode = 0;
    if (GetExitCodeProcess(hProcess.get(), &exitCode) == 0) {
        return static_cast<int>(kErrorExit);
    }
    return static_cast<int>(exitCode);
}

} // namespace

int wmain(int argc, wchar_t* argv[])
{
    const std::wstring exePath = locateSiblingCompareExe();
    if (exePath.empty() || GetFileAttributesW(exePath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        writeErrorMessage(isEnglishUiPreferred()
                              ? L"Compare: Compare.exe not found in the current directory.\n"
                              : L"Compare: 未在当前目录找到 Compare.exe。\n");
        return static_cast<int>(kErrorExit);
    }

    std::wstring cmdLine;
    cmdLine.reserve(exePath.size() + 64);
    cmdLine.push_back(L'"');
    cmdLine.append(exePath);
    cmdLine.push_back(L'"');
    cmdLine.append(extractRawArgumentTail());

    const LaunchMode mode = classifyArgs(argc, argv);
    if (mode == LaunchMode::CliSync) {
        return runCliForward(exePath, cmdLine);
    }
    return runGuiForward(exePath, cmdLine, mode == LaunchMode::GuiBlocking);
}
