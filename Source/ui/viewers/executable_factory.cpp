#include "workflowfactory.h"
#include "executablecomparepage.h"
#include "i18n.h"

namespace workflowfactory {

QVector<WorkflowDescriptor> executableWorkflowDescriptors()
{
    WorkflowDescriptor executable;
    executable.id = workflowid::id(workflowid::kExecutable);
    executable.title = i18n::tr("EXE / DLL 信息比较");
    executable.primaryFocusObjectName = QStringLiteral("executableLeftPath");
    executable.leftPathKey = QStringLiteral("executableLeftPath");
    executable.rightPathKey = QStringLiteral("executableRightPath");
    executable.createPage = [](const QString& initLeft, const QString& initRight,
                               QWidget* parent, const workflowux::AppMenus& menus,
                               const HostBridge&) -> QWidget* {
        return new ExecutableComparePage(initLeft, initRight, parent, menus);
    };
    executable.validateState = [](const QJsonObject& state, QString* error) {
        static const QVector<StateFieldSpec> kFields = {
            {"executableLeftPath", StateFieldType::String},
            {"executableRightPath", StateFieldType::String},
            {"executableDifferencesOnly", StateFieldType::Bool}
        };
        QSet<QString> expectedKeys;
        return validateFields(state, kFields, &expectedKeys, error)
            && checkOptionalBool(state, "executableIgnoreTimestamp",
                                 i18n::trNoop("executableIgnoreTimestamp 必须是布尔值。"), &expectedKeys, error)
            && checkOptionalBool(state, "executableIgnoreChecksum",
                                 i18n::trNoop("executableIgnoreChecksum 必须是布尔值。"), &expectedKeys, error)
            && validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kExecutable), error);
    };

    return {executable};
}

} // namespace workflowfactory
