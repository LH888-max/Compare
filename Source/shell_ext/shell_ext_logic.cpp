#include "shell_ext_logic.h"
#include "shell_ext_guids.h"
#include "../src/core/winhandle.h"

#include <algorithm>
#include <cwctype>
#include <fstream>

namespace shell_ext {

namespace {

bool isDriveRoot(const std::wstring& path)
{
    return path.size() == 3
           && std::iswalpha(static_cast<wint_t>(path[0])) != 0
           && path[1] == L':'
           && (path[2] == L'\\' || path[2] == L'/');
}

std::wstring stripTrailingSeparators(std::wstring path)
{
    while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/')) {
        path.pop_back();
    }
    return path;
}

std::wstring resolveSubKey(const std::wstring& subKeyOverride)
{
    if (!subKeyOverride.empty()) {
        return subKeyOverride;
    }
    return activeStateSubKey();
}

} // namespace

PathKind probePathKind(const std::wstring& path)
{
    if (path.empty()) {
        return PathKind::Missing;
    }
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return PathKind::Missing;
    }
    if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return PathKind::Directory;
    }
    return PathKind::File;
}

std::wstring normalizeLocalPath(const std::wstring& path)
{
    if (path.empty()) {
        return std::wstring();
    }
    DWORD required = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (required == 0) {
        return std::wstring();
    }
    std::wstring buffer(required, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), required, buffer.data(), nullptr);
    if (written == 0 || written >= required) {
        return std::wstring();
    }
    buffer.resize(written);
    const DWORD longRequired = GetLongPathNameW(buffer.c_str(), nullptr, 0);
    if (longRequired > 0) {
        std::wstring longBuf(longRequired, L'\0');
        const DWORD longWritten = GetLongPathNameW(buffer.c_str(), longBuf.data(), longRequired);
        if (longWritten > 0 && longWritten < longRequired) {
            longBuf.resize(longWritten);
            buffer = std::move(longBuf);
        }
    }
    std::replace(buffer.begin(), buffer.end(), L'/', L'\\');
    if (isDriveRoot(buffer)) {
        buffer[2] = L'\\';
        return buffer;
    }
    return stripTrailingSeparators(std::move(buffer));
}

bool pathsEqualIgnoreCase(const std::wstring& lhs, const std::wstring& rhs)
{
    return CompareStringOrdinal(lhs.c_str(),
                                static_cast<int>(lhs.size()),
                                rhs.c_str(),
                                static_cast<int>(rhs.size()),
                                TRUE)
           == CSTR_EQUAL;
}

std::wstring extractDisplayName(const std::wstring& path)
{
    if (path.empty()) {
        return std::wstring();
    }
    const std::wstring cleaned = isDriveRoot(path) ? path : stripTrailingSeparators(path);
    if (isDriveRoot(cleaned)) {
        return cleaned;
    }
    const std::size_t pos = cleaned.find_last_of(L"\\/");
    if (pos == std::wstring::npos || pos + 1 >= cleaned.size()) {
        return cleaned;
    }
    return cleaned.substr(pos + 1);
}

std::wstring truncateMiddle(const std::wstring& text, std::size_t maxChars)
{
    if (text.size() <= maxChars || maxChars < 7) {
        return text;
    }
    const std::size_t head = (maxChars - 3) / 2 + 1;
    const std::size_t tail = maxChars - 3 - head;
    return text.substr(0, head) + L"..." + text.substr(text.size() - tail);
}

std::wstring readPortableUiLanguage()
{
    HMODULE selfModule = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&readPortableUiLanguage),
            &selfModule)
        || !selfModule) {
        return std::wstring();
    }
    const std::wstring exePath = resolveCompareExecutablePath(selfModule);
    const std::size_t slash = exePath.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return std::wstring();
    }
    const std::wstring dir = exePath.substr(0, slash + 1);
    const std::wstring flagPath = dir + L"portable.flag";
    const std::wstring iniPath = dir + L"Compare.ini";
    if (GetFileAttributesW(flagPath.c_str()) == INVALID_FILE_ATTRIBUTES
        && GetFileAttributesW(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return std::wstring();
    }
    wchar_t buf[64] = {};
    const DWORD len = GetPrivateProfileStringW(
        L"app", L"language", L"", buf, static_cast<DWORD>(std::size(buf)), iniPath.c_str());
    if (len > 0 && len < std::size(buf)) {
        return std::wstring(buf, len);
    }
    return std::wstring();
}

std::wstring normalizeShellLanguage(const std::wstring& raw)
{
    std::wstring s = raw;
    while (!s.empty() && std::iswspace(static_cast<wint_t>(s.front()))) {
        s.erase(s.begin());
    }
    while (!s.empty() && std::iswspace(static_cast<wint_t>(s.back()))) {
        s.pop_back();
    }
    if (s.empty()) {
        return std::wstring(kDefaultUiLanguage);
    }
    for (wchar_t& ch : s) {
        if (ch == L'-') {
            ch = L'_';
        }
    }
    if (_wcsicmp(s.c_str(), L"auto") == 0 || _wcsicmp(s.c_str(), L"system") == 0) {
        return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE
            ? std::wstring(L"zh_CN")
            : std::wstring(L"en_US");
    }
    if (s.size() >= 2
        && (s[0] == L'e' || s[0] == L'E')
        && (s[1] == L'n' || s[1] == L'N')) {
        return std::wstring(L"en_US");
    }
    if (s.size() >= 2
        && (s[0] == L'z' || s[0] == L'Z')
        && (s[1] == L'h' || s[1] == L'H')) {
        return std::wstring(L"zh_CN");
    }
    return std::wstring(kDefaultUiLanguage);
}

std::wstring readUiLanguage(const std::wstring& subKeyOverride)
{
    if (subKeyOverride.empty()) {
        wchar_t envBuf[64] = {};
        const DWORD envLen = GetEnvironmentVariableW(
            L"BFC_FORCE_LANGUAGE", envBuf, static_cast<DWORD>(std::size(envBuf)));
        if (envLen > 0 && envLen < std::size(envBuf)) {
            return normalizeShellLanguage(std::wstring(envBuf, envLen));
        }
        const std::wstring portableLang = readPortableUiLanguage();
        if (!portableLang.empty()) {
            return normalizeShellLanguage(portableLang);
        }
    }
    const std::wstring subKey = subKeyOverride.empty()
        ? std::wstring(kDefaultAppStateSubKey)
        : subKeyOverride;
    winraii::ScopedRegKey key;
    if (winraii::ScopedRegKey::open(HKEY_CURRENT_USER, subKey.c_str(), KEY_QUERY_VALUE, &key)
        != ERROR_SUCCESS) {
        return std::wstring(kDefaultUiLanguage);
    }
    DWORD type = 0;
    DWORD byteSize = 0;
    if (RegQueryValueExW(key.get(), kLanguageValueName, nullptr, &type, nullptr, &byteSize)
            == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ)
        && byteSize >= sizeof(wchar_t)
        && byteSize <= 256) {
        std::wstring raw(byteSize / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(key.get(),
                             kLanguageValueName,
                             nullptr,
                             &type,
                             reinterpret_cast<LPBYTE>(raw.data()),
                             &byteSize)
            == ERROR_SUCCESS) {
            while (!raw.empty() && raw.back() == L'\0') {
                raw.pop_back();
            }
            if (!raw.empty()) {
                return normalizeShellLanguage(raw);
            }
        }
    }
    return std::wstring(kDefaultUiLanguage);
}

const ShellStrings& shellStrings(const std::wstring& language)
{
    static constexpr ShellStrings kZhCn = {
        L"Compare 对比大师",
        L"与“",
        L"”比较",
        L"选择当前文件夹为左侧",
        L"选择为左侧",
        L"清除已选左侧",
        L"比较所选的 2 个文件夹",
        L"比较所选的 2 个文件",
        L"选择“",
        L"”为左侧",
        L"三方合并所选的 3 个文件夹（左/右/基准）",
        L"三方合并所选的 3 个文件（左/右/基准）",
        L"仅比较前 2 项",
        L"Compare 对比大师",
        L"已设为左侧对比项：",
        L"\n接下来右键另一个文件或文件夹，点击“与左侧比较”即可开始。"
    };
    static constexpr ShellStrings kEnUs = {
        L"Compare",
        L"Compare to \"",
        L"\"",
        L"Select Current Folder as Left",
        L"Select Left Side",
        L"Clear Selected Left",
        L"Compare Selected Folders",
        L"Compare Selected Files",
        L"Select \"",
        L"\" as Left",
        L"3-Way Merge Selected Folders (Left/Right/Base)",
        L"3-Way Merge Selected Files (Left/Right/Base)",
        L"Compare First 2 Items",
        L"Compare",
        L"Selected as left side: ",
        L"\nRight-click another file or folder and choose \"Compare to\" to start."
    };
    const std::wstring norm = language.empty()
        ? std::wstring(kDefaultUiLanguage)
        : normalizeShellLanguage(language);
    if (norm == L"en_US") {
        return kEnUs;
    }
    return kZhCn;
}

std::wstring activeStateSubKey()
{
    wchar_t envBuf[512] = {};
    const DWORD len = GetEnvironmentVariableW(
        kStateSubKeyOverrideEnv, envBuf, static_cast<DWORD>(std::size(envBuf)));
    if (len > 0 && len < std::size(envBuf)) {
        return std::wstring(envBuf, len);
    }
    return std::wstring(kDefaultExplorerStateSubKey);
}

std::wstring readSelectedLeftPath(const std::wstring& subKeyOverride)
{
    const std::wstring subKey = resolveSubKey(subKeyOverride);
    winraii::ScopedRegKey key;
    if (winraii::ScopedRegKey::open(HKEY_CURRENT_USER, subKey.c_str(), KEY_QUERY_VALUE, &key)
        != ERROR_SUCCESS) {
        return std::wstring();
    }
    DWORD type = 0;
    DWORD byteSize = 0;
    std::wstring value;
    const LONG querySize = RegQueryValueExW(
        key.get(), kSelectedLeftValueName, nullptr, &type, nullptr, &byteSize);
    if (querySize == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ)
        && byteSize >= sizeof(wchar_t)) {
        std::wstring raw(byteSize / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(key.get(),
                             kSelectedLeftValueName,
                             nullptr,
                             &type,
                             reinterpret_cast<LPBYTE>(raw.data()),
                             &byteSize)
            == ERROR_SUCCESS) {
            while (!raw.empty() && raw.back() == L'\0') {
                raw.pop_back();
            }
            value = normalizeLocalPath(raw);
        }
    }
    return value;
}

bool writeSelectedLeftPath(const std::wstring& path, const std::wstring& subKeyOverride)
{
    const std::wstring normalized = normalizeLocalPath(path);
    if (normalized.empty() || probePathKind(normalized) == PathKind::Missing) {
        return false;
    }
    const std::wstring subKey = resolveSubKey(subKeyOverride);
    winraii::ScopedRegKey key;
    if (winraii::ScopedRegKey::create(HKEY_CURRENT_USER, subKey.c_str(), KEY_SET_VALUE, &key)
        != ERROR_SUCCESS) {
        return false;
    }
    const DWORD byteSize = static_cast<DWORD>((normalized.size() + 1) * sizeof(wchar_t));
    const LONG rc = RegSetValueExW(key.get(),
                                   kSelectedLeftValueName,
                                   0,
                                   REG_SZ,
                                   reinterpret_cast<const BYTE*>(normalized.c_str()),
                                   byteSize);
    return rc == ERROR_SUCCESS;
}

bool clearSelectedLeftPath(const std::wstring& subKeyOverride)
{
    const std::wstring subKey = resolveSubKey(subKeyOverride);
    winraii::ScopedRegKey key;
    if (winraii::ScopedRegKey::open(HKEY_CURRENT_USER, subKey.c_str(), KEY_SET_VALUE, &key)
        != ERROR_SUCCESS) {
        return true;
    }
    const LONG rc = RegDeleteValueW(key.get(), kSelectedLeftValueName);
    return rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
}

std::vector<MenuEntry> buildMenuPlan(const SelectionSnapshot& selection,
                                     const std::wstring& savedLeftPath)
{
    std::vector<MenuEntry> entries;
    if (selection.paths.empty() || selection.paths.size() > 3) {
        return entries;
    }

    std::vector<std::wstring> normalizedPaths;
    normalizedPaths.reserve(selection.paths.size());
    PathKind commonKind = PathKind::Missing;
    for (const std::wstring& raw : selection.paths) {
        const std::wstring norm = normalizeLocalPath(raw);
        const PathKind kind = probePathKind(norm);
        if (kind == PathKind::Missing) {
            return {};
        }
        if (commonKind == PathKind::Missing) {
            commonKind = kind;
        } else if (commonKind != kind) {
            // Mixed files and directories cannot be directly compared.
            return {};
        }
        normalizedPaths.push_back(norm);
    }

    const std::wstring normLeft = normalizeLocalPath(savedLeftPath);
    const PathKind leftKind = probePathKind(normLeft);
    const bool hasValidLeft = (leftKind != PathKind::Missing);

    const ShellStrings& s = shellStrings(readUiLanguage());

    if (normalizedPaths.size() == 1) {
        const std::wstring& current = normalizedPaths[0];
        if (hasValidLeft && leftKind == commonKind && !pathsEqualIgnoreCase(normLeft, current)) {
            const std::wstring shortName = truncateMiddle(extractDisplayName(normLeft));
            MenuEntry compareLeft;
            compareLeft.action = ActionKind::CompareToLeft;
            compareLeft.canonicalGuid = kGuidCmdCompareToLeft;
            compareLeft.title = std::wstring(s.compareToLeftPrefix) + shortName + s.compareToLeftSuffix;
            compareLeft.launchArgs = {normLeft, current};
            entries.push_back(std::move(compareLeft));
        }

        MenuEntry selectLeft;
        selectLeft.action = ActionKind::SelectLeft;
        selectLeft.canonicalGuid = kGuidCmdSelectLeft;
        selectLeft.title = selection.isBackground ? s.selectBackgroundAsLeft : s.selectAsLeft;
        selectLeft.selectPath = current;
        entries.push_back(std::move(selectLeft));

        if (hasValidLeft) {
            MenuEntry clearEntry;
            clearEntry.action = ActionKind::ClearLeft;
            clearEntry.canonicalGuid = kGuidCmdClearLeft;
            clearEntry.title = s.clearLeft;
            entries.push_back(std::move(clearEntry));
        }
        return entries;
    }

    if (normalizedPaths.size() == 2) {
        MenuEntry compareTwo;
        compareTwo.action = ActionKind::CompareSelectedTwo;
        compareTwo.canonicalGuid = kGuidCmdCompareSelected;
        compareTwo.title = (commonKind == PathKind::Directory)
                               ? s.compareTwoFolders
                               : s.compareTwoFiles;
        compareTwo.launchArgs = {normalizedPaths[0], normalizedPaths[1]};
        entries.push_back(std::move(compareTwo));

        MenuEntry selectFirst;
        selectFirst.action = ActionKind::SelectLeft;
        selectFirst.canonicalGuid = kGuidCmdSelectLeft;
        selectFirst.title = std::wstring(s.selectNamedPrefix)
                            + truncateMiddle(extractDisplayName(normalizedPaths[0]), 28)
                            + s.selectNamedSuffix;
        selectFirst.selectPath = normalizedPaths[0];
        entries.push_back(std::move(selectFirst));
        return entries;
    }

    // 3 items of the same kind -> standard left right base 3-way merge
    MenuEntry mergeThree;
    mergeThree.action = ActionKind::MergeSelectedThree;
    mergeThree.canonicalGuid = kGuidCmdMergeThree;
    mergeThree.title = (commonKind == PathKind::Directory)
                           ? s.mergeThreeFolders
                           : s.mergeThreeFiles;
    mergeThree.launchArgs = {normalizedPaths[0], normalizedPaths[1], normalizedPaths[2]};
    entries.push_back(std::move(mergeThree));

    MenuEntry compareFirstTwo;
    compareFirstTwo.action = ActionKind::CompareSelectedTwo;
    compareFirstTwo.canonicalGuid = kGuidCmdCompareSelected;
    compareFirstTwo.title = s.compareFirstTwo;
    compareFirstTwo.launchArgs = {normalizedPaths[0], normalizedPaths[1]};
    entries.push_back(std::move(compareFirstTwo));

    return entries;
}

std::wstring quoteWindowsArgument(const std::wstring& arg)
{
    if (arg.empty()) {
        return L"\"\"";
    }
    const bool needsQuotes = arg.find_first_of(L" \t\n\v\"") != std::wstring::npos
                             || arg.back() == L'\\';
    if (!needsQuotes) {
        return arg;
    }
    std::wstring result;
    result.push_back(L'"');
    std::size_t backslashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            result.append(backslashes * 2 + 1, L'\\');
            result.push_back(L'"');
            backslashes = 0;
        } else {
            if (backslashes > 0) {
                result.append(backslashes, L'\\');
                backslashes = 0;
            }
            result.push_back(ch);
        }
    }
    if (backslashes > 0) {
        result.append(backslashes * 2, L'\\');
    }
    result.push_back(L'"');
    return result;
}

std::wstring buildCompareCommandLine(const std::wstring& executablePath,
                                     const std::vector<std::wstring>& args)
{
    std::wstring cmd = quoteWindowsArgument(executablePath);
    for (const std::wstring& arg : args) {
        cmd.push_back(L' ');
        cmd.append(quoteWindowsArgument(arg));
    }
    return cmd;
}

std::wstring resolveCompareExecutablePath(HMODULE moduleHandle)
{
    wchar_t modulePath[MAX_PATH * 4] = {};
    const DWORD len = GetModuleFileNameW(
        moduleHandle, modulePath, static_cast<DWORD>(std::size(modulePath)));
    if (len == 0 || len >= std::size(modulePath)) {
        return std::wstring();
    }
    std::wstring path(modulePath, len);
    const std::size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return std::wstring();
    }
    return path.substr(0, slash + 1) + L"Compare.exe";
}

bool launchCompareProcess(const std::wstring& executablePath,
                          const std::vector<std::wstring>& args)
{
    if (executablePath.empty() || probePathKind(executablePath) != PathKind::File) {
        return false;
    }
    std::wstring cmdLine = buildCompareCommandLine(executablePath, args);
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    const BOOL ok = CreateProcessW(executablePath.c_str(),
                                   mutableCmd.data(),
                                   nullptr,
                                   nullptr,
                                   FALSE,
                                   0,
                                   nullptr,
                                   nullptr,
                                   &si,
                                   &pi);
    if (!ok) {
        return false;
    }
    const winraii::ScopedWinHandle threadHandle(pi.hThread);
    const winraii::ScopedWinHandle processHandle(pi.hProcess);
    return true;
}

} // namespace shell_ext
