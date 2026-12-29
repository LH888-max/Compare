#include "configbundle.h"

#include "apptheme.h"
#include "appversion.h"
#include "atomicdocumentwriter.h"
#include "externalconverter.h"
#include "formatregistry.h"
#include "sessiondefaults.h"

#include <QColor>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace configbundle {

namespace {

constexpr const char* kSchemaId = "compare.config.bundle";
constexpr int kSchemaVersion = 1;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct PaletteRoleName {
    apptheme::DiffColorRole role;
    const char* key;
};

const PaletteRoleName kPaletteRoles[] = {
    {apptheme::DiffColorRole::Equal, "equal"},
    {apptheme::DiffColorRole::Different, "different"},
    {apptheme::DiffColorRole::LeftOnly, "leftOnly"},
    {apptheme::DiffColorRole::RightOnly, "rightOnly"},
    {apptheme::DiffColorRole::Conflict, "conflict"},
    {apptheme::DiffColorRole::MinorDiff, "minorDiff"},
    {apptheme::DiffColorRole::Moved, "moved"}
};

QJsonObject exportPaletteBucket(bool dark)
{
    QJsonObject obj;
    for (const PaletteRoleName& item : kPaletteRoles) {
        obj.insert(QString::fromLatin1(item.key),
                   apptheme::diffColor(item.role, dark).name(QColor::HexRgb));
    }
    return obj;
}

int importPaletteBucket(const QJsonObject& obj, bool dark)
{
    int count = 0;
    for (const PaletteRoleName& item : kPaletteRoles) {
        const QString key = QString::fromLatin1(item.key);
        if (!obj.contains(key)) {
            continue;
        }
        const QColor c(obj.value(key).toString());
        if (c.isValid()) {
            apptheme::setDiffColor(item.role, c, dark);
            ++count;
        }
    }
    return count;
}

} // namespace

QJsonObject exportBundleJson()
{
    QJsonObject root;
    root.insert(QStringLiteral("schema"), QString::fromLatin1(kSchemaId));
    root.insert(QStringLiteral("schemaVersion"), kSchemaVersion);
    root.insert(QStringLiteral("appVersion"), QString::fromLatin1(BINARY_FILE_COMPARER_VERSION));
    root.insert(QStringLiteral("exportedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

    QJsonObject appearance;
    appearance.insert(QStringLiteral("themeMode"), apptheme::modeKey(apptheme::currentMode()));
    appearance.insert(QStringLiteral("accentMode"), apptheme::accentModeKey(apptheme::currentAccentMode()));
    appearance.insert(QStringLiteral("smoothScrolling"), apptheme::smoothScrolling());
    appearance.insert(QStringLiteral("classicMenu"), apptheme::classicMenu());
    appearance.insert(QStringLiteral("startupPage"), apptheme::startupPage());
    appearance.insert(QStringLiteral("monoFontFamily"), apptheme::monoFontFamily());
    appearance.insert(QStringLiteral("monoFontSize"), apptheme::monoFontSize());
    root.insert(QStringLiteral("appearance"), appearance);

    QJsonObject diffPalette;
    diffPalette.insert(QStringLiteral("light"), exportPaletteBucket(false));
    diffPalette.insert(QStringLiteral("dark"), exportPaletteBucket(true));
    root.insert(QStringLiteral("diffPalette"), diffPalette);

    QJsonObject shortcuts;
    const QVector<apptheme::ShortcutEntry> scDefs = apptheme::shortcutDefinitions();
    for (const apptheme::ShortcutEntry& def : scDefs) {
        shortcuts.insert(def.id, apptheme::customShortcut(def.id));
    }
    root.insert(QStringLiteral("shortcuts"), shortcuts);

    QJsonObject formats;
    const QVector<formatregistry::Rule> rules = formatregistry::rules();
    for (const formatregistry::Rule& r : rules) {
        QJsonObject entry;
        entry.insert(QStringLiteral("enabled"), r.enabled);
        QJsonArray masks;
        for (const QString& m : r.masks) {
            masks.append(m);
        }
        entry.insert(QStringLiteral("masks"), masks);
        formats.insert(r.id, entry);
    }
    root.insert(QStringLiteral("formats"), formats);

    root.insert(QStringLiteral("externalConverters"),
                externalconverter::rulesToJson(externalconverter::rules()));

    QJsonObject defaultsObj;
    const QStringList workflows = sessiondefaults::supportedWorkflowIds();
    for (const QString& wf : workflows) {
        if (sessiondefaults::hasDefaultState(wf)) {
            defaultsObj.insert(wf, sessiondefaults::loadDefaultState(wf));
        }
    }
    root.insert(QStringLiteral("sessionDefaults"), defaultsObj);

    return root;
}

bool saveBundleFile(const QString& path, QString* error)
{
    if (path.trimmed().isEmpty()) {
        if (error) {
            *error = text("请指定有效的配置包保存路径。");
        }
        return false;
    }
    const QJsonDocument doc(exportBundleJson());
    return atomicwriter::writeBytes(path, doc.toJson(QJsonDocument::Indented), error);
}

bool applyBundleJson(const QJsonObject& root,
                     ImportSummary* summary,
                     QString* error)
{
    if (root.value(QStringLiteral("schema")).toString() != QLatin1String(kSchemaId)) {
        if (error) {
            *error = text("所选文件不是有效的 Compare 便携配置包（.bfcconfig）。");
        }
        return false;
    }
    const int ver = root.value(QStringLiteral("schemaVersion")).toInt(-1);
    if (ver <= 0 || ver > kSchemaVersion) {
        if (error) {
            *error = text("配置包版本（%1）不受当前版本支持，请升级 Compare 后重试。").arg(ver);
        }
        return false;
    }

    ImportSummary local;

    if (root.value(QStringLiteral("appearance")).isObject()) {
        const QJsonObject ap = root.value(QStringLiteral("appearance")).toObject();
        if (ap.contains(QStringLiteral("themeMode"))) {
            apptheme::setMode(apptheme::parseMode(ap.value(QStringLiteral("themeMode")).toString()));
        }
        if (ap.contains(QStringLiteral("accentMode"))) {
            apptheme::setAccentMode(apptheme::parseAccentMode(ap.value(QStringLiteral("accentMode")).toString()));
        }
        if (ap.contains(QStringLiteral("smoothScrolling"))) {
            apptheme::setSmoothScrolling(ap.value(QStringLiteral("smoothScrolling")).toBool(true));
        }
        if (ap.contains(QStringLiteral("classicMenu"))) {
            apptheme::setClassicMenu(ap.value(QStringLiteral("classicMenu")).toBool(false));
        }
        if (ap.contains(QStringLiteral("startupPage"))) {
            apptheme::setStartupPage(ap.value(QStringLiteral("startupPage")).toString());
        }
        if (ap.contains(QStringLiteral("monoFontFamily"))) {
            apptheme::setMonoFontFamily(ap.value(QStringLiteral("monoFontFamily")).toString());
        }
        if (ap.contains(QStringLiteral("monoFontSize"))) {
            apptheme::setMonoFontSize(ap.value(QStringLiteral("monoFontSize")).toInt(10));
        }
        local.appliedAppearance = true;
    }

    if (root.value(QStringLiteral("diffPalette")).isObject()) {
        const QJsonObject pal = root.value(QStringLiteral("diffPalette")).toObject();
        if (pal.value(QStringLiteral("light")).isObject()) {
            local.appliedPaletteColors += importPaletteBucket(pal.value(QStringLiteral("light")).toObject(), false);
        }
        if (pal.value(QStringLiteral("dark")).isObject()) {
            local.appliedPaletteColors += importPaletteBucket(pal.value(QStringLiteral("dark")).toObject(), true);
        }
    }

    if (root.value(QStringLiteral("shortcuts")).isObject()) {
        const QJsonObject scObj = root.value(QStringLiteral("shortcuts")).toObject();
        const QVector<apptheme::ShortcutEntry> defs = apptheme::shortcutDefinitions();
        for (const apptheme::ShortcutEntry& def : defs) {
            if (!scObj.contains(def.id)) {
                continue;
            }
            const QString seq = scObj.value(def.id).toString().trimmed();
            if (!seq.isEmpty()) {
                apptheme::setCustomShortcut(def.id, seq);
                ++local.appliedShortcuts;
            }
        }
    }

    if (root.value(QStringLiteral("formats")).isObject()) {
        const QJsonObject fmts = root.value(QStringLiteral("formats")).toObject();
        for (auto it = fmts.constBegin(); it != fmts.constEnd(); ++it) {
            if (!it.value().isObject()) {
                continue;
            }
            const QString id = it.key();
            const QJsonObject entry = it.value().toObject();
            if (entry.contains(QStringLiteral("enabled"))) {
                formatregistry::setEnabled(id, entry.value(QStringLiteral("enabled")).toBool(true));
            }
            if (id != QLatin1String("binary") && entry.value(QStringLiteral("masks")).isArray()) {
                QStringList masks;
                const QJsonArray arr = entry.value(QStringLiteral("masks")).toArray();
                for (const QJsonValue& v : arr) {
                    const QString m = v.toString().trimmed();
                    if (!m.isEmpty()) {
                        masks.append(m);
                    }
                }
                if (!masks.isEmpty()) {
                    formatregistry::setMasks(id, masks);
                }
            }
            ++local.appliedFormats;
        }
    }

    if (root.value(QStringLiteral("externalConverters")).isArray()) {
        QVector<externalconverter::Rule> convs =
            externalconverter::rulesFromJson(root.value(QStringLiteral("externalConverters")).toArray());
        for (externalconverter::Rule& rule : convs) {
            if (rule.enabled) {
                ++local.disabledConverters;
            }
            rule.enabled = false;
        }
        externalconverter::setRules(convs);
        local.appliedConverters = convs.size();
    }

    if (root.value(QStringLiteral("sessionDefaults")).isObject()) {
        const QJsonObject defs = root.value(QStringLiteral("sessionDefaults")).toObject();
        const QStringList supported = sessiondefaults::supportedWorkflowIds();
        for (const QString& wf : supported) {
            if (defs.value(wf).isObject()) {
                if (sessiondefaults::saveDefaultState(wf, defs.value(wf).toObject())) {
                    ++local.appliedSessionDefaults;
                }
            }
        }
    }

    apptheme::invalidateCaches();
    if (summary) {
        *summary = local;
    }
    return true;
}

bool loadBundleFile(const QString& path,
                    ImportSummary* summary,
                    QString* error)
{
    constexpr qint64 kMaxBundleBytes = 8ll * 1024ll * 1024ll;
    QByteArray raw;
    QString readErr;
    if (!QFileInfo::exists(path)
        || !atomicwriter::readBoundedFile(path, kMaxBundleBytes, &raw, &readErr)) {
        if (error) {
            *error = readErr.isEmpty()
                ? (text("无法打开配置包文件：") + path)
                : (text("无法打开配置包文件：") + readErr);
        }
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = text("配置包 JSON 格式无效：") + parseErr.errorString();
        }
        return false;
    }
    return applyBundleJson(doc.object(), summary, error);
}

} // namespace configbundle
