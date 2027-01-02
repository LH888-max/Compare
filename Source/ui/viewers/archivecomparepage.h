#ifndef ARCHIVECOMPAREPAGE_H
#define ARCHIVECOMPAREPAGE_H

#include "archivecomparer.h"

#include "iworkflowpage.h"
#include "shellstatus.h"

#include <QHash>
#include <QJsonObject>
#include <QWidget>
#include <memory>
#include <optional>

namespace comparetask {
class AsyncTaskHost;
}
class ArchiveResultModel;
class ArchiveTreeModel;
class EmptyStateOverlay;
class SessionRulesDialog;
class PairedResultView;
class QCheckBox;
class QComboBox;
class QAction;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableView;
class QTemporaryDir;
class QToolButton;
class QTreeView;

class ArchiveComparePage : public QWidget, public IWorkflowPage {
    Q_OBJECT

public:
    ArchiveComparePage(const QString& leftPath,
                         const QString& rightPath,
                         QWidget* parent = 0,
                       const workflowux::AppMenus& menus = {});
    ~ArchiveComparePage();
    void runCompare();
    bool canRecompare() const override;
    void recompare();
    bool busy() const;
    void cancelCompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    bool rejectBusyDrop() override;
    void setDropStatus(const QString& message) override;
    std::optional<bool> dropSide(const QPoint& globalPos) const;
    void dropFiles(const QStringList& paths, std::optional<bool> side);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    QString workflowId() const override { return workflowid::id(workflowid::kArchive); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override;
    bool triggerRecompare() override { recompare(); return true; }
    bool openWorkflowPair(const QString& leftPath,
                          const QString& rightPath,
                          bool autoStart = true) override
    {
        if (busy()) return false;
        setInputPath(false, leftPath);
        setInputPath(true, rightPath);
        if (autoStart) recompare();
        return true;
    }
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override
    {
        if (rejectBusyDrop()) return true;
        std::optional<bool> side = forcedSide;
        if (!side && target && position.x() >= 0 && position.y() >= 0) {
            side = dropSide(target->mapToGlobal(position.toPoint()));
        }
        dropFiles(paths, side);
        return true;
    }
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override
    {
        Q_UNUSED(onDirtyChanged);
        if (!receiver) return;
        if (onInputsChanged) connect(this, &ArchiveComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &ArchiveComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
    bool canPrint() const { return !differences_.isEmpty(); }
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;
    Q_INVOKABLE bool extractPathTo(bool rightSide,
                                   const QString& entryPath,
                                   bool isDirectory,
                                   const QString& targetDir);
    Q_INVOKABLE void setSessionPassword(bool rightSide, const QString& password);
    Q_INVOKABLE void clearSessionPasswords();

signals:
    void busyChanged();
    void inputsChanged();
    void openFilesRequested(const QString& leftPath, const QString& rightPath);

private slots:
    void openSelectedEntry(int row, int column);
    void browseLeft();
    void browseRight();
    void exportReport();
    void startCompare();
    void swapSides();
    void updateProgress(const QString& phase,
                        quint64 entriesTotal,
                        quint64 entriesProcessed);
    void comparisonCompleted(
        const QVector<archivecompare::ArchiveDifference>& differences);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void applyFilter(int index);

private:
    void notifyInputsChanged();
    void setRunning(bool running);
    void setWriteBusy(bool running, const QString& statusText = QString());
    void updateEncryptedBanner();
    void populateTable();
    void initTreeModel();
    void selectTreeDiffIndex(int diffIdx);
    void syncPairedRowFromTreeIndex(const QModelIndex& idx);
    void openTreeIndex(const QModelIndex& idx);
    void openDiffEntryAsync(int diffIndex, int attempt = 0);
    void rebuildTreeView();
    void expandTreeSafely();
    void setupExtractContextMenus();
    bool selectedArchiveTarget(QString* outPath, bool* outIsDir,
                               bool* outHasLeft, bool* outHasRight) const;
    void promptExtractSelected(bool rightSide);
    void promptUnlockEncryptedArchive();
    QString sessionPasswordFor(const QString& archivePath) const;
    void storeSessionPassword(const QString& archivePath, const QString& password);
    void evictSessionPassword(const QString& archivePath);

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* quickFilterEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QCheckBox* timestampsCheck_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QPushButton* extractLeftButton_;
    QPushButton* extractRightButton_;
    QPushButton* unlockButton_;
    QComboBox* filterCombo_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QToolButton* advancedButton_;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* sameButton_;
    QToolButton* treeViewButton_;
    QToolButton* expandAllButton_ = nullptr;
    QToolButton* collapseAllButton_ = nullptr;
    QToolButton* swapButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* advancedAction_;
    QAction* viewAllAction_ = nullptr;
    QAction* viewDiffsAction_ = nullptr;
    QAction* viewSameAction_ = nullptr;
    QAction* treeViewAction_ = nullptr;
    QAction* expandAllAction_ = nullptr;
    QAction* collapseAllAction_ = nullptr;
    QWidget* encryptedBanner_ = nullptr;
    QLabel* encryptedBannerLabel_ = nullptr;
    QPushButton* encryptedBannerUnlockBtn_ = nullptr;
    PairedResultView* pairedResults_;
    QTreeView* treeView_;
    ArchiveTreeModel* treeModel_ = nullptr;
    EmptyStateOverlay* treeEmptyOverlay_ = nullptr;
    SessionRulesDialog* rulesDialog_ = nullptr;
    QTableView* table_;
    ArchiveResultModel* model_;
    comparetask::AsyncTaskHost* taskHost_;
    bool comparisonComplete_;
    bool syncingSelection_ = false;
    bool writeBusy_ = false;
    QVector<archivecompare::ArchiveDifference> differences_;
    std::unique_ptr<QTemporaryDir> extractDir_;
    int extractSeq_ = 0;
    bool restoring_;
    QHash<QString, QString> sessionPasswords_;
    bool leftNeedsPassword_ = false;
    bool rightNeedsPassword_ = false;
    archivecompare::ArchiveAuthStatus lastAuthStatus_ = archivecompare::ArchiveAuthStatus::None;
};

#endif // ARCHIVECOMPAREPAGE_H
