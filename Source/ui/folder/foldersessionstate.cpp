#include "foldersessionstate.h"

#include <QJsonArray>
#include <QtGlobal>

QJsonObject FolderSessionState::toJson() const
{
    QJsonObject state{
        {QStringLiteral("folderLeftPath"), leftPath},
        {QStringLiteral("folderRightPath"), rightPath},
        {QStringLiteral("folderIncludePatterns"), includePatterns},
        {QStringLiteral("folderExcludePatterns"), excludePatterns},
        {QStringLiteral("folderExactContent"), exactContent},
        {QStringLiteral("folderIncludeHidden"), includeHidden},
        {QStringLiteral("folderCompareEmptyDirs"), compareEmptyDirs},
        {QStringLiteral("folderCompareModifiedTime"), compareModifiedTime},
        {QStringLiteral("folderIgnoreDstHour"), ignoreDstHour},
        {QStringLiteral("folderCompareRules"), compareRules},
        {QStringLiteral("folderExpandArchives"), expandArchives},
        {QStringLiteral("folderCompareAttributes"), compareAttributes},
        {QStringLiteral("folderCompareSymlinks"), compareSymlinks},
        {QStringLiteral("folderCompareFileVersions"), compareFileVersions},
        {QStringLiteral("folderSyncBackup"), syncBackup},
        {QStringLiteral("folderModifiedTimeTolerance"), modifiedTimeTolerance}
    };
    if (advancedFilter.minFileSizeBytes >= 0) {
        state.insert(QStringLiteral("folderMinFileSizeBytes"), advancedFilter.minFileSizeBytes);
    }
    if (advancedFilter.maxFileSizeBytes >= 0) {
        state.insert(QStringLiteral("folderMaxFileSizeBytes"), advancedFilter.maxFileSizeBytes);
    }
    if (advancedFilter.minModifiedMs >= 0) {
        state.insert(QStringLiteral("folderMinModifiedMs"), advancedFilter.minModifiedMs);
    }
    if (advancedFilter.maxModifiedMs >= 0) {
        state.insert(QStringLiteral("folderMaxModifiedMs"), advancedFilter.maxModifiedMs);
    }
    if (advancedFilter.attributeFilter.includeMask != foldercompare::AttrNone) {
        state.insert(QStringLiteral("folderAttrIncludeMask"),
                     static_cast<qint64>(advancedFilter.attributeFilter.includeMask));
    }
    if (advancedFilter.attributeFilter.excludeMask != foldercompare::AttrNone) {
        state.insert(QStringLiteral("folderAttrExcludeMask"),
                     static_cast<qint64>(advancedFilter.attributeFilter.excludeMask));
    }
    if (compareRules) {
        state.insert(QStringLiteral("folderRulesIgnoreWs"), rulesIgnoreWs);
        state.insert(QStringLiteral("folderRulesIgnoreCase"), rulesIgnoreCase);
        state.insert(QStringLiteral("folderRulesIgnoreEol"), rulesIgnoreEol);
        state.insert(QStringLiteral("folderRulesIgnoreComments"), rulesIgnoreComments);
        state.insert(QStringLiteral("folderRulesStructured"), rulesStructured);
        if (!rulesIgnoreRegex.trimmed().isEmpty()) {
            state.insert(QStringLiteral("folderRulesIgnoreRegex"), rulesIgnoreRegex.trimmed());
        }
    }
    if (!quickFilter.isEmpty()) {
        state.insert(QStringLiteral("folderQuickFilter"), quickFilter);
    }
    if (ignoreStructure) {
        state.insert(QStringLiteral("folderIgnoreStructure"), true);
    }
    state.insert(QStringLiteral("folderSyncOperation"), syncOperation);
    if (!alignmentOverrides.isEmpty()) {
        state.insert(QStringLiteral("folderAlignmentOverrides"),
                     foldercompare::alignmentRulesToJson(alignmentOverrides));
    }
    return state;
}

FolderSessionState FolderSessionState::fromJson(const QJsonObject& state, bool defaultSyncBackup)
{
    FolderSessionState s;
    s.leftPath = state.value(QStringLiteral("folderLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("folderRightPath")).toString();
    s.includePatterns = state.value(QStringLiteral("folderIncludePatterns")).toString();
    s.excludePatterns = state.value(QStringLiteral("folderExcludePatterns")).toString();
    s.exactContent = state.value(QStringLiteral("folderExactContent")).toBool(false);
    s.includeHidden = state.contains(QStringLiteral("folderIncludeHidden"))
        ? state.value(QStringLiteral("folderIncludeHidden")).toBool()
        : true;
    s.compareEmptyDirs = state.value(QStringLiteral("folderCompareEmptyDirs")).toBool(false);
    s.compareModifiedTime = state.value(QStringLiteral("folderCompareModifiedTime")).toBool(true);
    s.ignoreDstHour = state.value(QStringLiteral("folderIgnoreDstHour")).toBool(true);
    s.compareRules = state.value(QStringLiteral("folderCompareRules")).toBool(false);
    s.rulesIgnoreWs = state.value(QStringLiteral("folderRulesIgnoreWs")).toBool(true);
    s.rulesIgnoreCase = state.value(QStringLiteral("folderRulesIgnoreCase")).toBool(false);
    s.rulesIgnoreEol = state.value(QStringLiteral("folderRulesIgnoreEol")).toBool(true);
    s.rulesIgnoreComments = state.value(QStringLiteral("folderRulesIgnoreComments")).toBool(false);
    s.rulesStructured = state.value(QStringLiteral("folderRulesStructured")).toBool(true);
    s.rulesIgnoreRegex = state.value(QStringLiteral("folderRulesIgnoreRegex")).toString();
    s.expandArchives = state.value(QStringLiteral("folderExpandArchives")).toBool(false);
    s.compareAttributes = state.value(QStringLiteral("folderCompareAttributes")).toBool(false);
    s.compareSymlinks = state.value(QStringLiteral("folderCompareSymlinks")).toBool(false);
    s.compareFileVersions = state.value(QStringLiteral("folderCompareFileVersions")).toBool(false);
    s.syncBackup = state.value(QStringLiteral("folderSyncBackup")).toBool(defaultSyncBackup);
    s.modifiedTimeTolerance = state.value(QStringLiteral("folderModifiedTimeTolerance")).toInt(2);
    s.quickFilter = state.value(QStringLiteral("folderQuickFilter")).toString();
    s.ignoreStructure = state.value(QStringLiteral("folderIgnoreStructure")).toBool(false);
    s.syncOperation = state.value(QStringLiteral("folderSyncOperation"))
        .toInt(static_cast<int>(foldersync::UpdateLeftToRight));
    s.advancedFilter.minFileSizeBytes = state.value(QStringLiteral("folderMinFileSizeBytes")).toInteger(-1);
    s.advancedFilter.maxFileSizeBytes = state.value(QStringLiteral("folderMaxFileSizeBytes")).toInteger(-1);
    s.advancedFilter.minModifiedMs = state.value(QStringLiteral("folderMinModifiedMs")).toInteger(-1);
    s.advancedFilter.maxModifiedMs = state.value(QStringLiteral("folderMaxModifiedMs")).toInteger(-1);
    s.advancedFilter.attributeFilter.includeMask = static_cast<quint32>(
        qMax<qint64>(0, state.value(QStringLiteral("folderAttrIncludeMask")).toInteger(0)));
    s.advancedFilter.attributeFilter.excludeMask = static_cast<quint32>(
        qMax<qint64>(0, state.value(QStringLiteral("folderAttrExcludeMask")).toInteger(0)));
    s.alignmentOverrides = foldercompare::alignmentRulesFromJson(
        state.value(QStringLiteral("folderAlignmentOverrides")).toArray());
    return s;
}
