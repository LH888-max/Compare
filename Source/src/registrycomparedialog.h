#ifndef REGISTRYCOMPAREDIALOG_H
#define REGISTRYCOMPAREDIALOG_H

#include "registrycomparer.h"

#include <QDialog>

class QLabel;
class QAction;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableView;
class RegistryCompareThread;
class RegistryResultModel;
class PairedResultView;
class QToolButton;

class RegistryCompareDialog : public QDialog {
    Q_OBJECT

public:
    RegistryCompareDialog(const QString& leftPath = QString(),
                          const QString& rightPath = QString(),
                          QWidget* parent = 0);
    ~RegistryCompareDialog();
    void runCompare();

private slots:
    void browseLeft();
    void browseRight();
    void browseTemporaryDirectory();
    void startCompare();
    void cancelCompare();
    void swapSides();
    void exportReport();
    void updateProgress(int phase, quint64 bytesReadA, quint64 bytesReadB,
                        quint64 sizeA, quint64 sizeB, quint64 entries,
                        quint64 differences);
    void comparisonCompleted(const registrycompare::RegistryCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

private:
    void populateTable();
    void setRunning(bool running);

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* temporaryEdit_;
    QSpinBox* memorySpin_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QPushButton* temporaryButton_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QToolButton* advancedButton_;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* sameButton_;
    QToolButton* copyButton_;
    QToolButton* nextButton_;
    QToolButton* previousButton_;
    QToolButton* swapButton_;
    QToolButton* reloadButton_;
    QToolButton* expandButton_;
    QToolButton* collapseButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* advancedAction_;
    QWidget* advancedWidget_;
    PairedResultView* pairedResults_;
    QTableView* table_;
    RegistryResultModel* model_;
    RegistryCompareThread* thread_;
    registrycompare::RegistryCompareResult result_;
};

#endif // REGISTRYCOMPAREDIALOG_H
