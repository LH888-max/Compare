#ifndef FOLDERREPORT_H
#define FOLDERREPORT_H

#include "foldercomparer.h"

#include <QString>
#include <QVector>

namespace foldercompare {

bool saveFolderReportCsv(const QString& path,
                         const QString& leftRoot,
                         const QString& rightRoot,
                         const QVector<FolderEntry>& entries,
                         QString* error);

QString buildFolderReportHtml(const QString& leftRoot,
                              const QString& rightRoot,
                              const QVector<FolderEntry>& entries);

bool saveFolderReportHtml(const QString& path,
                          const QString& leftRoot,
                          const QString& rightRoot,
                          const QVector<FolderEntry>& entries,
                          QString* error);

} // namespace foldercompare

#endif // FOLDERREPORT_H
