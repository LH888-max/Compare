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
bool isEnabled(const QString& id);
void setEnabled(const QString& id, bool enabled);
void reset();
QString fileDialogFilter(const QString& id);
QString routeWorkflow(const QString& leftPath, const QString& rightPath);

} // namespace formatregistry

#endif // FORMATREGISTRY_H
