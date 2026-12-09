#ifndef TABLECOMPAREDIALOG_H
#define TABLECOMPAREDIALOG_H

#include "tablecomparer.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDialog>
#include <QJsonObject>
#include <optional>

namespace comparetask {
class AsyncTaskHost;
}
class TableResultModel;
class PairedResultView;
class QCheckBox;
class QAction;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QSplitter;
class QTableView;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class TableCompareDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    TableCompareDialog(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = 0,
                       const workflowux::AppMenus& menus = {});
    ~TableCompareDialog();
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
    QString workflowId() const override { return QStringLiteral("table"); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override { workflowux::refreshPagePreferences(this); }
    bool triggerRecompare() override { recompare(); return true; }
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
        if (onInputsChanged) connect(this, &TableCompareDialog::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &TableCompareDialog::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
    Q_INVOKABLE void setSearchFilter(const QString& keyword);
    Q_INVOKABLE void resetColumnLayout();
    Q_INVOKABLE bool ignoreDataColumn(int columnIndex, bool triggerRecompare = true);
    bool canPrint() const;
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void busyChanged();
    void inputsChanged();

private slots:
    void browseLeft();
    void browseRight();
    void browseTempDir();
    void refreshXlsxSheets();
    void updateSortControls();
    void startCompare();
    void exportReport();
    void updateProgress(const tablecompare::TableProgress& progress);
    void comparisonCompleted(const tablecompare::TableCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

private:
    void setRunning(bool running);
    void populateTable();
    void applyFilter(int filter);
    void applySearchFilter(const QString& keyword);
    void updateFilterCount();
    void updateCellDetail();
    void showColumnsMenu(const QPoint& globalPos, bool rightPane);
    void showDetailContextMenu(const QPoint& pos);
    void editDetailCell(QTreeWidgetItem* item, bool rightSide);
    void copyDetailCell(QTreeWidgetItem* item, bool leftToRight);
    void writeDetailCell(QTreeWidgetItem* item, bool rightSide, const QString& newValue);
    int physicalColumnForSide(int logicalCol, bool rightSide) const;
    bool readFullCellForSide(const tablecompare::TableDifference& diff,
                             int logicalCol,
                             bool rightSide,
                             QString* valueOut,
                             QString* error) const;
    void notifyInputsChanged();
    bool parseKeyColumns(QVector<int>* columns, QString* error) const;
    bool parseIgnoredColumns(const QVector<int>& keyColumns,
                             QSet<int>* columns,
                             QString* error) const;

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QComboBox* xlsxSheetCombo_;
    QComboBox* rightSheetCombo_;
    QComboBox* mergeModeCombo_;
    QComboBox* formulaModeCombo_;
    QComboBox* delimiterCombo_;
    QCheckBox* headerCheck_;
    QCheckBox* alignColumnsCheck_;
    QSpinBox* keyColumnSpin_;
    QLineEdit* additionalKeyColumnsEdit_;
    QCheckBox* whitespaceCheck_;
    QCheckBox* caseCheck_;
    QLineEdit* ignoredColumnsEdit_;
    QLineEdit* columnMappingEdit_;
    QLineEdit* columnRulesEdit_;
    QDoubleSpinBox* numericToleranceSpin_;
    QSpinBox* dateTimeToleranceSpin_;
    QCheckBox* sortCheck_;
    QSpinBox* sortMemorySpin_;
    QLineEdit* sortTemporaryEdit_;
    QPushButton* sortTemporaryButton_;
    QSpinBox* lookaheadSpin_;
    QSpinBox* recordSizeSpin_;
    QSpinBox* maxDifferencesSpin_;
    QCheckBox* stopAtMaxCheck_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* sameButton_;
    QToolButton* advancedButton_;
    QToolButton* formatButton_;
    QToolButton* swapButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* printPreviewAction_ = nullptr;
    QAction* exportPdfAction_ = nullptr;
    QAction* advancedAction_;
    QWidget* advancedWidget_;
    QLineEdit* searchEdit_ = nullptr;
    QLabel* filterCountLabel_ = nullptr;
    QToolButton* columnsButton_ = nullptr;
    QToolButton* detailButton_ = nullptr;
    QSplitter* contentSplitter_ = nullptr;
    QWidget* detailPane_ = nullptr;
    QLabel* detailTitleLabel_ = nullptr;
    QTreeWidget* detailTree_ = nullptr;
    PairedResultView* pairedResults_;
    QTableView* table_;
    TableResultModel* model_;
    comparetask::AsyncTaskHost* taskHost_;
    tablecompare::TableCompareOptions lastOptions_;
    tablecompare::TableCompareResult lastResult_;
    QString lastLeftPath_;
    QString lastRightPath_;
    bool restoring_;
};

#endif // TABLECOMPAREDIALOG_H
