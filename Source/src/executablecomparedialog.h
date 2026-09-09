#ifndef EXECUTABLECOMPAREDIALOG_H
#define EXECUTABLECOMPAREDIALOG_H

#include "executablecomparer.h"

#include <QDialog>

class ExecutableCompareThread;
class ExecutableResultModel;
class PairedResultView;
class QCheckBox;
class QAction;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableView;
class QToolButton;

class ExecutableCompareDialog : public QDialog {
    Q_OBJECT

public:
    ExecutableCompareDialog(const QString& leftPath,
                            const QString& rightPath,
                            QWidget* parent = 0);
    ~ExecutableCompareDialog();
    void runCompare();

private slots:
    void browseLeft();
    void browseRight();
    void startCompare();
    void cancelCompare();
    void swapSides();
    void exportReport();
    void updateProgress(int filesProcessed, int filesTotal);
    void comparisonCompleted(const executablecompare::ExecutableCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void populateTable();

private:
    void setRunning(bool running);

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QCheckBox* differencesOnlyCheck_;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* sameButton_;
    QToolButton* minorButton_;
    QToolButton* rulesButton_;
    QToolButton* nextButton_;
    QToolButton* previousButton_;
    QToolButton* swapButton_;
    QToolButton* reloadButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* differencesAction_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    PairedResultView* pairedResults_;
    QTableView* table_;
    ExecutableResultModel* model_;
    ExecutableCompareThread* thread_;
    executablecompare::ExecutableCompareResult result_;
};

#endif // EXECUTABLECOMPAREDIALOG_H
