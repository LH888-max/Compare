#ifndef HELPCONTENT_H
#define HELPCONTENT_H

#include "apptheme.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace helpcontent {

struct Volume {
    QString id;
    QString title;
    apptheme::IconId icon = apptheme::IconId::Help;
};

struct Topic {
    int index = 0;
    QString id;
    QString volumeId;
    QString title;
    QString subtitle;
    QStringList keywords;
    apptheme::IconId icon = apptheme::IconId::Help;
};

struct HelpTarget {
    QString topicId;
    QString anchor;
};

QVector<Volume> volumes();
QVector<Topic> topics();
const Topic* findTopic(const QVector<Topic>& list, const QString& topicId);
QString volumeTitleForId(const QVector<Volume>& volumeList, const QString& volumeId);

QString loadTopicBodyHtml(const QString& topicId);
QString plainTextForSearch(const Topic& topic);
QString renderTopicHtml(const Topic& topic,
                        const QString& volumeTitle,
                        bool dark,
                        bool forPrint = false,
                        qreal baseFontPt = 10.0);

HelpTarget targetForWorkflow(const QString& workflowId);
HelpTarget targetForRulesWorkflow(const QString& workflowId);
HelpTarget targetForSettingsTab(int tabIndex);

QString repositoryUrl();
QString formattedBuildTime();
QString softwareInformationText();

} // namespace helpcontent

#endif // HELPCONTENT_H
