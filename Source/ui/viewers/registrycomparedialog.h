#ifndef REGISTRYCOMPAREDIALOG_H
#define REGISTRYCOMPAREDIALOG_H

#include "registrycomparer.h"

#include "iworkflowpage.h"
#include "workflowux.h"

#include <QDialog>
#include <QJsonObject>
#include <optional>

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

class RegistryCompareDialog : public QDialog, public IWorkflowPage {
    Q_OBJECT

public:
    RegistryCompareDialog(const QString& leftPath = QString(),
                          const QString& rightPath = QString(),
                          QWidget* parent = 0,
                       const workflowux::AppMenus& menus = {});
    ~RegistryCompareDialog();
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
    QString workflowId() const override { return QStringLiteral("registry"); }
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
    void browseTemporaryDirectory();
    void startCompare();
    void swapSides();
    void exportReport();
    void exportPatch();
    void updateProgress(int phase, quint64 bytesReadA, quint64 bytesReadB,
                        quint64 sizeA, quint64 sizeB, quint64 entries,
                        quint64 differences);
    void comparisonCompleted(const registrycompare::RegistryCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

private:
    void notifyInputsChanged();
    void populateTable();
    void setRunning(bool running);

    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QLineEdit* quickFilterEdit_;
    QLineEdit* temporaryEdit_;
    QSpinBox* memorySpin_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QPushButton* temporaryButton_;
    QPushButton* startButton_;
    QPushButton* cancelButton_;
    QPushButton* exportButton_;
    QPushButton* exportPatchButton_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QToolButton* advancedButton_;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* sameButton_;
    QToolButton* swapButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* exportPatchAction_;
    QAction* advancedAction_;
    QWidget* advancedWidget_;
    PairedResultView* pairedResults_;
    QTableView* table_;
    RegistryResultModel* model_;
    RegistryCompareThread* thread_;
    registrycompare::RegistryCompareResult result_;
    int filterMode_ = 1; // 0=全部, 1=仅差异, 2=仅相同
    bool restoring_;
};

#endif // REGISTRYCOMPAREDIALOG_H
