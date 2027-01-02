#ifndef TABLECOMPAREPAGE_H
#define TABLECOMPAREPAGE_H

#include "atomicdocumentwriter.h"
#include "iworkflowpage.h"
#include "tablecomparer.h"
#include "tabledirtybuffer.h"
#include "tableeditcontroller.h"
#include "tablehelpers.h"
#include "tablesheetcoordinator.h"
#include "shellstatus.h"

#include <QJsonObject>
#include <QPair>
#include <QVector>
#include <QWidget>
#include <optional>

namespace comparetask {
class AsyncTaskHost;
}
class QTreeWidgetItem;
class TableResultModel;

class TableComparePage : public QWidget, public IWorkflowPage {
    Q_OBJECT

public:
    TableComparePage(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = nullptr,
                       const workflowux::AppMenus& menus = {});
    ~TableComparePage() override;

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

    QString workflowId() const override { return workflowid::id(workflowid::kTable); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    bool hasUnsavedChanges() const override;
    bool saveUnsavedChanges() override;
    void discardUnsavedChanges() override;
    bool resolveUnsavedChanges() override;
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override;
    bool triggerRecompare() override { recompare(); return true; }
    bool openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart = true) override;
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override;
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override;
    void bindDocumentSavedSignal(QObject* receiver,
                                 const std::function<void()>& onSaved) override;

    Q_INVOKABLE void setViewMode(bool gridMode);
    bool isGridMode() const { return gridMode_; }
    Q_INVOKABLE void setSearchFilter(const QString& keyword);
    Q_INVOKABLE void resetColumnLayout();
    Q_INVOKABLE bool ignoreDataColumn(int columnIndex, bool triggerRecompare = true);
    Q_INVOKABLE bool setDataColumnIgnored(int columnIndex, bool ignored, bool triggerRecompare = true);
    Q_INVOKABLE bool setDataColumnUnimportant(int columnIndex, bool unimportant, bool triggerRecompare = true);
    Q_INVOKABLE void setIgnoreMinorDifferences(bool ignore);
    bool isIgnoringMinorDifferences() const { return ignoreMinorDifferences_; }
    Q_INVOKABLE bool setPrimaryKeyColumn(int columnIndex, bool triggerRecompare = true);
    Q_INVOKABLE bool clearPrimaryKeyColumn(bool triggerRecompare = true);
    Q_INVOKABLE bool setAdditionalKeyColumn(int columnIndex, bool enabled, bool triggerRecompare = true);
    Q_INVOKABLE bool setColumnRuleType(int columnIndex, int kind, bool triggerRecompare = true);
    Q_INVOKABLE bool setColumnNumericTolerance(int columnIndex, double tolerance, bool triggerRecompare = true);
    Q_INVOKABLE bool setColumnNumericRelativeTolerance(int columnIndex, double relativeTolerance, bool triggerRecompare = true);
    Q_INVOKABLE bool setColumnDateTimeTolerance(int columnIndex, qint64 seconds, bool triggerRecompare = true);
    Q_INVOKABLE bool resetColumnRules(int columnIndex, bool triggerRecompare = true);
    Q_INVOKABLE bool selectWorkbookSheet(int index);
    Q_INVOKABLE void editGridCell(bool rightSide, int visualRow, int dataCol, const QString& newValue);
    Q_INVOKABLE bool savePendingEdits();
    Q_INVOKABLE bool undoLastCellEdit();
    Q_INVOKABLE bool redoLastCellEdit();
    Q_INVOKABLE int undoDepth() const;
    Q_INVOKABLE int pendingEditCount() const;
    Q_INVOKABLE void setFreezeKeyColumns(bool enabled);
    Q_INVOKABLE bool isFreezeKeyColumnsEnabled() const;
    Q_INVOKABLE void copyGridCell(int visualRow, int dataCol, bool leftToRight);
    Q_INVOKABLE void copyGridRow(int visualRow, bool leftToRight);
    Q_INVOKABLE void deleteGridRow(int visualRow, bool rightSide);
    Q_INVOKABLE bool pasteTableText(bool rightSide, const QString& rawText, bool autoStart = true);
    Q_INVOKABLE bool pasteTableFromClipboard(bool rightSide, bool autoStart = true);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void busyChanged();
    void inputsChanged();
    void unsavedChangesChanged();
    void documentSaved();

private slots:
    void browseLeft();
    void browseRight();
    void autoDetectFixedWidths();
    void refreshXlsxSheets();
    void updateSortControls();
    void startCompare();
    void exportReport();
    void refreshSheetTabs();
    bool showSheetRun(int index);
    void comparisonCompleted(const tablecompare::TableCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

private:
    void wireSignals();
    void setRunning(bool running);
    void updateResultActions();
    void applyFilter(int filter);
    void applySearchFilter(const QString& keyword);
    void updateFilterCount();
    void ensureSummaryModelPopulated();
    const tablecompare::TableDifference* activeDifferenceAtCurrentRow() const;
    int findSummaryRowForDifference(quint64 rowA, quint64 rowB) const;
    int findGridRowForDifference(quint64 rowA, quint64 rowB) const;
    void updateCellDetail();
    void showColumnsMenu(const QPoint& globalPos, bool rightPane, int dataColumn);
    void showDetailContextMenu(const QPoint& pos);
    void editDetailCell(QTreeWidgetItem* item, bool rightSide);
    void copyDetailCell(QTreeWidgetItem* item, bool leftToRight);
    void handleGridFullEdit(bool rightSide, int visualRow, int dataCol);
    void notifyInputsChanged();
    void updateSourceInfo();
    void clearCellEditHistory();
    void syncDirtyUiState();
    bool guardUnsavedChangesBeforeAction();
    TableEditAndExportController::WriteContext writeContext() const;

    tableui::TableControls ui_;
    TableResultModel* model_ = nullptr;
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
    TableSheetCoordinator* sheets_ = nullptr;
    TableEditAndExportController* editor_ = nullptr;
    QTimer* searchDebounceTimer_ = nullptr;
    std::shared_ptr<TableDirtyBuffer> dirtyBuffer_;

    tablecompare::TableCompareOptions lastOptions_;
    tablecompare::TableCompareResult lastResult_;
    bool lastNotifiedDirty_ = false;
    QString lastLeftPath_;
    QString lastRightPath_;
    atomicwriter::FileSnapshot lastLeftSnapshot_;
    atomicwriter::FileSnapshot lastRightSnapshot_;
    int lastLeftOriginRow_ = 1;
    int lastLeftOriginCol_ = 1;
    int lastRightOriginRow_ = 1;
    int lastRightOriginCol_ = 1;
    bool gridMode_ = true;
    bool summaryModelDirty_ = false;
    bool ignoreMinorDifferences_ = false;
    bool syncingViewRow_ = false;
    bool restoring_ = false;
};

#endif // TABLECOMPAREPAGE_H
