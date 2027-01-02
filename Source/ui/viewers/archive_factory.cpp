#include "workflowfactory.h"
#include "archivecomparepage.h"
#include "i18n.h"

namespace workflowfactory {

QVector<WorkflowDescriptor> archiveWorkflowDescriptors()
{
    WorkflowDescriptor archive;
    archive.id = workflowid::id(workflowid::kArchive);
    archive.title = i18n::tr("压缩包比较");
    archive.primaryFocusObjectName = QStringLiteral("archiveLeftPath");
    archive.leftPathKey = QStringLiteral("archiveLeftPath");
    archive.rightPathKey = QStringLiteral("archiveRightPath");
    archive.createPage = [](const QString& initLeft, const QString& initRight,
                            QWidget* parent, const workflowux::AppMenus& menus,
                            const HostBridge& bridge) -> QWidget* {
        auto* page = new ArchiveComparePage(initLeft, initRight, parent, menus);
        if (bridge.receiver && bridge.onOpenArchiveFilesRequested) {
            QObject::connect(
                page, &ArchiveComparePage::openFilesRequested, bridge.receiver,
                [cb = bridge.onOpenArchiveFilesRequested](const QString& l, const QString& r) {
                    cb(l, r);
                });
        }
        return page;
    };
    archive.validateState = [](const QJsonObject& state, QString* error) {
        static const QVector<StateFieldSpec> kFields = {
            {"archiveLeftPath", StateFieldType::String},
            {"archiveRightPath", StateFieldType::String},
            {"archiveCompareTimestamps", StateFieldType::Bool}
        };
        QSet<QString> expectedKeys;
        return validateFields(state, kFields, &expectedKeys, error)
            && validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kArchive), error);
    };

    return {archive};
}

} // namespace workflowfactory
