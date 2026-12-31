#include "tablesessionstate.h"

#include <QtGlobal>

QJsonObject TableSessionState::toJson() const
{
    QJsonObject state{
        {QStringLiteral("tableLeftPath"), leftPath},
        {QStringLiteral("tableRightPath"), rightPath},
        {QStringLiteral("tableDelimiter"), delimiterIndex},
        {QStringLiteral("tableFixedWidths"), fixedWidths},
        {QStringLiteral("tableHasHeader"), hasHeader},
        {QStringLiteral("tableAlignColumns"), alignColumns},
        {QStringLiteral("tableKeyColumn"), keyColumnZeroBased},
        {QStringLiteral("tableAdditionalKeyColumns"), additionalKeyColumnsZeroBased},
        {QStringLiteral("tableIgnoreWhitespace"), ignoreWhitespace},
        {QStringLiteral("tableIgnoreCase"), ignoreCase},
        {QStringLiteral("tableIgnoredColumns"), ignoredColumnsZeroBased},
        {QStringLiteral("tableUnimportantColumns"), unimportantColumnsZeroBased},
        {QStringLiteral("tableIgnoreMinorDifferences"), ignoreMinorDifferences},
        {QStringLiteral("tableColumnMapping"), columnMapping},
        {QStringLiteral("tableColumnRules"), columnRules},
        {QStringLiteral("tableNumericTolerance"), numericTolerance},
        {QStringLiteral("tableDateTimeTolerance"), dateTimeTolerance},
        {QStringLiteral("tableExternalSort"), externalSort},
        {QStringLiteral("tableAlignUnsortedRows"), alignUnsortedRows},
        {QStringLiteral("tableSortMemoryMb"), sortMemoryMb},
        {QStringLiteral("tableSortTemporaryDirectory"), sortTemporaryDirectory},
        {QStringLiteral("tableLookahead"), lookahead},
        {QStringLiteral("tableRecordSizeMb"), recordSizeMb},
        {QStringLiteral("tableMaxDifferences"), maxDifferences},
        {QStringLiteral("tableStopAtMaxDifferences"), stopAtMaxDifferences},
        {QStringLiteral("tableViewMode"), gridMode ? QStringLiteral("grid") : QStringLiteral("summary")}
    };
    if (hasLeftSheet) state.insert(QStringLiteral("tableLeftSheet"), leftSheet);
    if (hasRightSheet) state.insert(QStringLiteral("tableRightSheet"), rightSheet);
    if (numericRelativeTolerance > 0.0) {
        state.insert(QStringLiteral("tableNumericRelativeTolerance"), numericRelativeTolerance);
    }
    if (!hiddenColumnsZeroBased.isEmpty()) {
        state.insert(QStringLiteral("tableHiddenColumns"), hiddenColumnsZeroBased);
    }
    if (!columnOrderZeroBased.isEmpty()) {
        state.insert(QStringLiteral("tableColumnOrder"), columnOrderZeroBased);
    }
    if (mergeMode != 1) state.insert(QStringLiteral("tableMergeMode"), mergeMode);
    if (formulaMode != 0) state.insert(QStringLiteral("tableFormulaMode"), formulaMode);
    return state;
}

TableSessionState TableSessionState::fromJson(const QJsonObject& state)
{
    TableSessionState s;
    s.leftPath = state.value(QStringLiteral("tableLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("tableRightPath")).toString();
    s.delimiterIndex = state.value(QStringLiteral("tableDelimiter")).toInt();
    s.fixedWidths = state.value(QStringLiteral("tableFixedWidths")).toString();
    s.hasHeader = state.value(QStringLiteral("tableHasHeader")).toBool();
    s.alignColumns = state.value(QStringLiteral("tableAlignColumns")).toBool();
    s.keyColumnZeroBased = state.value(QStringLiteral("tableKeyColumn")).toInt(-1);
    s.additionalKeyColumnsZeroBased = state.value(QStringLiteral("tableAdditionalKeyColumns")).toString();
    s.ignoreWhitespace = state.value(QStringLiteral("tableIgnoreWhitespace")).toBool();
    s.ignoreCase = state.value(QStringLiteral("tableIgnoreCase")).toBool();
    s.ignoredColumnsZeroBased = state.value(QStringLiteral("tableIgnoredColumns")).toString();
    s.unimportantColumnsZeroBased = state.value(QStringLiteral("tableUnimportantColumns")).toString();
    s.ignoreMinorDifferences = state.value(QStringLiteral("tableIgnoreMinorDifferences")).toBool(false);
    if (state.contains(QStringLiteral("tableColumnMapping"))) {
        s.hasColumnMapping = true;
        s.columnMapping = state.value(QStringLiteral("tableColumnMapping")).toString();
    }
    if (state.contains(QStringLiteral("tableColumnRules"))) {
        s.hasColumnRules = true;
        s.columnRules = state.value(QStringLiteral("tableColumnRules")).toString();
    }
    s.numericTolerance = state.value(QStringLiteral("tableNumericTolerance")).toDouble();
    s.numericRelativeTolerance = state.value(QStringLiteral("tableNumericRelativeTolerance")).toDouble(0.0);
    s.dateTimeTolerance = state.value(QStringLiteral("tableDateTimeTolerance")).toInt();
    s.hiddenColumnsZeroBased = state.value(QStringLiteral("tableHiddenColumns")).toString();
    s.columnOrderZeroBased = state.value(QStringLiteral("tableColumnOrder")).toString();
    s.externalSort = state.value(QStringLiteral("tableExternalSort")).toBool();
    s.alignUnsortedRows = state.value(QStringLiteral("tableAlignUnsortedRows")).toBool();
    s.sortMemoryMb = state.value(QStringLiteral("tableSortMemoryMb")).toInt(64);
    s.sortTemporaryDirectory = state.value(QStringLiteral("tableSortTemporaryDirectory")).toString();
    s.lookahead = state.value(QStringLiteral("tableLookahead")).toInt(16);
    s.recordSizeMb = state.value(QStringLiteral("tableRecordSizeMb")).toInt(1);
    s.maxDifferences = state.value(QStringLiteral("tableMaxDifferences")).toInt(100000);
    s.stopAtMaxDifferences = state.value(QStringLiteral("tableStopAtMaxDifferences")).toBool();
    s.mergeMode = qBound(0, state.value(QStringLiteral("tableMergeMode")).toInt(1), 1);
    s.formulaMode = qBound(0, state.value(QStringLiteral("tableFormulaMode")).toInt(0), 1);
    s.gridMode = (state.value(QStringLiteral("tableViewMode")).toString() != QLatin1String("summary"));
    if (state.contains(QStringLiteral("tableLeftSheet"))) {
        s.hasLeftSheet = true;
        s.leftSheet = state.value(QStringLiteral("tableLeftSheet")).toString();
    }
    if (state.contains(QStringLiteral("tableRightSheet"))) {
        s.hasRightSheet = true;
        s.rightSheet = state.value(QStringLiteral("tableRightSheet")).toString();
    }
    return s;
}
