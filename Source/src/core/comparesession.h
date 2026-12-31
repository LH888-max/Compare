#ifndef COMPARESESSION_H
#define COMPARESESSION_H

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace bincompare {

struct WorkflowSession {
    QString sessionId;
    QString workflowId;
    QString title;
    QJsonObject state;
    bool locked = false;
    bool inheritFolderRules = true;
    QStringList overriddenRuleKeys;
};

bool saveWorkflowSession(const QString& path,
                         const WorkflowSession& session,
                         QString* error);
bool loadWorkflowSession(const QString& path,
                         WorkflowSession* session,
                         QString* error);

} // namespace bincompare

#endif // COMPARESESSION_H
