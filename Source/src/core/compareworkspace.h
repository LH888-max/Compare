#ifndef COMPAREWORKSPACE_H
#define COMPAREWORKSPACE_H

#include <QJsonObject>
#include <QString>
#include <QVector>

namespace bincompare {

struct WorkspaceEntry {
    QString sessionId;
    QString workflowId;
    QString title;
    QJsonObject state;
    bool locked = false;
};

struct CompareWorkspace {
    CompareWorkspace();

    int windowX;
    int windowY;
    int windowWidth;
    int windowHeight;
    bool maximized;
    QString activeSessionId;
    QVector<WorkspaceEntry> entries;
};

bool supportsWorkspace(const QString& workflowId);
bool validateWorkspaceEntry(const WorkspaceEntry& entry, QString* error);
bool validateCompareWorkspace(const CompareWorkspace& workspace, QString* error);
bool serializeCompareWorkspace(const CompareWorkspace& workspace,
                               QByteArray* jsonOut,
                               QString* error);
bool deserializeCompareWorkspace(const QByteArray& raw,
                                 CompareWorkspace* workspace,
                                 QString* error);
bool saveCompareWorkspace(const QString& path,
                          const CompareWorkspace& workspace,
                          QString* error);
bool loadCompareWorkspace(const QString& path,
                          CompareWorkspace* workspace,
                          QString* error);

} // namespace bincompare

#endif // COMPAREWORKSPACE_H
