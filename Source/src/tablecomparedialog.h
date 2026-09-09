#ifndef TABLECOMPAREDIALOG_H
#define TABLECOMPAREDIALOG_H

#include "tablecomparer.h"

#include <QDialog>

class TableCompareThread;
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
class QTableView;
class QToolButton;

class TableCompareDialog : public QDialog {
    Q_OBJECT

public:
    TableCompareDialog(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = 0);
    ~TableCompareDialog();
    void runCompare();

private slots:
    void browseLeft();
    void browseRight();
    void browseSortTemporaryDirectory();
    void refreshXlsxSheets();
    void updateSortControls();
    void startCompare();
    void cancelCompare();
    void exportReport();
    void updateProgress(quint64 sizeA,
                        quint64 sizeB,
                        quint64 bytesReadA,
                        quint64 bytesReadB,
                        quint64 differencesFound,
                        int phase);
    void comparisonCompleted(const tablecompare::TableCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

private:
    void setRunning(bool running);
    void populateTable();
    bool parseAdditionalKeyColumns(QVector<int>* columns, QString* error) const;
    bool parseIgnoredColumns(const QVector<int>& keyColumns,
                             QSet<int>* columns,
                             QString* error) const;

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QComboBox* xlsxSheetCombo_;
    QComboBox* delimiterCombo_;
    QCheckBox* headerCheck_;
    QCheckBox* alignColumnsCheck_;
    QSpinBox* keyColumnSpin_;
    QLineEdit* additionalKeyColumnsEdit_;
    QCheckBox* whitespaceCheck_;
    QCheckBox* caseCheck_;
    QLineEdit* ignoredColumnsEdit_;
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
    QToolButton* advancedButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* advancedAction_;
    QWidget* advancedWidget_;
    PairedResultView* pairedResults_;
    QTableView* table_;
    TableResultModel* model_;
    TableCompareThread* thread_;
    tablecompare::TableCompareOptions lastOptions_;
    tablecompare::TableCompareResult lastResult_;
    QString lastLeftPath_;
    QString lastRightPath_;
};

#endif // TABLECOMPAREDIALOG_H
