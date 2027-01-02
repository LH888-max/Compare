#ifndef COMPARE_SHELL_EXT_LOGIC_H
#define COMPARE_SHELL_EXT_LOGIC_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>
#include <vector>

namespace shell_ext {

enum class PathKind {
    Missing,
    File,
    Directory
};

enum class ActionKind {
    SelectLeft,
    CompareToLeft,
    CompareSelectedTwo,
    MergeSelectedThree,
    ClearLeft
};

struct MenuEntry {
    ActionKind action = ActionKind::SelectLeft;
    GUID canonicalGuid = {};
    std::wstring title;
    std::vector<std::wstring> launchArgs;
    std::wstring selectPath;
    bool enabled = true;
};

struct SelectionSnapshot {
    std::vector<std::wstring> paths;
    bool isBackground = false;
};

PathKind probePathKind(const std::wstring& path);
std::wstring normalizeLocalPath(const std::wstring& path);
bool pathsEqualIgnoreCase(const std::wstring& lhs, const std::wstring& rhs);
std::wstring extractDisplayName(const std::wstring& path);
std::wstring truncateMiddle(const std::wstring& text, std::size_t maxChars = 36);

struct ShellStrings {
    const wchar_t* rootTitle;
    const wchar_t* compareToLeftPrefix;
    const wchar_t* compareToLeftSuffix;
    const wchar_t* selectBackgroundAsLeft;
    const wchar_t* selectAsLeft;
    const wchar_t* clearLeft;
    const wchar_t* compareTwoFolders;
    const wchar_t* compareTwoFiles;
    const wchar_t* selectNamedPrefix;
    const wchar_t* selectNamedSuffix;
    const wchar_t* mergeThreeFolders;
    const wchar_t* mergeThreeFiles;
    const wchar_t* compareFirstTwo;
    const wchar_t* selectedLeftNotifyTitle;
    const wchar_t* selectedLeftNotifyPrefix;
    const wchar_t* selectedLeftNotifySuffix;
};

std::wstring readUiLanguage(const std::wstring& subKeyOverride = std::wstring());
const ShellStrings& shellStrings(const std::wstring& language = std::wstring());

std::wstring activeStateSubKey();
std::wstring readSelectedLeftPath(const std::wstring& subKeyOverride = std::wstring());
bool writeSelectedLeftPath(const std::wstring& path,
                           const std::wstring& subKeyOverride = std::wstring());
bool clearSelectedLeftPath(const std::wstring& subKeyOverride = std::wstring());

std::vector<MenuEntry> buildMenuPlan(const SelectionSnapshot& selection,
                                     const std::wstring& savedLeftPath);

std::wstring quoteWindowsArgument(const std::wstring& arg);
std::wstring buildCompareCommandLine(const std::wstring& executablePath,
                                     const std::vector<std::wstring>& args);
std::wstring resolveCompareExecutablePath(HMODULE moduleHandle);
bool launchCompareProcess(const std::wstring& executablePath,
                          const std::vector<std::wstring>& args);

} // namespace shell_ext

#endif // COMPARE_SHELL_EXT_LOGIC_H
