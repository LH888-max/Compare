#ifndef BFC_I18N_H
#define BFC_I18N_H

#include <QString>

namespace i18n {

// Shared language preference key across Compare.exe, CompareShellExt.dll, and Compare.iss.
// Windows registry path under settingsstore ("LiHao", "Compare"): HKCU\Software\LiHao\Compare\app\language
inline constexpr const char* kLanguageSettingKey = "app/language";
inline constexpr const char* kDefaultLanguage = "zh_CN";

// Stable internal token representing the uncategorized/default session folder in UI models.
// Persistence always stores an empty string (removes the folder key).
inline constexpr const char* kDefaultSessionFolderToken = "__default__";

// Thin translation forwarding entry point.
// With no .qm translator installed, QCoreApplication::translate returns sourceText as UTF-8
// with near-zero overhead while keeping all strings ready for future lupdate/.qm extraction.
[[nodiscard]] QString tr(const char* sourceText, const char* context = "Compare");

[[nodiscard]] QString normalizeLanguageCode(const QString& raw);

} // namespace i18n

#endif // BFC_I18N_H
