#ifndef SESSIONDEFAULTS_H
#define SESSIONDEFAULTS_H

#include <QJsonObject>
#include <QString>
#include <QStringList>

class IWorkflowPage;

namespace sessiondefaults {

QStringList supportedWorkflowIds();
QString workflowDisplayName(const QString& workflowId);

// Removes transient file/directory paths, bookmarks, and input origin markers so
// default templates only carry reusable comparison rules and view preferences.
QJsonObject stripTransientKeys(const QJsonObject& state);

bool hasDefaultState(const QString& workflowId);
int customizedFieldCount(const QString& workflowId);
QJsonObject loadDefaultState(const QString& workflowId);
bool saveDefaultState(const QString& workflowId, const QJsonObject& state);
void clearDefaultState(const QString& workflowId);
void clearAllDefaults();

// Overlays saved default rules onto page's initial state while preserving any
// pre-filled input paths, then restores via IWorkflowPage::restoreWorkflowSessionState.
bool applyToPage(const QString& workflowId, IWorkflowPage* page, QString* error = nullptr);

} // namespace sessiondefaults

#endif // SESSIONDEFAULTS_H
