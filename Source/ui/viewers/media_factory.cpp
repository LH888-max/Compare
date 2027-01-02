#include "workflowfactory.h"
#include "mediacomparepage.h"
#include "i18n.h"

namespace workflowfactory {

QVector<WorkflowDescriptor> mediaWorkflowDescriptors()
{
    WorkflowDescriptor media;
    media.id = workflowid::id(workflowid::kMedia);
    media.title = i18n::tr("媒体标签比较");
    media.primaryFocusObjectName = QStringLiteral("mediaLeftPath");
    media.leftPathKey = QStringLiteral("mediaLeftPath");
    media.rightPathKey = QStringLiteral("mediaRightPath");
    media.createPage = [](const QString& initLeft, const QString& initRight,
                          QWidget* parent, const workflowux::AppMenus& menus,
                          const HostBridge&) -> QWidget* {
        return new MediaComparePage(initLeft, initRight, parent, menus);
    };
    media.validateState = [](const QJsonObject& state, QString* error) {
        static const QVector<StateFieldSpec> kFields = {
            {"mediaLeftPath", StateFieldType::String},
            {"mediaRightPath", StateFieldType::String},
            {"mediaDifferencesOnly", StateFieldType::Bool}
        };
        QSet<QString> expectedKeys;
        return validateFields(state, kFields, &expectedKeys, error)
            && checkOptionalBool(state, "mediaIgnoreCase",
                                 "mediaIgnoreCase 必须是布尔值。", &expectedKeys, error)
            && checkOptionalBool(state, "mediaIgnoreTrimWhitespace",
                                 "mediaIgnoreTrimWhitespace 必须是布尔值。", &expectedKeys, error)
            && validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kMedia), error);
    };

    return {media};
}

} // namespace workflowfactory
