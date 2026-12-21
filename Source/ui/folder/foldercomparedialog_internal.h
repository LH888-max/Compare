#ifndef FOLDERCOMPAREDIALOG_INTERNAL_H
#define FOLDERCOMPAREDIALOG_INTERNAL_H

#include "foldercomparedialog.h"

#include "apptheme.h"
#include "archivecomparer.h"
#include "asynctaskhost.h"
#include "folderfilterbar.h"
#include "folderrename.h"
#include "folderreport.h"
#include "foldersync.h"
#include "foldersyncpanel.h"
#include "folderwidgets.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMutex>
#include <QMutexLocker>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QScrollBar>
#include <QShortcut>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QSpinBox>
#include <QStyle>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWaitCondition>
#include <QWidget>

#include <algorithm>
#include <atomic>

namespace foldercomparedialog_detail {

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

inline QString formatSize(qint64 bytes)
{
    if (bytes < 0) {
        return text("-");
    }
    const double value = static_cast<double>(bytes);
    if (bytes >= 1024ll * 1024ll * 1024ll) {
        return QString::number(value / 1024.0 / 1024.0 / 1024.0, 'f', 2) + text(" GB");
    }
    if (bytes >= 1024ll * 1024ll) {
        return QString::number(value / 1024.0 / 1024.0, 'f', 2) + text(" MB");
    }
    if (bytes >= 1024ll) {
        return QString::number(value / 1024.0, 'f', 2) + text(" KB");
    }
    return QString::number(bytes) + text(" B");
}

inline QString formatTime(qint64 modifiedMs)
{
    return modifiedMs < 0
        ? text("-")
        : QDateTime::fromMSecsSinceEpoch(modifiedMs)
              .toString(text("yyyy-MM-dd HH:mm:ss"));
}

} // namespace foldercomparedialog_detail

struct FolderCompareDialog::OperationPauseGate {
    QMutex mutex;
    QWaitCondition cv;
    std::atomic_bool paused{false};
    std::atomic_bool canceled{false};

    void requestPause()
    {
        QMutexLocker locker(&mutex);
        paused.store(true, std::memory_order_release);
    }

    void resume()
    {
        QMutexLocker locker(&mutex);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }

    void cancel()
    {
        QMutexLocker locker(&mutex);
        canceled.store(true, std::memory_order_release);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }
};

class BatchRenameDialog final : public QDialog {
public:
    BatchRenameDialog(const QVector<foldercompare::FolderEntry>& entries,
                      bool onRight,
                      const QString& leftRoot,
                      const QString& rightRoot,
                      QWidget* parent);

    const folderoperation::Plan& plan() const { return plan_; }

private:
    void updatePreview();

    QVector<foldercompare::FolderEntry> entries_;
    bool onRight_ = false;
    QString leftRoot_;
    QString rightRoot_;
    folderoperation::Plan plan_;
    QLineEdit* findEdit_ = nullptr;
    QLineEdit* replaceEdit_ = nullptr;
    QLineEdit* prefixEdit_ = nullptr;
    QLineEdit* suffixEdit_ = nullptr;
    QCheckBox* regexCheck_ = nullptr;
    QCheckBox* caseCheck_ = nullptr;
    QCheckBox* includeExtCheck_ = nullptr;
    QCheckBox* numberCheck_ = nullptr;
    QComboBox* caseCombo_ = nullptr;
    QSpinBox* startSpin_ = nullptr;
    QSpinBox* widthSpin_ = nullptr;
    QTableWidget* previewTable_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* cancelBtn_ = nullptr;
    QPushButton* acceptBtn_ = nullptr;
};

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
    bool toggleDirectory(int row);
    int visibleFileCount() const;
    bool matchesEntry(const foldercompare::FolderEntry& entry) const;
    foldercompare::DirectorySummary directorySummary(const QString& dirPath) const;

private:
    foldersync::SyncAction effectiveSyncAction(const foldercompare::FolderEntry& entry) const;
    QVariant value(const foldercompare::FolderEntry& entry, int column) const;
    static QString parentDir(const QString& relPath);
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
    std::function<void(int, bool, const QString&)> inlineRenameHandler_;
    int inlineEditRow_ = -1;
    int inlineEditSide_ = 0;
    int filter_;
    QString quickFilter_;
    qint64 timestampToleranceMs_ = 2000;
    bool ignoreDstHour_ = false;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
    bool structured_;
    QSet<QString> collapsedDirectories_;
};

#endif // FOLDERCOMPAREDIALOG_INTERNAL_H
