#ifndef FOLDERPATCH_H
#define FOLDERPATCH_H

#include "foldercomparer.h"

#include <QString>
#include <QVector>

namespace foldercompare {

struct FolderPatchOptions {
    int contextLines = 3;
    qint64 maxFileBytes = 4ll * 1024ll * 1024ll;
    int maxFiles = 500;
    bool includeOneSided = true;
};

struct FolderPatchSummary {
    bool ok = false;
    bool canceled = false;
    QString error;
    int patchedFiles = 0;
    int skippedBinaryFiles = 0;
    int skippedLargeFiles = 0;
    int skippedEqualFiles = 0;
    QString patchText;
};

struct CascadeHtmlOptions {
    qint64 maxFileBytes = 1024ll * 1024ll;
    int maxDiffFiles = 200;
    int maxDiffLinesPerFile = 400;
    int contextLines = 3;
};

struct CascadeHtmlSummary {
    bool ok = false;
    bool canceled = false;
    QString error;
    int embeddedFileDiffs = 0;
    int skippedBinaryFiles = 0;
    int skippedLargeFiles = 0;
    int truncatedFiles = 0;
    QString html;
};

FolderPatchSummary buildFolderUnifiedPatch(const QVector<FolderEntry>& entries,
                                           const FolderPatchOptions& options = FolderPatchOptions(),
                                           CancelCallback shouldCancel = CancelCallback());

bool saveFolderUnifiedPatch(const QString& patchPath,
                            const QVector<FolderEntry>& entries,
                            const FolderPatchOptions& options = FolderPatchOptions(),
                            FolderPatchSummary* summaryOut = nullptr,
                            QString* error = nullptr,
                            CancelCallback shouldCancel = CancelCallback());

CascadeHtmlSummary buildFolderCascadeReportHtml(const QString& leftRoot,
                                                const QString& rightRoot,
                                                const QVector<FolderEntry>& entries,
                                                const CascadeHtmlOptions& options = CascadeHtmlOptions(),
                                                CancelCallback shouldCancel = CancelCallback());

bool saveFolderCascadeReportHtml(const QString& path,
                                 const QString& leftRoot,
                                 const QString& rightRoot,
                                 const QVector<FolderEntry>& entries,
                                 const CascadeHtmlOptions& options = CascadeHtmlOptions(),
                                 CascadeHtmlSummary* summaryOut = nullptr,
                                 QString* error = nullptr,
                                 CancelCallback shouldCancel = CancelCallback());

} // namespace foldercompare

#endif // FOLDERPATCH_H
