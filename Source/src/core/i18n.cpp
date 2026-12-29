#include "i18n.h"

#include <QCoreApplication>

namespace i18n {

QString tr(const char* sourceText, const char* context)
{
    if (!sourceText) {
        return QString();
    }
    return QCoreApplication::translate(context ? context : "Compare", sourceText);
}

QString normalizeLanguageCode(const QString& raw)
{
    QString code = raw.trimmed();
    if (code.isEmpty()) {
        return QString::fromLatin1(kDefaultLanguage);
    }
    code.replace(QLatin1Char('-'), QLatin1Char('_'));
    if (code.compare(QLatin1String("zh"), Qt::CaseInsensitive) == 0
        || code.compare(QLatin1String("zh_CN"), Qt::CaseInsensitive) == 0
        || code.compare(QLatin1String("zh_Hans"), Qt::CaseInsensitive) == 0
        || code.compare(QLatin1String("zh_Hans_CN"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("zh_CN");
    }
    if (code.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0
        || code.compare(QLatin1String("en_US"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("en_US");
    }
    return QString::fromLatin1(kDefaultLanguage);
}

} // namespace i18n
