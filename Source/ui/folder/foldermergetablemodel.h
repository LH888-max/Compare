#ifndef FOLDERMERGETABLEMODEL_H
#define FOLDERMERGETABLEMODEL_H

#include "foldermerge.h"

#include <QAbstractTableModel>
#include <QList>
#include <QSet>
#include <QString>
#include <QVector>

class FolderMergeTableModel final : public QAbstractTableModel {
public:
    struct DisplayRow {
        bool isDir = false;
        int depth = 0;
        int entryIndex = -1;
        QString dirPath;
        QString label;
        int childCount = 0;
        int conflictCount = 0;
    };

    FolderMergeTableModel(const QVector<foldermerge::MergeEntry>* entries, QObject* parent);

    void setStructured(bool on);
    bool isStructured() const;
    void setVisibleIndices(QVector<int> indices);
    bool isDirectoryRow(int row) const;
    QString dirPathAt(int row) const;
    int depthAt(int row) const;
    int rowForEntryIndex(int entryIdx) const;
    int rowForDirPath(const QString& dirPath) const;
    void refreshDirectoryCounts();
    bool toggleDirectory(int row);
    void expandAll();
    void collapseAll();
    QVector<int> entryIndicesForRow(int row) const;
    void notifyRowsChanged(const QList<int>& rows);
    int entryIndexAt(int row) const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    static bool isEntryConflict(const foldermerge::MergeEntry& e);
    void rebuildRows();

    const QVector<foldermerge::MergeEntry>* entries_ = nullptr;
    QVector<int> visibleIndices_;
    QVector<DisplayRow> rows_;
    QSet<QString> collapsedDirs_;
    bool structured_ = true;
};

#endif // FOLDERMERGETABLEMODEL_H
