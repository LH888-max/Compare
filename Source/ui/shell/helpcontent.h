#ifndef HELPCONTENT_H
#define HELPCONTENT_H

#include "apptheme.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace helpcontent {

struct Chapter {
    int index = 0;
    QString id;
    QString objectName;
    QString title;
    QString subtitle;
    QStringList keywords;
    apptheme::IconId icon = apptheme::IconId::Help;
    QString bodyHtml;
};

struct WorkflowTarget {
    int chapterIndex = 0;
    QString anchor;
};

QVector<Chapter> chapters();
QString renderChapterHtml(const Chapter& chapter, bool dark);
WorkflowTarget targetForWorkflow(const QString& workflowId);
QString formattedBuildTime();
QString softwareInformationText();

} // namespace helpcontent

#endif // HELPCONTENT_H
