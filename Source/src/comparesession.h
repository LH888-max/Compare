#ifndef COMPARESESSION_H
#define COMPARESESSION_H

#include <QJsonObject>
#include <QString>
#include <QVector>

namespace bincompare {

struct CompareSession {
    CompareSession();

    QString leftPath;
    QString rightPath;
    quint64 startOffsetA;
    quint64 startOffsetB;
    quint64 compareLength;
    int lineBytes;
    int blockSizeMb;
    quint64 maxDifferences;
    bool showAllDifferences;
    bool stopAtMaxDifferences;
    QVector<quint64> bookmarks;
};

struct WorkflowSession {
    QString sessionId;
    QString workflowId;
    QString title;
    QJsonObject state;
    bool locked = false;
};

bool saveCompareSession(const QString& path,
                        const CompareSession& session,
                        QString* error);
bool loadCompareSession(const QString& path,
                        CompareSession* session,
                        QString* error);
bool saveWorkflowSession(const QString& path,
                         const WorkflowSession& session,
                         QString* error);
bool loadWorkflowSession(const QString& path,
                         WorkflowSession* session,
                         QString* error);

} // namespace bincompare

#endif // COMPARESESSION_H
