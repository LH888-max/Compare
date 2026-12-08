#ifndef FOLDERMERGEDIALOG_H
#define FOLDERMERGEDIALOG_H

#include "foldermerge.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDialog>
#include <QJsonObject>
#include <optional>

class QAction;
class QLineEdit;
class QLabel;
class QProgressBar;
class QPushButton;
class QTableWidget;
class MergeScanThread;
class MergeCopyThread;

class FolderMergeDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    explicit FolderMergeDialog(const QString& basePath = QString(),
                               const QString& leftPath = QString(),
                               const QString& rightPath = QString(),
                               QWidget* parent = 0,
                               const workflowux::AppMenus& menus = {});
    ~FolderMergeDialog() override;

    bool busy() const;
    QString inputPath(int slot) const;
    void setInputPath(int slot, const QString& path);
    void setDropStatus(const QString& message);
    std::optional<int> dropSlot(const QPoint& globalPos) const;
    void dropFolders(const QStringList& paths, std::optional<int> slot);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    QString workflowId() const override { return QStringLiteral("foldermerge"); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelTask(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override { workflowux::refreshPagePreferences(this); }
    bool canPrint() const { return !entries_.isEmpty(); }
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void inputsChanged();
    void busyChanged();
    void openTextMergeRequested(const QString& basePath,
                                const QString& leftPath,
                                const QString& rightPath,
                                const QString& outputPath);

public slots:
    void analyze();
    void cancelTask();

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
    void setRunning(bool running);
    void choose(foldermerge::MergeChoice choice);
    void rebuildTable();
    void updateSummary();

    QLineEdit* leftEdit_;
    QLineEdit* baseEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* outputEdit_;
    QPushButton* leftBrowse_;
    QPushButton* baseBrowse_;
    QPushButton* rightBrowse_;
    QPushButton* outputBrowse_;
    QPushButton* analyzeButton_;
    QPushButton* executeButton_;
    QPushButton* cancelButton_;
    QAction* analyzeAction_;
    QAction* executeAction_;
    QAction* cancelAction_;
    QPushButton* leftChoiceButton_;
    QPushButton* baseChoiceButton_;
    QPushButton* rightChoiceButton_;
    QPushButton* skipChoiceButton_;
    QLabel* summaryLabel_;
    QProgressBar* progressBar_;
    QTableWidget* table_;
    QVector<foldermerge::MergeEntry> entries_;
    MergeScanThread* scanThread_ = nullptr;
    MergeCopyThread* copyThread_ = nullptr;
    bool restoring_ = false;
};

#endif // FOLDERMERGEDIALOG_H
