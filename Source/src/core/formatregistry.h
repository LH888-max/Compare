#ifndef FORMATREGISTRY_H
#define FORMATREGISTRY_H

#include <QStringList>
#include <QVector>

namespace formatregistry {

struct Rule {
    QString id;
    QString category;
    QString name;
    QStringList masks;
    QString targetView;
    int priority;
    bool defaultEnabled;
    bool manuallySelectable;
    QString capability;
    bool enabled = true;
};

QVector<Rule> defaultRules();
QVector<Rule> rules();
QStringList defaultMasks(const QString& id);
QStringList parseMaskString(const QString& raw);
bool isEnabled(const QString& id);
void setEnabled(const QString& id, bool enabled);
void setMasks(const QString& id, const QStringList& masks);
void resetMasks();
void reset();
void invalidateCache();
QString fileDialogFilter(const QString& id);
QString classifyFileNameWorkflow(const QString& fileName);
QString routeWorkflow(const QString& leftPath, const QString& rightPath);

} // namespace formatregistry

#endif // FORMATREGISTRY_H
