#ifndef FOLDERMERGEDIALOG_H
#define FOLDERMERGEDIALOG_H

#include "foldermerge.h"
#include "workflowux.h"

#include <QDialog>
#include <QJsonObject>
#include <optional>

class QAction;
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
                               QWidget* parent = 0,
                               const workflowux::AppMenus& menus = {});

    bool busy() const { return false; }
    QString inputPath(int slot) const;
    void setInputPath(int slot, const QString& path);
    void setDropStatus(const QString& message);
    std::optional<int> dropSlot(const QPoint& globalPos) const;
    void dropFolders(const QStringList& paths, std::optional<int> slot);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);

signals:
    void inputsChanged();

public slots:
    void analyze();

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
    void choose(foldermerge::MergeChoice choice);
    void rebuildTable();
    void updateSummary();

    QLineEdit* leftEdit_;
    QLineEdit* baseEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* outputEdit_;
    QPushButton* analyzeButton_;
    QPushButton* executeButton_;
    QAction* executeAction_;
    QPushButton* leftChoiceButton_;
    QPushButton* baseChoiceButton_;
    QPushButton* rightChoiceButton_;
    QPushButton* skipChoiceButton_;
    QLabel* summaryLabel_;
    QTableWidget* table_;
    QVector<foldermerge::MergeEntry> entries_;
    bool restoring_ = false;
};

#endif // FOLDERMERGEDIALOG_H
