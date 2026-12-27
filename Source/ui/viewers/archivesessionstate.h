#ifndef BFC_ARCHIVESESSIONSTATE_H
#define BFC_ARCHIVESESSIONSTATE_H

#include <QJsonObject>
#include <QString>

// Typed single-source-of-truth session state & BC5 defaults for ArchiveComparePage.
struct ArchiveSessionState {
    QString leftPath;
    QString rightPath;
    bool compareTimestamps = false;

    QJsonObject toJson() const;
    static ArchiveSessionState fromJson(const QJsonObject& obj);
};

#endif // BFC_ARCHIVESESSIONSTATE_H
