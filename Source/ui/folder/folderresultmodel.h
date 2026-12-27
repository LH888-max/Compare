#ifndef BFC_FOLDERRESULTMODEL_H
#define BFC_FOLDERRESULTMODEL_H

#include "foldercomparer.h"
#include "foldersync.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace foldercommon {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline QStringList splitPatterns(const QString& value)
{
    QStringList patterns;
    const QStringList parts = value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (int i = 0; i < parts.size(); ++i) {
        const QString pattern = parts.at(i).trimmed();
        if (!pattern.isEmpty()) {
            patterns.append(pattern);
        }
    }
    return patterns;
}

bool isVirtualPath(const QString& path);

} // namespace foldercommon

class FolderResultModel : public QAbstractTableModel {
public:
    struct Row {
        int entryIndex;
        QString path;
        int depth;
        bool directory;
    };

    FolderResultModel(QVector<foldercompare::FolderEntry>* entries, QObject* parent);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    void setFilter(int filter);
    void setQuickFilter(const QString& pattern);
    void setTimestampToleranceMs(qint64 toleranceMs);
    void setIgnoreDstHour(bool ignoreDstHour);
    void setSyncOverrides(const QHash<QString, foldersync::SyncAction>& overrides);
    void setInlineRenameHandler(std::function<void(int, bool, const QString&)> handler);
    void armInlineEdit(int row, int side);
    void disarmInlineEdit();
    void replaceEntries(const QVector<foldercompare::FolderEntry>& entries);
    void appendEntriesBatch(const QVector<foldercompare::FolderEntry>& batch);
    void refreshModel();
    void setStructured(bool structured);
    void expandAll();
    void collapseAll();
    int expandDiffDirectoriesOnly();
    bool toggleDirectory(int row);
    int visibleFileCount() const;
    bool matchesEntry(const foldercompare::FolderEntry& entry) const;
    foldercompare::DirectorySummary directorySummary(const QString& dirPath) const;

private:
    foldersync::SyncAction effectiveSyncAction(int entryIndex, const foldercompare::FolderEntry& entry) const;
    QVariant value(int entryIndex, const foldercompare::FolderEntry& entry, int column) const;
    void rebuildEntrySyncOverrides();
    static QString parentDir(const QString& relPath);
    static QString baseNameOf(const QString& path);
    QSet<QString> directoryPaths() const;
    void rebuildRows();
    void appendTree(const QString& parent,
                    int depth,
                    QHash<QString, QStringList>& childDirs,
                    QHash<QString, QVector<int>>& childFiles);
    bool entryLess(int leftIndex, int rightIndex) const;
    bool directoryLess(const QString& leftDir, const QString& rightDir) const;
    void sortRows();

    QVector<foldercompare::FolderEntry>* entries_;
    QVector<Row> rows_;
    QHash<QString, foldercompare::DirectorySummary> dirSummaries_;
    QHash<QString, foldersync::SyncAction> syncOverrides_;
    QHash<int, foldersync::SyncAction> entrySyncOverrides_;
    std::function<void(int, bool, const QString&)> inlineRenameHandler_;
    int inlineEditRow_ = -1;
    int inlineEditSide_ = 0;
    int filter_;
    QString quickFilter_;
    qint64 timestampToleranceMs_ = 2000;
    bool ignoreDstHour_ = true;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
    bool structured_;
    QSet<QString> collapsedDirectories_;
};

#endif // BFC_FOLDERRESULTMODEL_H
