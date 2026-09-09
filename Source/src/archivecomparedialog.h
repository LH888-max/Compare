#ifndef ARCHIVECOMPAREDIALOG_H
#define ARCHIVECOMPAREDIALOG_H

#include "archivecomparer.h"

#include <QDialog>

class ArchiveCompareThread;
class ArchiveResultModel;
class PairedResultView;
class QCheckBox;
class QComboBox;
class QAction;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableView;
class QToolButton;

class ArchiveCompareDialog : public QDialog {
    Q_OBJECT

public:
    ArchiveCompareDialog(const QString& leftPath,
                         const QString& rightPath,
                         QWidget* parent = 0);
    ~ArchiveCompareDialog();
    void runCompare();

private slots:
    void browseLeft();
    void browseRight();
    void exportReport();
    void startCompare();
    void cancelCompare();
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
    void setRunning(bool running);
    void populateTable();

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QCheckBox* timestampsCheck_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QComboBox* filterCombo_;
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
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* advancedAction_;
    PairedResultView* pairedResults_;
    QTableView* table_;
    ArchiveResultModel* model_;
    ArchiveCompareThread* thread_;
    bool comparisonComplete_;
    QVector<archivecompare::ArchiveDifference> differences_;
};

#endif // ARCHIVECOMPAREDIALOG_H
