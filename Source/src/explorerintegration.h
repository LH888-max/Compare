#ifndef EXPLORERINTEGRATION_H
#define EXPLORERINTEGRATION_H

#include <QString>
#include <QStringList>

class QSettings;

namespace explorerintegration {

enum class Outcome {
    NotHandled,
    SelectedLeft,
    ReadyToCompare,
    Error
};

struct Result {
    Outcome outcome = Outcome::NotHandled;
    QStringList comparisonPaths;
    QString error;
};

Result handleStartupArguments(const QStringList& arguments, QSettings* settings);

} // namespace explorerintegration

#endif // EXPLORERINTEGRATION_H
