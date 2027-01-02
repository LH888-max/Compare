#include "i18n.h"

#include <QCoreApplication>
#include <QLocale>

#include <atomic>
#include <mutex>

static void initCompareTranslationResources()
{
    Q_INIT_RESOURCE(compare_translations);
}

namespace i18n {

namespace {

inline constexpr const char* kForceLanguageEnv = "BFC_FORCE_LANGUAGE";
std::atomic<bool> g_isEnglish{false};

} // namespace

QString tr(const char* sourceText, const char* context)
{
    if (!sourceText) {
        return QString();
    }
    return QCoreApplication::translate(context ? context : "Compare", sourceText);
}

std::string trStd(const char* sourceText, const char* context)
{
    return tr(sourceText, context).toStdString();
}

QString normalizeLanguageCode(const QString& raw)
{
    QString code = raw.trimmed();
    if (code.isEmpty()) {
        return QString::fromLatin1(kDefaultLanguage);
    }
    code.replace(QLatin1Char('-'), QLatin1Char('_'));
    if (code.compare(QLatin1String("auto"), Qt::CaseInsensitive) == 0
        || code.compare(QLatin1String("system"), Qt::CaseInsensitive) == 0) {
        return QString::fromLatin1(kAutoLanguage);
    }
    if (code.compare(QLatin1String("zh"), Qt::CaseInsensitive) == 0
        || code.startsWith(QLatin1String("zh_"), Qt::CaseInsensitive)) {
        return QString::fromLatin1(kChineseLanguage);
    }
    if (code.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0
        || code.startsWith(QLatin1String("en_"), Qt::CaseInsensitive)) {
        return QString::fromLatin1(kEnglishLanguage);
    }
    return QString::fromLatin1(kDefaultLanguage);
}

QString resolveEffectiveLanguage(const QString& preference)
{
    const QString norm = normalizeLanguageCode(preference);
    if (norm == QLatin1String(kAutoLanguage)) {
        const QLocale sys = QLocale::system();
        if (sys.language() == QLocale::Chinese
            || sys.name().startsWith(QLatin1String("zh"), Qt::CaseInsensitive)) {
            return QString::fromLatin1(kChineseLanguage);
        }
        return QString::fromLatin1(kEnglishLanguage);
    }
    return norm;
}

QString effectiveStartupLanguage(const QString& storedPreference)
{
    const QString envOverride = qEnvironmentVariable(kForceLanguageEnv).trimmed();
    if (!envOverride.isEmpty()) {
        return resolveEffectiveLanguage(envOverride);
    }
    return resolveEffectiveLanguage(storedPreference);
}

QString activeLanguage()
{
    return g_isEnglish.load(std::memory_order_acquire)
        ? QString::fromLatin1(kEnglishLanguage)
        : QString::fromLatin1(kChineseLanguage);
}

void setActiveLanguage(const QString& effectiveLanguage)
{
    const QString resolved = resolveEffectiveLanguage(effectiveLanguage);
    g_isEnglish.store(resolved == QLatin1String(kEnglishLanguage), std::memory_order_release);
}

bool isEnglish()
{
    return g_isEnglish.load(std::memory_order_acquire);
}

void ensureResourcesInitialized()
{
    static std::once_flag once;
    std::call_once(once, []() { initCompareTranslationResources(); });
}

} // namespace i18n
