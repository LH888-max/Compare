#ifndef TABLEHELPERS_H
#define TABLEHELPERS_H

#include "tablecomparer.h"
#include "tablesheetcoordinator.h"
#include "shellstatus.h"

#include <QIcon>
#include <QString>

class PairedResultView;
class QAction;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QTabBar;
class QTableView;
class QToolButton;
class QTreeWidget;
class SessionRulesDialog;
class QWidget;
class TableColumnRulesPanel;
class TableGridView;
class TableResultModel;

namespace tableui {

struct TableControls {
    QLineEdit* leftEdit = nullptr;
    QLineEdit* rightEdit = nullptr;
    QPushButton* leftButton = nullptr;
    QPushButton* rightButton = nullptr;
    QWidget* sheetBar = nullptr;
    QLabel* xlsxSheetLabel = nullptr;
    QLabel* rightSheetLabel = nullptr;
    QComboBox* xlsxSheetCombo = nullptr;
    QComboBox* rightSheetCombo = nullptr;
    QComboBox* mergeModeCombo = nullptr;
    QComboBox* formulaModeCombo = nullptr;
    QComboBox* delimiterCombo = nullptr;
    QLineEdit* fixedWidthsEdit = nullptr;
    QPushButton* autoDetectWidthsBtn = nullptr;
    QCheckBox* headerCheck = nullptr;
    QCheckBox* alignColumnsCheck = nullptr;
    QSpinBox* keyColumnSpin = nullptr;
    QLineEdit* additionalKeyColumnsEdit = nullptr;
    QCheckBox* whitespaceCheck = nullptr;
    QCheckBox* caseCheck = nullptr;
    QLineEdit* ignoredColumnsEdit = nullptr;
    QLineEdit* unimportantColumnsEdit = nullptr;
    QLineEdit* columnMappingEdit = nullptr;
    QLineEdit* columnRulesEdit = nullptr;
    QDoubleSpinBox* numericToleranceSpin = nullptr;
    QDoubleSpinBox* numericRelativeToleranceSpin = nullptr;
    QSpinBox* dateTimeToleranceSpin = nullptr;
    QCheckBox* sortCheck = nullptr;
    QCheckBox* alignUnsortedCheck = nullptr;
    QPushButton* startButton = nullptr;
    QPushButton* cancelButton = nullptr;
    QPushButton* exportButton = nullptr;
    QProgressBar* progressBar = nullptr;
    QLabel* statusLabel = nullptr;
    QToolButton* allButton = nullptr;
    QToolButton* differencesButton = nullptr;
    QToolButton* sameButton = nullptr;
    QToolButton* ignoreMinorButton = nullptr;
    QToolButton* advancedButton = nullptr;
    QToolButton* formatButton = nullptr;
    QToolButton* swapButton = nullptr;
    QAction* startAction = nullptr;
    QAction* cancelAction = nullptr;
    QAction* leftBrowseAction = nullptr;
    QAction* rightBrowseAction = nullptr;
    QAction* pasteLeftAction = nullptr;
    QAction* pasteRightAction = nullptr;
    QAction* exportAction = nullptr;
    QAction* printPreviewAction = nullptr;
    QAction* exportPdfAction = nullptr;
    QAction* advancedAction = nullptr;
    QAction* saveEditsAction = nullptr;
    QAction* undoEditAction = nullptr;
    QAction* redoEditAction = nullptr;
    QAction* findAction = nullptr;
    QAction* prevDiffAction = nullptr;
    QAction* nextDiffAction = nullptr;
    QAction* detailPanelAction = nullptr;
    QAction* columnsAction = nullptr;
    QAction* freezeKeyColsAction = nullptr;
    QAction* overviewBarAction = nullptr;
    QAction* gridViewAction = nullptr;
    QAction* summaryViewAction = nullptr;
    QWidget* advancedWidget = nullptr;
    TableColumnRulesPanel* columnRulesPanel = nullptr;
    QWidget* sessionAdvancedRow = nullptr;
    SessionRulesDialog* rulesDialog = nullptr;
    QLineEdit* searchEdit = nullptr;
    QLabel* filterCountLabel = nullptr;
    QLabel* sourceInfoLabel = nullptr;
    QToolButton* gridViewButton = nullptr;
    QToolButton* summaryViewButton = nullptr;
    QToolButton* columnsButton = nullptr;
    QToolButton* detailButton = nullptr;
    QSplitter* contentSplitter = nullptr;
    QStackedWidget* viewStack = nullptr;
    TableGridView* gridView = nullptr;
    QWidget* detailPane = nullptr;
    QLabel* detailTitleLabel = nullptr;
    QTreeWidget* detailTree = nullptr;
    PairedResultView* pairedResults = nullptr;
    QTableView* table = nullptr;
    QTabBar* sheetTabs = nullptr;

    TableSheetCoordinator::OptionsControls toOptionsControls() const;
};

void buildTableUi(QWidget* page,
                  const QString& leftPath,
                  const QString& rightPath,
                  TableResultModel* model,
                  const workflowux::AppMenus& menus,
                  TableControls* c);

void applyTableRunningState(TableControls* c, bool running, bool canPrint);

QString sourceInfo(const QString& leftPath,
                   const QString& rightPath,
                   const tablecompare::TableCompareOptions& options,
                   const tablecompare::TableCompareResult& result);

QString editHintText(const QString& leftPath,
                     const QString& rightPath,
                     bool leftEditable,
                     bool rightEditable,
                     bool fixedWidth);

QIcon sheetTabStatusIcon(bool hasRun, bool failed, bool differs, bool dark);

int appendSheetTab(QTabBar* tabs,
                   const QString& label,
                   const QString& tip,
                   bool hasRun,
                   bool failed,
                   bool differs,
                   bool dark);

bool detectSmartHasHeader(const QString& leftPath,
                          char delimiter,
                          const QString& leftSheet,
                          int leftHtmlTable);

void syncNavigationBar(TableGridView* gridView,
                       PairedResultView* pairedResults,
                       bool gridMode,
                       quint64 totalDifferencesFound,
                       bool hasResult);

void wireNavigationButtons(QObject* owner,
                           TableGridView* gridView,
                           PairedResultView* pairedResults,
                           const bool* gridModePtr);

} // namespace tableui

#endif // TABLEHELPERS_H
