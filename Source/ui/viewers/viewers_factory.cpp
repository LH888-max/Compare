#include "workflowfactory.h"
#include "archivecomparepage.h"
#include "executablecomparepage.h"
#include "mediacomparepage.h"
#include "registrycomparepage.h"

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
    archive.id = workflowid::id(workflowid::kArchive);
    archive.title = QString::fromUtf8("压缩包比较");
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
        return validateSimpleSchema(workflowid::id(workflowid::kArchive), kFields, state, error);
    };

    WorkflowDescriptor executable;
    executable.id = workflowid::id(workflowid::kExecutable);
    executable.title = QString::fromUtf8("EXE / DLL 信息比较");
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
        return validateSimpleSchema(workflowid::id(workflowid::kExecutable), kFields, state, error);
    };

    WorkflowDescriptor media;
    media.id = workflowid::id(workflowid::kMedia);
    media.title = QString::fromUtf8("媒体标签比较");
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
        return validateSimpleSchema(workflowid::id(workflowid::kMedia), kFields, state, error);
    };

    WorkflowDescriptor registry;
    registry.id = workflowid::id(workflowid::kRegistry);
    registry.title = QString::fromUtf8("注册表比较");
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
                               "注册表规则参数无效。", &expectedKeys, error)
            || !checkOptionalBool(state, "registryIgnoreWhitespace",
                                  "注册表规则参数无效。", &expectedKeys, error)) {
            return false;
        }
        return validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kRegistry), error);
    };

    return {archive, executable, media, registry};
}

} // namespace workflowfactory
