#ifndef BFC_FOLDERACTIONEXECUTOR_H
#define BFC_FOLDERACTIONEXECUTOR_H

#include "foldercomparer.h"
#include "foldercopy.h"
#include "folderoperation.h"

#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <functional>
#include <memory>

class FolderTreeController;
class PairedResultView;
class QLabel;
class QMutex;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTemporaryDir;
class QWaitCondition;
class QWidget;

namespace comparetask {
class AsyncTaskHost;
}

struct FolderActionContext {
    QWidget* hostWidget = nullptr;
    PairedResultView* pairedResults = nullptr;
    QProgressBar* progressBar = nullptr;
    QLabel* statusLabel = nullptr;
    QPlainTextEdit* logView = nullptr;
    QPushButton* pauseButton = nullptr;
    QPushButton* retryButton = nullptr;
    QPushButton* resumeButton = nullptr;
    QPushButton* discardButton = nullptr;
    FolderTreeController* tree = nullptr;
    std::function<bool()> isBusy;
    std::function<void(bool)> setRunning;
    std::function<void()> requestCompare;
    std::function<void(const QStringList&, const QStringList&)> requestRefreshPaths;
    std::function<void()> invalidateScanCache;
    std::function<QPair<QString, QString>()> getRoots;
    std::function<bool()> alignmentOverridesEmpty;
};

class FolderActionExecutor : public QObject {
    Q_OBJECT

public:
    explicit FolderActionExecutor(QObject* parent = nullptr);
    ~FolderActionExecutor() override;

    void attachContext(const FolderActionContext& ctx);

    bool isRunning() const;
    void requestCancel();
    void cancelAndWait();

    void startCopy(bool toRight);
    void startCopyOperations(const QVector<foldercopy::CopyOperation>& operations,
                             const QString& confirmationText,
                             bool askConfirmation = true);
    void startTransferToExternalFolder(bool moveAction, bool rightSide);
    bool transferSelectedToExternalFolder(const QString& destFolder,
                                          bool moveAction,
                                          bool rightSide,
                                          bool keepStructure,
                                          bool askConfirmation,
                                          QString* error = nullptr);
    void startSelectedOperations(folderoperation::OperationType type, bool onRight);
    void startOperationPlan(folderoperation::Plan plan,
                            const QString& confirmationText,
                            bool askConfirmation,
                            bool prepareNewPlan,
                            bool persistSyncState = false);

    void renameSelected(bool onRight);
    bool beginInlineRename(int row, bool onRight);
    void commitInlineRename(int entryIndex, bool onRight, const QString& newName);
    void touchSelected();

    void togglePause();
    void resumeOperations();
    void retryOperations();
    void discardOperationRecovery();
    void updateRecoveryButtons();
    void setErrorResolver(folderoperation::ErrorCallback resolver);

    bool copyRel(const QString& relPath, bool toRight, QString* error = nullptr);
    QString resolveVirtualPath(const QString& rawPath,
                               bool* isSnapshotOut,
                               QString* error);

    QString takePendingPostRefreshStatus();
    void clearPendingSyncState();
    void handlePostCompareSyncState(const QVector<foldercompare::FolderEntry>& entries,
                                    const QString& leftRoot,
                                    const QString& rightRoot);

private:
    struct OperationPauseGate;
    struct OperationErrorGate;

    void operationPauseChanged(bool paused);
    void promptOperationError(const std::shared_ptr<OperationErrorGate>& gate,
                              const folderoperation::Operation& op,
                              const QString& error);
    void updateOperationProgress(quint64 operationsTotal,
                                 quint64 operationsCompleted,
                                 quint64 bytesTotal,
                                 quint64 bytesCompleted,
                                 const QString& currentPath,
                                 const QString& currentAction);
    void operationsCompleted(int skippedCount);
    void operationsCanceled();
    void operationsFailed(const QString& error);

    FolderActionContext ctx_;
    comparetask::AsyncTaskHost* operationTaskHost_ = nullptr;
    std::shared_ptr<OperationPauseGate> operationPause_;
    std::shared_ptr<OperationErrorGate> operationErrorGate_;
    folderoperation::ErrorCallback errorResolver_;
    std::unique_ptr<QTemporaryDir> virtualExtractDir_;
    QString pendingPostRefreshStatus_;
    QString pendingSyncLeftRoot_;
    QString pendingSyncRightRoot_;
    bool refreshAfterOperation_ = false;
    bool operationPaused_ = false;
    bool pendingSaveSyncState_ = false;
};

#endif // BFC_FOLDERACTIONEXECUTOR_H
