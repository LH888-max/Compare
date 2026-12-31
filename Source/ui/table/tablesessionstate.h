#ifndef BFC_TABLESESSIONSTATE_H
#define BFC_TABLESESSIONSTATE_H

#include <QJsonObject>
#include <QString>

// Typed single-source-of-truth session state & BC5 defaults for TableComparePage.
struct TableSessionState {
    QString leftPath;
    QString rightPath;
    int delimiterIndex = 0;
    QString fixedWidths;
    bool hasHeader = true;
    bool alignColumns = false;
    int keyColumnZeroBased = -1;
    QString additionalKeyColumnsZeroBased;
    bool ignoreWhitespace = false;
    bool ignoreCase = false;
    QString ignoredColumnsZeroBased;
    QString unimportantColumnsZeroBased;
    bool ignoreMinorDifferences = false;
    QString columnMapping;
    bool hasColumnMapping = false;
    QString columnRules;
    bool hasColumnRules = false;
    double numericTolerance = 0.0;
    double numericRelativeTolerance = 0.0;
    int dateTimeTolerance = 0;
    QString hiddenColumnsZeroBased;
    QString columnOrderZeroBased;
    bool externalSort = false;
    bool alignUnsortedRows = false;
    int sortMemoryMb = 64;
    QString sortTemporaryDirectory;
    int lookahead = 16;
    int recordSizeMb = 1;
    int maxDifferences = 100000;
    bool stopAtMaxDifferences = false;
    bool gridMode = true;
    QString leftSheet;
    bool hasLeftSheet = false;
    QString rightSheet;
    bool hasRightSheet = false;
    int mergeMode = 1;
    int formulaMode = 0;

    QJsonObject toJson() const;
    static TableSessionState fromJson(const QJsonObject& obj);
};

#endif // BFC_TABLESESSIONSTATE_H
