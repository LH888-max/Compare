#ifndef BFC_FOLDERSESSIONSTATE_H
#define BFC_FOLDERSESSIONSTATE_H

#include "folderadvancedfilterdialog.h"
#include "folderalignoverride.h"
#include "foldersync.h"

#include <QJsonObject>
#include <QString>
#include <QVector>

// Typed single-source-of-truth session state & BC5 defaults for FolderComparePage.
struct FolderSessionState {
    QString leftPath;
    QString rightPath;
    QString includePatterns;
    QString excludePatterns;
    bool exactContent = false;
    bool includeHidden = true;
    bool compareEmptyDirs = false;
    bool compareModifiedTime = true;
    bool ignoreDstHour = true;
    bool compareRules = false;
    bool rulesIgnoreWs = true;
    bool rulesIgnoreCase = false;
    bool rulesIgnoreEol = true;
    bool rulesIgnoreComments = false;
    bool rulesStructured = true;
    QString rulesIgnoreRegex;
    bool expandArchives = false;
    bool compareAttributes = false;
    bool compareSymlinks = false;
    bool compareFileVersions = false;
    bool syncBackup = false;
    int modifiedTimeTolerance = 2;
    QString quickFilter;
    bool ignoreStructure = false;
    int syncOperation = static_cast<int>(foldersync::UpdateLeftToRight);
    FolderAdvancedFilterConfig advancedFilter;
    QVector<foldercompare::AlignmentOverrideRule> alignmentOverrides;

    QJsonObject toJson() const;
    static FolderSessionState fromJson(const QJsonObject& obj, bool defaultSyncBackup = false);
};

#endif // BFC_FOLDERSESSIONSTATE_H
