#include "workflowfactory.h"
#include "archivecomparedialog.h"
#include "executablecomparedialog.h"
#include "mediacomparedialog.h"
#include "registrycomparedialog.h"

namespace workflowfactory {

namespace {

bool validateSimpleSchema(const QString& workflowId,
                          const QVector<StateFieldSpec>& fields,
                          const QJsonObject& state,
                          QString* error)
{
    QSet<QString> expectedKeys;
    return validateFields(state, fields, &expectedKeys, error)
        && validateExactKeys(state, expectedKeys, workflowId, error);
}

} // namespace

QVector<WorkflowDescriptor> viewerWorkflowDescriptors()
{
    WorkflowDescriptor archive;
    archive.id = QStringLiteral("archive");
    archive.title = QString::fromUtf8("压缩包比较");
    archive.primaryFocusObjectName = QStringLiteral("archiveLeftPath");
    archive.leftPathKey = QStringLiteral("archiveLeftPath");
    archive.rightPathKey = QStringLiteral("archiveRightPath");
    archive.createPage = [](const QString& initLeft, const QString& initRight,
                            QWidget* parent, const workflowux::AppMenus& menus,
                            const HostBridge& bridge) -> QWidget* {
        auto* page = new ArchiveCompareDialog(initLeft, initRight, parent, menus);
        if (bridge.receiver && bridge.onOpenArchiveFilesRequested) {
            QObject::connect(
                page, &ArchiveCompareDialog::openFilesRequested, bridge.receiver,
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
        return validateSimpleSchema(QStringLiteral("archive"), kFields, state, error);
    };

    WorkflowDescriptor executable;
    executable.id = QStringLiteral("executable");
    executable.title = QString::fromUtf8("EXE / DLL 信息比较");
    executable.primaryFocusObjectName = QStringLiteral("executableLeftPath");
    executable.leftPathKey = QStringLiteral("executableLeftPath");
    executable.rightPathKey = QStringLiteral("executableRightPath");
    executable.createPage = [](const QString& initLeft, const QString& initRight,
                               QWidget* parent, const workflowux::AppMenus& menus,
                               const HostBridge&) -> QWidget* {
        return new ExecutableCompareDialog(initLeft, initRight, parent, menus);
    };
    executable.validateState = [](const QJsonObject& state, QString* error) {
        static const QVector<StateFieldSpec> kFields = {
            {"executableLeftPath", StateFieldType::String},
            {"executableRightPath", StateFieldType::String},
            {"executableDifferencesOnly", StateFieldType::Bool}
        };
        return validateSimpleSchema(QStringLiteral("executable"), kFields, state, error);
    };

    WorkflowDescriptor media;
    media.id = QStringLiteral("media");
    media.title = QString::fromUtf8("媒体标签比较");
    media.primaryFocusObjectName = QStringLiteral("mediaLeftPath");
    media.leftPathKey = QStringLiteral("mediaLeftPath");
    media.rightPathKey = QStringLiteral("mediaRightPath");
    media.createPage = [](const QString& initLeft, const QString& initRight,
                          QWidget* parent, const workflowux::AppMenus& menus,
                          const HostBridge&) -> QWidget* {
        return new MediaCompareDialog(initLeft, initRight, parent, menus);
    };
    media.validateState = [](const QJsonObject& state, QString* error) {
        static const QVector<StateFieldSpec> kFields = {
            {"mediaLeftPath", StateFieldType::String},
            {"mediaRightPath", StateFieldType::String},
            {"mediaDifferencesOnly", StateFieldType::Bool}
        };
        return validateSimpleSchema(QStringLiteral("media"), kFields, state, error);
    };

    WorkflowDescriptor registry;
    registry.id = QStringLiteral("registry");
    registry.title = QString::fromUtf8("注册表比较");
    registry.primaryFocusObjectName = QStringLiteral("registryLeftPath");
    registry.leftPathKey = QStringLiteral("registryLeftPath");
    registry.rightPathKey = QStringLiteral("registryRightPath");
    registry.createPage = [](const QString& initLeft, const QString& initRight,
                             QWidget* parent, const workflowux::AppMenus& menus,
                             const HostBridge&) -> QWidget* {
        return new RegistryCompareDialog(initLeft, initRight, parent, menus);
    };
    registry.validateState = [](const QJsonObject& state, QString* error) {
        static const QVector<StateFieldSpec> kFields = {
            {"registryLeftPath", StateFieldType::String},
            {"registryRightPath", StateFieldType::String},
            {"registryTemporaryPath", StateFieldType::String},
            {"registrySortMemory", StateFieldType::Int, 1, 512}
        };
        return validateSimpleSchema(QStringLiteral("registry"), kFields, state, error);
    };

    return {archive, executable, media, registry};
}

} // namespace workflowfactory
