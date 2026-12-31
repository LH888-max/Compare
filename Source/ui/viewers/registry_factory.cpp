#include "workflowfactory.h"
#include "registrycomparepage.h"
#include "i18n.h"

namespace workflowfactory {

QVector<WorkflowDescriptor> registryWorkflowDescriptors()
{
    WorkflowDescriptor registry;
    registry.id = workflowid::id(workflowid::kRegistry);
    registry.title = i18n::tr("注册表比较");
    registry.primaryFocusObjectName = QStringLiteral("registryLeftPath");
    registry.leftPathKey = QStringLiteral("registryLeftPath");
    registry.rightPathKey = QStringLiteral("registryRightPath");
    registry.createPage = [](const QString& initLeft, const QString& initRight,
                             QWidget* parent, const workflowux::AppMenus& menus,
                             const HostBridge&) -> QWidget* {
        return new RegistryComparePage(initLeft, initRight, parent, menus);
    };
    registry.validateState = [](const QJsonObject& state, QString* error) {
        static const QVector<StateFieldSpec> kFields = {
            {"registryLeftPath", StateFieldType::String},
            {"registryRightPath", StateFieldType::String},
            {"registryTemporaryPath", StateFieldType::String},
            {"registrySortMemory", StateFieldType::Int, 1, 512}
        };
        QSet<QString> expectedKeys;
        if (!validateFields(state, kFields, &expectedKeys, error)) {
            return false;
        }
        if (!checkOptionalBool(state, "registryIgnoreCase",
                               i18n::trNoop("注册表规则参数无效。"), &expectedKeys, error)
            || !checkOptionalBool(state, "registryIgnoreWhitespace",
                                  i18n::trNoop("注册表规则参数无效。"), &expectedKeys, error)) {
            return false;
        }
        return validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kRegistry), error);
    };

    return {registry};
}

} // namespace workflowfactory
