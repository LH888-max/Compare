#ifndef EXECUTABLECOMPAREDIALOG_H
#define EXECUTABLECOMPAREDIALOG_H

#include "executablecomparer.h"

#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDialog>
#include <QJsonObject>
#include <optional>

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

class ExecutableCompareDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    ExecutableCompareDialog(const QString& leftPath,
                            const QString& rightPath,
                            QWidget* parent = 0,
                       const workflowux::AppMenus& menus = {});
    ~ExecutableCompareDialog();
    void runCompare();
    bool canRecompare() const;
    void recompare();
    bool busy() const { return thread_ != nullptr; }
    void cancelCompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    bool rejectBusyDrop();
    void setDropStatus(const QString& message);
    std::optional<bool> dropSide(const QPoint& globalPos) const;
    void dropFiles(const QStringList& paths, std::optional<bool> side);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    QString workflowId() const override { return QStringLiteral("executable"); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override { workflowux::refreshPagePreferences(this); }
    bool canPrint() const { return result_.ok; }
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void busyChanged();
    void inputsChanged();

private slots:
    void browseLeft();
    void browseRight();
    void startCompare();
    void swapSides();
    void exportReport();
    void updateProgress(int filesProcessed, int filesTotal);
    void comparisonCompleted(const executablecompare::ExecutableCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void populateTable();

private:
    void notifyInputsChanged();
    void setRunning(bool running);

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* quickFilterEdit_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QCheckBox* differencesOnlyCheck_;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* swapButton_;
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
    bool restoring_;
};

#endif // EXECUTABLECOMPAREDIALOG_H
