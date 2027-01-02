#ifndef FOLDERMERGEPAGE_H
#define FOLDERMERGEPAGE_H

#include "foldermerge.h"
#include "iworkflowpage.h"
#include "shellstatus.h"

#include <QWidget>
#include <QJsonObject>
#include <optional>

class EmptyStateOverlay;
class QAction;
class QCheckBox;
class SessionRulesDialog;
class QComboBox;
class QLineEdit;
class QLabel;
class QProgressBar;
class QPushButton;
class QTableView;
class QToolButton;
class FolderMergeTableModel;

namespace comparetask {
class AsyncTaskHost;
}
namespace pairedresultview_detail {
class RowDifferenceOverview;
}

class FolderMergePage : public QWidget, public IWorkflowPage, public IMergeWorkflowPage {
    Q_OBJECT

public:
    explicit FolderMergePage(const QString& basePath = QString(),
                               const QString& leftPath = QString(),
                               const QString& rightPath = QString(),
                               QWidget* parent = 0,
                               const workflowux::AppMenus& menus = {});
    ~FolderMergePage() override;

    bool busy() const;
    QString inputPath(int slot) const;
    void setInputPath(int slot, const QString& path);
    bool rejectBusyDrop() override;
    void setDropStatus(const QString& message) override;
    std::optional<int> dropSlot(const QPoint& globalPos) const;
    void dropFolders(const QStringList& paths, std::optional<int> slot);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    QString workflowId() const override { return workflowid::id(workflowid::kFolderMerge); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelTask(); }
    bool supportsMenuRecompare() const override { return false; }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void onRestoredFromPersistence(bool isCurrentTab) override
    {
        Q_UNUSED(isCurrentTab);
        scheduleAutoAnalyze();
    }
    void applyPreferences() override;
    int maxDropCount() const override { return 3; }
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override
    {
        if (forcedSide.has_value()) return false;
        if (rejectBusyDrop()) return true;
        const auto globalPos = (target && position.x() >= 0 && position.y() >= 0)
            ? std::optional<QPoint>(target->mapToGlobal(position.toPoint()))
            : std::nullopt;
        dropFolders(paths, globalPos ? dropSlot(*globalPos) : std::nullopt);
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
        if (onInputsChanged) connect(this, &FolderMergePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &FolderMergePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
    bool markWorkflowRelativePathMerged(const QString& relPath, const QString& savedPath) override
    {
        return markRelativePathMerged(relPath, savedPath);
    }
    bool startWorkflowThreeWayMerge(
        const QString& basePath,
        const QString& leftPath,
        const QString& rightPath,
        const QString& outputPath,
        QObject* receiver,
        const std::function<void(const QString&)>& onMergedSaved) override
    {
        Q_UNUSED(receiver);
        Q_UNUSED(onMergedSaved);
        if (!leftPath.isEmpty()) setInputPath(0, leftPath);
        if (!basePath.isEmpty()) setInputPath(1, basePath);
        if (!rightPath.isEmpty()) setInputPath(2, rightPath);
        if (!outputPath.isEmpty()) setInputPath(3, outputPath);
        if (!basePath.isEmpty() && !leftPath.isEmpty() && !rightPath.isEmpty()) {
            analyze();
        }
        return true;
    }
    bool canPrint() const { return !entries_.isEmpty(); }
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void inputsChanged();
    void busyChanged();
    void openTextMergeRequested(const QString& basePath,
                                const QString& leftPath,
                                const QString& rightPath,
                                const QString& outputPath,
                                const QString& relativePath);
    void openFilesRequested(const QString& leftPath, const QString& rightPath);

public slots:
    void analyze();
    void cancelTask();
    bool markRelativePathMerged(const QString& relativePath, const QString& savedPath);

private slots:
    void browseLeft();
    void browseBase();
    void browseRight();
    void browseOutput();
    void chooseLeft();
    void chooseBase();
    void chooseRight();
    void chooseSkip();
    void execute();

private:
    void notifyInputsChanged();
    void setRunning(bool running);
    void updateChoiceButtons();
    bool shouldAutoAnalyze() const;
    void scheduleAutoAnalyze();
    void choose(foldermerge::MergeChoice choice);
    bool entryMatchesFilter(const foldermerge::MergeEntry& entry) const;
    void rebuildTable();
    void updateSummary();
    void setDetailColumnsVisible(bool visible);
    void setStructuredTreeMode(bool enabled);
    void expandAllDirectories();
    void collapseAllDirectories();
    void jumpConflict(int dir);
    int entryIndexAtRow(int row) const;
    bool isDirectoryRow(int row) const;
    bool toggleDirectoryRow(int row);
    void initTableModel();

    QLineEdit* leftEdit_;
    QLineEdit* baseEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* outputEdit_;
    QPushButton* leftBrowse_;
    QPushButton* baseBrowse_;
    QPushButton* rightBrowse_;
    QPushButton* outputBrowse_;
    QPushButton* analyzeButton_;
    QPushButton* executeButton_;
    QPushButton* cancelButton_;
    QAction* analyzeAction_;
    QAction* executeAction_;
    QAction* cancelAction_;
    QPushButton* leftChoiceButton_;
    QPushButton* baseChoiceButton_;
    QPushButton* rightChoiceButton_;
    QPushButton* skipChoiceButton_;
    QAction* leftChoiceAction_ = nullptr;
    QAction* baseChoiceAction_ = nullptr;
    QAction* rightChoiceAction_ = nullptr;
    QAction* skipChoiceAction_ = nullptr;
    QToolButton* prevConflictBtn_ = nullptr;
    QToolButton* nextConflictBtn_ = nullptr;
    QAction* viewAllAction_ = nullptr;
    QAction* viewConflictsAction_ = nullptr;
    QAction* viewChangedAction_ = nullptr;
    QAction* structuredTreeAction_ = nullptr;
    QAction* expandAllAction_ = nullptr;
    QAction* collapseAllAction_ = nullptr;
    QAction* detailColumnsAction_ = nullptr;
    QAction* printPreviewAction_ = nullptr;
    QAction* exportPdfAction_ = nullptr;
    QComboBox* filterCombo_ = nullptr;
    QLineEdit* filterEdit_ = nullptr;
    QToolButton* rulesToggleButton_ = nullptr;
    SessionRulesDialog* rulesDialog_ = nullptr;
    EmptyStateOverlay* emptyOverlay_ = nullptr;
    QLineEdit* includeEdit_ = nullptr;
    QLineEdit* excludeEdit_ = nullptr;
    QCheckBox* hiddenCheck_ = nullptr;
    QLabel* summaryLabel_;
    QProgressBar* progressBar_;
    QTableView* table_;
    pairedresultview_detail::RowDifferenceOverview* diffOverview_ = nullptr;
    FolderMergeTableModel* tableModel_ = nullptr;
    QVector<foldermerge::MergeEntry> entries_;
    int lastSkippedSymlinks_ = 0;
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
    bool restoring_ = false;
    bool autoAnalyzeScheduled_ = false;
};

#endif // FOLDERMERGEPAGE_H
