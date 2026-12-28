#ifndef COMPARE_SHELL_EXT_GUIDS_H
#define COMPARE_SHELL_EXT_GUIDS_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace shell_ext {

// {6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}
inline constexpr CLSID kClsidCompareRootCommand = {
    0x6a7e4c91,
    0x9b42,
    0x4d8e,
    {0xa1, 0x5f, 0x8e, 0x3b, 0x5c, 0x2d, 0x7f, 0x10}};

inline constexpr wchar_t kClsidCompareRootCommandText[] =
    L"{6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F10}";

// {6A7E4C91-9B42-4D8E-A15F-8E3B5C2D7F11} .. 15 for subcommands
inline constexpr GUID kGuidCmdSelectLeft = {
    0x6a7e4c91, 0x9b42, 0x4d8e, {0xa1, 0x5f, 0x8e, 0x3b, 0x5c, 0x2d, 0x7f, 0x11}};
inline constexpr GUID kGuidCmdCompareToLeft = {
    0x6a7e4c91, 0x9b42, 0x4d8e, {0xa1, 0x5f, 0x8e, 0x3b, 0x5c, 0x2d, 0x7f, 0x12}};
inline constexpr GUID kGuidCmdCompareSelected = {
    0x6a7e4c91, 0x9b42, 0x4d8e, {0xa1, 0x5f, 0x8e, 0x3b, 0x5c, 0x2d, 0x7f, 0x13}};
inline constexpr GUID kGuidCmdMergeThree = {
    0x6a7e4c91, 0x9b42, 0x4d8e, {0xa1, 0x5f, 0x8e, 0x3b, 0x5c, 0x2d, 0x7f, 0x14}};
inline constexpr GUID kGuidCmdClearLeft = {
    0x6a7e4c91, 0x9b42, 0x4d8e, {0xa1, 0x5f, 0x8e, 0x3b, 0x5c, 0x2d, 0x7f, 0x15}};

// Matches QSettings(UserScope, "LiHao", "Compare") key "explorer/selectedLeftPath"
inline constexpr wchar_t kDefaultExplorerStateSubKey[] =
    L"Software\\LiHao\\Compare\\explorer";
inline constexpr wchar_t kSelectedLeftValueName[] = L"selectedLeftPath";
inline constexpr wchar_t kStateSubKeyOverrideEnv[] = L"COMPARE_SHELLEXT_REG_SUBKEY";

// Shared UI language preference key matching Compare.exe ("app/language") and Compare.iss
inline constexpr wchar_t kDefaultAppStateSubKey[] =
    L"Software\\LiHao\\Compare\\app";
inline constexpr wchar_t kLanguageValueName[] = L"language";
inline constexpr wchar_t kDefaultUiLanguage[] = L"zh_CN";

} // namespace shell_ext

#endif // COMPARE_SHELL_EXT_GUIDS_H
