#ifndef FOLDERRENAME_H
#define FOLDERRENAME_H

#include "foldercomparer.h"
#include "folderoperation.h"

#include <QString>
#include <QVector>

namespace folderrename {

enum class CaseMode {
    Keep = 0,
    Lower,
    Upper
};

struct Rule {
    QString find;
    QString replace;
    bool useRegex = false;
    bool caseSensitive = false;
    QString prefix;
    QString suffix;
    CaseMode caseMode = CaseMode::Keep;
    bool addNumber = false;
    int startNumber = 1;
    int numberWidth = 3;
    bool includeExt = false;
};

struct Item {
    QString sourcePath;
    QString relativePath;
    QString oldName;
    QString newName;
    QString destinationPath;
    bool changed = false;
    QString error;
};

bool isValidName(const QString& name, QString* error = nullptr);
QString applyRule(const QString& oldName,
                  const Rule& rule,
                  int sequenceIndex,
                  QString* error = nullptr);
bool buildPlan(const QVector<foldercompare::FolderEntry>& entries,
               bool onRight,
               const QString& leftRoot,
               const QString& rightRoot,
               const Rule& rule,
               QVector<Item>* items,
               folderoperation::Plan* plan,
               QString* error = nullptr);

} // namespace folderrename

#endif // FOLDERRENAME_H
