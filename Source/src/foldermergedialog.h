#ifndef FOLDERMERGEDIALOG_H
#define FOLDERMERGEDIALOG_H

#include "foldermerge.h"

#include <QDialog>

class QLineEdit;
class QLabel;
class QPushButton;
class QTableWidget;

class FolderMergeDialog : public QDialog {
    Q_OBJECT

public:
    explicit FolderMergeDialog(const QString& basePath = QString(),
                               const QString& leftPath = QString(),
                               const QString& rightPath = QString(),
                               QWidget* parent = 0);

private slots:
    void browseLeft();
    void browseBase();
    void browseRight();
    void browseOutput();
    void analyze();
    void chooseLeft();
    void chooseBase();
    void chooseRight();
    void chooseSkip();
    void execute();

private:
    void choose(foldermerge::MergeChoice choice);
    void rebuildTable();
    void updateSummary();

    QLineEdit* leftEdit_;
    QLineEdit* baseEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* outputEdit_;
    QPushButton* analyzeButton_;
    QPushButton* executeButton_;
    QPushButton* leftChoiceButton_;
    QPushButton* baseChoiceButton_;
    QPushButton* rightChoiceButton_;
    QPushButton* skipChoiceButton_;
    QLabel* summaryLabel_;
    QTableWidget* table_;
    QVector<foldermerge::MergeEntry> entries_;
};

#endif // FOLDERMERGEDIALOG_H
