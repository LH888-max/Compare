#ifndef WORKFLOWFACTORY_H
#define WORKFLOWFACTORY_H

#include "workflowid.h"
#include "shellstatus.h"

#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>
#include <functional>

class QObject;
class QWidget;

namespace workflowfactory {

struct HostBridge {
    QObject* receiver = nullptr;
    std::function<void()> onAutoSessionRequested;
    std::function<void(QWidget*, const QString&, const QString&)> onOpenFilesRequested;
    std::function<void(QWidget*, const QString&, const QString&)> onOpenAsTextRequested;
    std::function<void(QWidget*, const QString&, const QString&, bool, quint64)> onOpenAsTextAtLineRequested;
    std::function<void(QWidget*)> onFolderResultsReset;
    std::function<void(const QString&, const QString&, quint64, quint64)> onOpenOffsetsRequested;
    std::function<void(const QString&, const QString&)> onOpenTwoWayMergeRequested;
    std::function<void(const QString&, const QString&, const QString&)> onOpenDraftTextRequested;
    std::function<void(QWidget*, const QString&, const QString&, const QString&, const QString&, const QString&)>
        onOpenThreeWayMergeRequested;
    std::function<void(const QString&, const QString&)> onOpenArchiveFilesRequested;
};

enum class StateFieldType {
    String,
    Bool,
    Int,
    Double
};

struct StateFieldSpec {
    const char* key;
    StateFieldType type;
    double minimum = 0.0;
    double maximum = 0.0;
};

struct WorkflowDescriptor {
    QString id;
    QString title;
    QString primaryFocusObjectName;
    QString leftPathKey;
    QString rightPathKey;
    std::function<QWidget*(const QString& initLeft,
                           const QString& initRight,
                           QWidget* parent,
                           const workflowux::AppMenus& menus,
                           const HostBridge& bridge)> createPage;
    std::function<bool(const QJsonObject& state, QString* error)> validateState;
};

// Shared state-schema validation helpers for feature modules
bool validateFields(const QJsonObject& state,
                    const QVector<StateFieldSpec>& fields,
                    QSet<QString>* expectedKeys,
                    QString* error);
bool validateExactKeys(const QJsonObject& state,
                       const QSet<QString>& expectedKeys,
                       const QString& workflowId,
                       QString* error);
bool readUnsigned64Field(const QJsonObject& state,
                         const QString& key,
                         quint64* value);
bool checkOptionalBool(const QJsonObject& state,
                       const char* key,
                       const char* errorUtf8,
                       QSet<QString>* expectedKeys,
                       QString* error);
bool checkOptionalInt(const QJsonObject& state,
                      const char* key,
                      int minValue,
                      int maxValue,
                      const char* errorUtf8,
                      QSet<QString>* expectedKeys,
                      QString* error);
bool checkOptionalString(const QJsonObject& state,
                         const char* key,
                         int maxLength,
                         const char* errorUtf8,
                         QSet<QString>* expectedKeys,
                         QString* error);

// Workflow registry hosted in bfc_ui_kit, populated by bfc_shell from feature modules
void registerWorkflows(const QVector<WorkflowDescriptor>& descriptors);
QStringList registeredWorkflowIds();
const WorkflowDescriptor* findWorkflow(const QString& workflowId);
QString workflowTitle(const QString& workflowId);
QString primaryFocusObjectName(const QString& workflowId);
QStringList visibleSessionPaths(const QString& workflowId, const QJsonObject& state);
QStringList monitoredSessionPaths(const QString& workflowId, const QJsonObject& state);
bool supportsLiveWatch(const QString& workflowId);
bool validateWorkflowState(const QString& workflowId,
                           const QJsonObject& state,
                           QString* error);
QWidget* createWorkflowPage(const QString& workflowId,
                            const QString& initLeft,
                            const QString& initRight,
                            QWidget* parent,
                            const workflowux::AppMenus& menus,
                            const HostBridge& bridge);

// Feature-module descriptor providers (each implemented inside its isolated library)
QVector<WorkflowDescriptor> binaryWorkflowDescriptors();
QVector<WorkflowDescriptor> folderWorkflowDescriptors();
QVector<WorkflowDescriptor> textWorkflowDescriptors();
QVector<WorkflowDescriptor> tableWorkflowDescriptors();
QVector<WorkflowDescriptor> imageWorkflowDescriptors();
QVector<WorkflowDescriptor> archiveWorkflowDescriptors();
QVector<WorkflowDescriptor> executableWorkflowDescriptors();
QVector<WorkflowDescriptor> mediaWorkflowDescriptors();
QVector<WorkflowDescriptor> registryWorkflowDescriptors();

} // namespace workflowfactory

#endif // WORKFLOWFACTORY_H
