#ifndef MEDIACOMPAREDIALOG_H
#define MEDIACOMPAREDIALOG_H

#include "mediacomparer.h"

#include <QDialog>

class MediaCompareThread;
class MediaResultModel;
class PairedResultView;
class QCheckBox;
class QAction;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableView;
class QToolButton;

class MediaCompareDialog : public QDialog {
    Q_OBJECT

public:
    MediaCompareDialog(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = 0);
    ~MediaCompareDialog();
    void runCompare();

private slots:
    void browseLeft();
    void browseRight();
    void startCompare();
    void cancelCompare();
    void swapSides();
    void exportReport();
    void updateProgress(int filesProcessed, int filesTotal, quint64 metadataBytesRead);
    void comparisonCompleted(const mediacompare::MediaCompareResult& result);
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
    QToolButton* playButton_;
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
    MediaResultModel* model_;
    MediaCompareThread* thread_;
    mediacompare::MediaCompareResult result_;
};

#endif // MEDIACOMPAREDIALOG_H
