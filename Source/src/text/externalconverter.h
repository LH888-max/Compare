#ifndef BFC_EXTERNALCONVERTER_H
#define BFC_EXTERNALCONVERTER_H

#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <optional>

namespace externalconverter {

struct Rule {
    QString id;
    QString name;
    QStringList masks;
    QString command;
    int timeoutMs = 15000;
    bool enabled = true;
};

struct PersistenceBackend {
    std::function<QByteArray()> readJson;
    std::function<void(const QByteArray&)> writeJson;
    std::function<void()> resetStore;
};

void setPersistenceBackend(PersistenceBackend backend);

QVector<Rule> rules();
void setRules(const QVector<Rule>& newRules);
void reset();

QStringList parseMaskString(const QString& raw);
QJsonArray rulesToJson(const QVector<Rule>& list);
QVector<Rule> rulesFromJson(const QJsonArray& array);

std::optional<Rule> matchRule(const QString& filePath);
bool hasConverterForPath(const QString& filePath);

// Execute a single converter rule against filePath and return converted UTF-8/decoded text.
// Supports %s (input path) and optional %t (temporary output file path; if omitted, reads stdout).
bool runRule(const Rule& rule,
             const QString& filePath,
             QString* textOut,
             QString* error = nullptr,
             const std::function<bool()>& shouldCancel = {});

// Lookup matching enabled rule for filePath and convert to text.
bool convertToText(const QString& filePath,
                   QString* textOut,
                   QString* error = nullptr,
                   const std::function<bool()>& shouldCancel = {});

QVector<Rule> samplePresets();

} // namespace externalconverter

#endif // BFC_EXTERNALCONVERTER_H
