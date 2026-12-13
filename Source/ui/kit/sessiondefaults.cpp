#include "sessiondefaults.h"

#include "iworkflowpage.h"
#include "settingsstore.h"

#include <QJsonDocument>
#include <QJsonParseError>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString storageKey(const QString& workflowId)
{
    return QStringLiteral("sessionDefaults/") + workflowId;
}

bool isTransientKey(const QString& key)
{
    if (key.endsWith(QLatin1String("Path"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("PathEdit"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("TemporaryDirectory"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("Bookmarks"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("ManualAlignments"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("InputOrigin"), Qt::CaseInsensitive)) {
        return true;
    }
    return false;
}

} // namespace

namespace sessiondefaults {

QStringList supportedWorkflowIds()
{
    return {
        QStringLiteral("binary"),
        QStringLiteral("folder"),
        QStringLiteral("foldersync"),
        QStringLiteral("text"),
        QStringLiteral("merge"),
        QStringLiteral("foldermerge"),
        QStringLiteral("table"),
        QStringLiteral("image"),
        QStringLiteral("archive"),
        QStringLiteral("executable"),
        QStringLiteral("media"),
        QStringLiteral("registry")
    };
}

QString workflowDisplayName(const QString& workflowId)
{
    if (workflowId == QLatin1String("binary")) return text("二进制比较");
    if (workflowId == QLatin1String("folder")) return text("文件夹比较");
    if (workflowId == QLatin1String("foldersync")) return text("文件夹同步");
    if (workflowId == QLatin1String("text")) return text("文本比较");
    if (workflowId == QLatin1String("merge")) return text("三方文本合并");
    if (workflowId == QLatin1String("foldermerge")) return text("三方文件夹合并");
    if (workflowId == QLatin1String("table")) return text("表格比较");
    if (workflowId == QLatin1String("image")) return text("图像比较");
    if (workflowId == QLatin1String("archive")) return text("压缩包比较");
    if (workflowId == QLatin1String("executable")) return text("EXE / DLL 信息比较");
    if (workflowId == QLatin1String("media")) return text("媒体标签比较");
    if (workflowId == QLatin1String("registry")) return text("注册表比较");
    return workflowId;
}

QJsonObject stripTransientKeys(const QJsonObject& state)
{
    QJsonObject clean;
    for (auto it = state.constBegin(); it != state.constEnd(); ++it) {
        if (!isTransientKey(it.key())) {
            clean.insert(it.key(), it.value());
        }
    }
    return clean;
}

bool hasDefaultState(const QString& workflowId)
{
    return !loadDefaultState(workflowId).isEmpty();
}

int customizedFieldCount(const QString& workflowId)
{
    return loadDefaultState(workflowId).size();
}

QJsonObject loadDefaultState(const QString& workflowId)
{
    if (!supportedWorkflowIds().contains(workflowId)) {
        return {};
    }
    QSettings settings = settingsstore::open();
    const QByteArray raw = settings.value(storageKey(workflowId)).toByteArray();
    if (raw.isEmpty()) {
        return {};
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        return {};
    }
    return stripTransientKeys(doc.object());
}

bool saveDefaultState(const QString& workflowId, const QJsonObject& state)
{
    if (!supportedWorkflowIds().contains(workflowId)) {
        return false;
    }
    const QJsonObject clean = stripTransientKeys(state);
    if (clean.isEmpty()) {
        return false;
    }
    QSettings settings = settingsstore::open();
    settings.setValue(storageKey(workflowId),
                      QJsonDocument(clean).toJson(QJsonDocument::Compact));
    settings.sync();
    return settings.status() == QSettings::NoError;
}

void clearDefaultState(const QString& workflowId)
{
    if (workflowId.isEmpty()) return;
    QSettings settings = settingsstore::open();
    settings.remove(storageKey(workflowId));
    settings.sync();
}

void clearAllDefaults()
{
    QSettings settings = settingsstore::open();
    settings.remove(QStringLiteral("sessionDefaults"));
    settings.sync();
}

bool applyToPage(const QString& workflowId, IWorkflowPage* page, QString* error)
{
    if (!page) return false;
    const QJsonObject tmpl = loadDefaultState(workflowId);
    if (tmpl.isEmpty()) {
        return false;
    }
    QJsonObject merged = page->workflowSessionState();
    for (auto it = tmpl.constBegin(); it != tmpl.constEnd(); ++it) {
        merged.insert(it.key(), it.value());
    }
    return page->restoreWorkflowSessionState(merged, error);
}

} // namespace sessiondefaults
