#ifndef EXPLORERINTEGRATION_H
#define EXPLORERINTEGRATION_H

#include <QString>
#include <QStringList>

namespace settingsstore {
class KeyValueStore;
}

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

Result handleStartupArguments(const QStringList& arguments, settingsstore::KeyValueStore* store);

} // namespace explorerintegration

#endif // EXPLORERINTEGRATION_H
