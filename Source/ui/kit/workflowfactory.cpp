#include "workflowfactory.h"
#include "i18n.h"

#include <QHash>
#include <QJsonValue>

#include <algorithm>
#include <cmath>

namespace workflowfactory {

namespace {


QHash<QString, WorkflowDescriptor>& registry()
{
    static QHash<QString, WorkflowDescriptor> s_registry;
    return s_registry;
}

} // namespace

bool validateFields(const QJsonObject& state,
                    const QVector<StateFieldSpec>& fields,
                    QSet<QString>* expectedKeys,
                    QString* error)
{
    for (const StateFieldSpec& field : fields) {
        const QString key = QString::fromLatin1(field.key);
        const QJsonValue value = state.value(key);
        if (expectedKeys) {
            expectedKeys->insert(key);
        }
        if (field.type == StateFieldType::String && !value.isString()) {
            if (error) *error = i18n::tr("工作区文本参数无效：") + key;
            return false;
        }
        if (field.type == StateFieldType::Bool && !value.isBool()) {
            if (error) *error = i18n::tr("工作区开关参数无效：") + key;
            return false;
        }
        if (field.type == StateFieldType::Int || field.type == StateFieldType::Double) {
            if (!value.isDouble() || !std::isfinite(value.toDouble())
                || value.toDouble() < field.minimum
                || value.toDouble() > field.maximum
                || (field.type == StateFieldType::Int
                    && std::floor(value.toDouble()) != value.toDouble())) {
                if (error) *error = i18n::tr("工作区数值参数超出有效范围：") + key;
                return false;
            }
        }
    }
    return true;
}

bool validateExactKeys(const QJsonObject& state,
                       const QSet<QString>& expectedKeys,
                       const QString& workflowId,
                       QString* error)
{
    const QStringList stateKeys = state.keys();
    const QSet<QString> actualKeys(stateKeys.cbegin(), stateKeys.cend());
    if (actualKeys != expectedKeys) {
        if (error) {
            *error = i18n::tr("工作区页面参数缺失或包含未知字段：") + workflowId;
        }
        return false;
    }
    return true;
}

bool readUnsigned64Field(const QJsonObject& state,
                         const QString& key,
                         quint64* value)
{
    const QJsonValue jsonValue = state.value(key);
    if (!jsonValue.isString()) {
        return false;
    }
    const QString raw = jsonValue.toString();
    bool ok = false;
    const quint64 parsed = raw.toULongLong(&ok, 10);
    if (!ok || raw.startsWith(QLatin1Char('-'))) {
        return false;
    }
    if (value) {
        *value = parsed;
    }
    return true;
}

bool checkOptionalBool(const QJsonObject& state,
                       const char* key,
                       const char* errorUtf8,
                       QSet<QString>* expectedKeys,
                       QString* error)
{
    const QString k = QString::fromLatin1(key);
    const QJsonValue val = state.value(k);
    if (val.isUndefined()) {
        return true;
    }
    if (!val.isBool()) {
        if (error) *error = i18n::tr(errorUtf8);
        return false;
    }
    if (expectedKeys) {
        expectedKeys->insert(k);
    }
    return true;
}

bool checkOptionalInt(const QJsonObject& state,
                      const char* key,
                      int minValue,
                      int maxValue,
                      const char* errorUtf8,
                      QSet<QString>* expectedKeys,
                      QString* error)
{
    const QString k = QString::fromLatin1(key);
    const QJsonValue val = state.value(k);
    if (val.isUndefined()) {
        return true;
    }
    const int v = val.toInt(minValue - 1);
    if (!val.isDouble() || val.toDouble() != v || v < minValue || v > maxValue) {
        if (error) *error = i18n::tr(errorUtf8);
        return false;
    }
    if (expectedKeys) {
        expectedKeys->insert(k);
    }
    return true;
}

bool checkOptionalString(const QJsonObject& state,
                         const char* key,
                         int maxLength,
                         const char* errorUtf8,
                         QSet<QString>* expectedKeys,
                         QString* error)
{
    const QString k = QString::fromLatin1(key);
    const QJsonValue val = state.value(k);
    if (val.isUndefined()) {
        return true;
    }
    if (!val.isString() || (maxLength > 0 && val.toString().size() > maxLength)) {
        if (error) *error = i18n::tr(errorUtf8);
        return false;
    }
    if (expectedKeys) {
        expectedKeys->insert(k);
    }
    return true;
}

void registerWorkflows(const QVector<WorkflowDescriptor>& descriptors)
{
    auto& map = registry();
    for (const WorkflowDescriptor& descriptor : descriptors) {
        if (!descriptor.id.isEmpty()) {
            map.insert(descriptor.id, descriptor);
        }
    }
}

QStringList registeredWorkflowIds()
{
    const auto& map = registry();
    QStringList ids;
    ids.reserve(map.size());
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        ids.append(it.key());
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

const WorkflowDescriptor* findWorkflow(const QString& workflowId)
{
    const auto& map = registry();
    const auto it = map.constFind(workflowId);
    return it == map.cend() ? nullptr : &it.value();
}

QString workflowTitle(const QString& workflowId)
{
    const WorkflowDescriptor* descriptor = findWorkflow(workflowId);
    if (!descriptor || descriptor->title.isEmpty()) {
        return QString();
    }
    return i18n::tr(descriptor->title.toUtf8().constData());
}

QString primaryFocusObjectName(const QString& workflowId)
{
    const WorkflowDescriptor* descriptor = findWorkflow(workflowId);
    return descriptor ? descriptor->primaryFocusObjectName : QString();
}

QStringList visibleSessionPaths(const QString& workflowId, const QJsonObject& state)
{
    const WorkflowDescriptor* descriptor = findWorkflow(workflowId);
    if (!descriptor) {
        return {QString(), QString()};
    }
    return {
        descriptor->leftPathKey.isEmpty() ? QString() : state.value(descriptor->leftPathKey).toString(),
        descriptor->rightPathKey.isEmpty() ? QString() : state.value(descriptor->rightPathKey).toString()
    };
}

QStringList monitoredSessionPaths(const QString& workflowId, const QJsonObject& state)
{
    QStringList paths = visibleSessionPaths(workflowId, state);
    const QString basePath = state.value(QStringLiteral("basePathEdit")).toString().trimmed();
    if (!basePath.isEmpty() && !paths.contains(basePath)) {
        paths.append(basePath);
    }
    return paths;
}

bool supportsLiveWatch(const QString& workflowId)
{
    return workflowId == QLatin1String("text")
        || workflowId == QLatin1String("text_merge")
        || workflowId == QLatin1String("table")
        || workflowId == QLatin1String("binary")
        || workflowId == QLatin1String("image")
        || workflowId == QLatin1String("folder")
        || workflowId == QLatin1String("folder_merge");
}

bool validateWorkflowState(const QString& workflowId,
                           const QJsonObject& state,
                           QString* error)
{
    const WorkflowDescriptor* descriptor = findWorkflow(workflowId);
    if (!descriptor || !descriptor->validateState) {
        if (error) {
            *error = i18n::tr("不支持的工作流类型：") + workflowId;
        }
        return false;
    }
    return descriptor->validateState(state, error);
}

QWidget* createWorkflowPage(const QString& workflowId,
                            const QString& initLeft,
                            const QString& initRight,
                            QWidget* parent,
                            const workflowux::AppMenus& menus,
                            const HostBridge& bridge)
{
    const WorkflowDescriptor* descriptor = findWorkflow(workflowId);
    if (!descriptor || !descriptor->createPage) {
        return nullptr;
    }
    return descriptor->createPage(initLeft, initRight, parent, menus, bridge);
}

} // namespace workflowfactory
