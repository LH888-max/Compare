#ifndef MEDIACOMPAREPAGE_H
#define MEDIACOMPAREPAGE_H

#include "mediacomparer.h"

#include "iworkflowpage.h"
#include "shellstatus.h"

#include <QWidget>
#include <QJsonObject>
#include <memory>
#include <optional>

class QTemporaryDir;

namespace comparetask {
class AsyncTaskHost;
}
class EmptyStateOverlay;
class MediaCoverPanel;
class MediaResultModel;
class PairedResultView;
class SessionRulesDialog;
class QCheckBox;
class QAction;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTableView;
class QToolButton;

class MediaComparePage : public QWidget, public IWorkflowPage {
    Q_OBJECT

public:
    MediaComparePage(const QString& leftPath,
                       const QString& rightPath,
                       QWidget* parent = 0,
                       const workflowux::AppMenus& menus = {});
    ~MediaComparePage();
    void runCompare();
    bool canRecompare() const override;
    void recompare();
    bool busy() const;
    void cancelCompare();
    QString inputPath(bool rightSide) const;
    void setInputPath(bool rightSide, const QString& path);
    bool rejectBusyDrop() override;
    void setDropStatus(const QString& message) override;
    std::optional<bool> dropSide(const QPoint& globalPos) const;
    void dropFiles(const QStringList& paths, std::optional<bool> side);
    QJsonObject sessionState() const;
    bool restoreState(const QJsonObject& state, QString* error);
    QString workflowId() const override { return workflowid::id(workflowid::kMedia); }
    bool isBusy() const override { return busy(); }
    void requestCancel() override { cancelCompare(); }
    QJsonObject workflowSessionState() const override { return sessionState(); }
    bool restoreWorkflowSessionState(const QJsonObject& state, QString* error = nullptr) override
    {
        return restoreState(state, error);
    }
    void applyPreferences() override;
    bool triggerRecompare() override { recompare(); return true; }
    bool openWorkflowPair(const QString& leftPath,
                          const QString& rightPath,
                          bool autoStart = true) override
    {
        if (busy()) return false;
        setInputPath(false, leftPath);
        setInputPath(true, rightPath);
        if (autoStart) recompare();
        return true;
    }
    bool handleDropPaths(const QStringList& paths,
                         QWidget* target,
                         const QPointF& position,
                         std::optional<bool> forcedSide = std::nullopt) override
    {
        if (rejectBusyDrop()) return true;
        std::optional<bool> side = forcedSide;
        if (!side && target && position.x() >= 0 && position.y() >= 0) {
            side = dropSide(target->mapToGlobal(position.toPoint()));
        }
        dropFiles(paths, side);
        return true;
    }
    bool supportsPrint() const override { return true; }
    void printWorkflowPreview() override { printPreview(); }
    void promptWorkflowExportPdf() override { promptExportPdf(); }
    void bindHostSignals(QObject* receiver,
                         const std::function<void()>& onInputsChanged,
                         const std::function<void()>& onBusyChanged,
                         const std::function<void()>& onDirtyChanged) override
    {
        Q_UNUSED(onDirtyChanged);
        if (!receiver) return;
        if (onInputsChanged) connect(this, &MediaComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
        if (onBusyChanged) connect(this, &MediaComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
    }
    bool canPrint() const { return result_.ok; }
    void printPreview();
    void promptExportPdf();
    Q_INVOKABLE bool exportPdfReport(const QString& path, QString* error = nullptr) const;

signals:
    void busyChanged();
    void inputsChanged();
    void openFilesRequested(const QString& leftPath, const QString& rightPath);

private slots:
    void browseLeft();
    void browseRight();
    void startCompare();
    void swapSides();
    void exportReport();
    void updateProgress(int filesProcessed, int filesTotal, quint64 metadataBytesRead);
    void comparisonCompleted(const mediacompare::MediaCompareResult& result);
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
    QCheckBox* ignoreCaseCheck_ = nullptr;
    QCheckBox* ignoreTrimWsCheck_ = nullptr;
    QToolButton* advancedButton_ = nullptr;
    QToolButton* allButton_;
    QToolButton* differencesButton_;
    QToolButton* coverButton_;
    QToolButton* swapButton_;
    QAction* startAction_;
    QAction* cancelAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* exportAction_;
    QAction* differencesAction_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    SessionRulesDialog* rulesDialog_ = nullptr;
    EmptyStateOverlay* emptyOverlay_ = nullptr;
    MediaCoverPanel* coverPanel_;
    PairedResultView* pairedResults_;
    QTableView* table_;
    MediaResultModel* model_;
    comparetask::AsyncTaskHost* taskHost_;
    mediacompare::MediaCompareResult result_;
    std::unique_ptr<QTemporaryDir> coverTempDir_;
    int coverExportSeq_ = 0;
    bool restoring_;
};

#endif // MEDIACOMPAREPAGE_H
