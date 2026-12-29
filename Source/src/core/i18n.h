#ifndef BFC_I18N_H
#define BFC_I18N_H

#include <QString>
#include <string>

namespace i18n {

// Shared language preference key across Compare.exe, CompareShellExt.dll, and Compare.iss.
// Windows registry path under settingsstore ("LiHao", "Compare"): HKCU\Software\LiHao\Compare\app\language
inline constexpr const char* kLanguageSettingKey = "app/language";
inline constexpr const char* kAutoLanguage = "auto";
inline constexpr const char* kChineseLanguage = "zh_CN";
inline constexpr const char* kEnglishLanguage = "en_US";
inline constexpr const char* kDefaultLanguage = "zh_CN";
inline constexpr const char* kForceLanguageEnv = "BFC_FORCE_LANGUAGE";

// Stable internal token representing the uncategorized/default session folder in UI models.
// Persistence always stores an empty string (removes the folder key).
inline constexpr const char* kDefaultSessionFolderToken = "__default__";

// Zero-overhead translation forwarding entry points.
// With no .qm translator installed (zh_CN), QCoreApplication::translate returns sourceText as UTF-8.
[[nodiscard]] QString tr(const char* sourceText, const char* context = "Compare");
[[nodiscard]] std::string trStd(const char* sourceText, const char* context = "Compare");

// Marks a static C-string literal for extraction without translating until read time via i18n::tr().
[[nodiscard]] inline constexpr const char* trNoop(const char* sourceText) noexcept
{
    return sourceText;
}

// Normalizes stored preference ("auto", "zh_CN", "en_US"). Empty/unknown defaults to kDefaultLanguage.
[[nodiscard]] QString normalizeLanguageCode(const QString& raw);

// Resolves a preference ("auto" / "zh_CN" / "en_US") into an effective locale ("zh_CN" or "en_US").
[[nodiscard]] QString resolveEffectiveLanguage(const QString& preference);

// Resolves startup effective language honoring BFC_FORCE_LANGUAGE override first, then stored preference.
[[nodiscard]] QString effectiveStartupLanguage(const QString& storedPreference);

// Process-wide active UI language ("zh_CN" or "en_US"), set at startup when translators are installed.
[[nodiscard]] QString activeLanguage();
void setActiveLanguage(const QString& effectiveLanguage);
[[nodiscard]] bool isEnglish();

// Ensures embedded :/i18n/compare_en_US.qm Qt resource is registered even from static bfc_domain.
void ensureResourcesInitialized();

} // namespace i18n

#endif // BFC_I18N_H
