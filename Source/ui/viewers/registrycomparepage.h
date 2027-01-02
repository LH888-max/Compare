#ifndef REGISTRYCOMPAREPAGE_H
#define REGISTRYCOMPAREPAGE_H

#include "registrycomparer.h"

#include "iworkflowpage.h"
#include "shellstatus.h"

#include <QWidget>
#include <QJsonObject>
#include <optional>

class QLabel;
class QAction;
class QCheckBox;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableView;
namespace comparetask {
class AsyncTaskHost;
}
class EmptyStateOverlay;
class RegistryResultModel;
class RegistryTreeModel;
class SessionRulesDialog;
class PairedResultView;
class QToolButton;
class QTreeView;

class RegistryComparePage : public QWidget, public IWorkflowPage {
    Q_OBJECT

public:
    RegistryComparePage(const QString& leftPath = QString(),
                          const QString& rightPath = QString(),
                          QWidget* parent = 0,
                       const workflowux::AppMenus& menus = {});
    ~RegistryComparePage();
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
    QString workflowId() const override { return workflowid::id(workflowid::kRegistry); }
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
        if (onInputsChanged) connect(this, &RegistryComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &RegistryComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
    bool canPrint() const { return result_.ok; }
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void busyChanged();
    void inputsChanged();

private slots:
    void browseLeft();
    void browseRight();
    void promptLiveKey(bool rightSide);
    void startCompare();
    void swapSides();
    void exportReport();
    void exportPatch();
    void updateProgress(int phase, quint64 bytesReadA, quint64 bytesReadB,
                        quint64 sizeA, quint64 sizeB, quint64 entries,
                        quint64 differences);
    void comparisonCompleted(const registrycompare::RegistryCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

private:
    void notifyInputsChanged();
    void clearResultBeforeCompare();
    void populateTable();
    void setRunning(bool running);
    void initTreeView();
    void rebuildTreeView();
    void expandTreeSafely();
    void selectTreeIdentity(const QString& identity);
    void syncPairedRowFromTreeIndex(const QModelIndex& idx);
    void copyCurrentSelection(bool keyOnly);

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* quickFilterEdit_;
    QCheckBox* ignoreCaseCheck_;
    QCheckBox* ignoreWhitespaceCheck_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QPushButton* leftLiveButton_;
    QPushButton* rightLiveButton_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QPushButton* exportPatchButton_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QToolButton* advancedButton_;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* sameButton_;
    QToolButton* treeViewButton_ = nullptr;
    QToolButton* expandAllButton_ = nullptr;
    QToolButton* collapseAllButton_ = nullptr;
    QToolButton* swapButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* exportPatchAction_;
    QAction* advancedAction_;
    QAction* viewAllAction_ = nullptr;
    QAction* viewDiffsAction_ = nullptr;
    QAction* viewSameAction_ = nullptr;
    QAction* treeViewAction_ = nullptr;
    QAction* expandAllAction_ = nullptr;
    QAction* collapseAllAction_ = nullptr;
    QWidget* advancedWidget_;
    SessionRulesDialog* rulesDialog_ = nullptr;
    EmptyStateOverlay* emptyOverlay_ = nullptr;
    PairedResultView* pairedResults_;
    QTreeView* treeView_ = nullptr;
    RegistryTreeModel* treeModel_ = nullptr;
    QTableView* table_;
    RegistryResultModel* model_;
    comparetask::AsyncTaskHost* taskHost_;
    registrycompare::RegistryCompareResult result_;
    int filterMode_ = 0; // 0=全部, 1=仅差异, 2=仅相同
    bool syncingSelection_ = false;
    bool restoring_;
};

#endif // REGISTRYCOMPAREPAGE_H
