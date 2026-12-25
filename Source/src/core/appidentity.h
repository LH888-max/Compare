#ifndef BFC_APPIDENTITY_H
#define BFC_APPIDENTITY_H

namespace appidentity {

inline constexpr const char* kOrganization = "LiHao";
inline constexpr const char* kApplication = "Compare";
inline constexpr const char* kDisplayName = "Compare";

inline constexpr const wchar_t* kAppMutexName = L"CompareAppMutex_7E8E6F2B";
inline constexpr const wchar_t* kShellPairMutexName = L"CompareShellPairMutex_7E8E6F2B";
inline constexpr const wchar_t* kExplorerPairMutexName = L"Local\\Compare_ExplorerPairMutex_v1";

inline constexpr const char* kPortableConfigEnvVar = "COMPARE_CONFIG_FILE";
inline constexpr const char* kPortableModeEnvVar = "COMPARE_PORTABLE";
inline constexpr const char* kPortableIniFileName = "Compare.ini";
inline constexpr const char* kPortableFlagFileName = "portable.flag";

} // namespace appidentity

#endif // BFC_APPIDENTITY_H
