#ifndef TEXTCOMPARETASKRUNNER_H
#define TEXTCOMPARETASKRUNNER_H

#include "asynctaskhost.h"
#include "textcomparer.h"
#include "texteditfile.h"
#include "textsessioncodec.h"
#include "texttask.h"
#include "textwindowreader.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QVector>
#include <memory>

class DiffOverviewWidget;
class TextPreviewEdit;

class TextCompareTaskRunner : public QObject {
    Q_OBJECT

public:
    explicit TextCompareTaskRunner(QObject* parent = nullptr);
    ~TextCompareTaskRunner() override;

    bool isRunning() const;
    comparetask::TaskState taskState() const { return taskState_; }
    const texttask::TextTaskRequest& activeTaskRequest() const { return activeTaskRequest_; }
    quint64 taskGeneration() const { return taskGeneration_; }
    QString currentTaskId() const { return currentTaskId_; }
    QString currentTaskSessionId() const { return currentTaskSessionId_; }
    void setSessionId(const QString& sessionId) { taskSessionId_ = sessionId; }
    double elapsedSeconds() const;

    struct PreparedPreview {
        bool valid = false;
        bool readOnlyFallback = false;
        bool hasAligned = false;
        textedit::TextDocumentSnapshot leftSnap;
        textedit::TextDocumentSnapshot rightSnap;
        textcompare::StructuredFormat activeFormat = textcompare::StructuredFormat::None;
        QString normalizedLeft;
        QString normalizedRight;
        QString displayLeft;
        QString displayRight;
        AlignedTextPreview aligned;
        QVector<int> diffBlockA;
        QVector<int> diffBlockB;
    };

    void startCompare(const QString& leftPath,
                      const QString& rightPath,
                      const textcompare::TextCompareOptions& options,
                      const QString& leftEncodingOverride = QString(),
                      const QString& rightEncodingOverride = QString());
    bool takePreparedPreview(PreparedPreview* out);
    void requestCancel();
    void cancelAndWait();
    void handleTaskState(const QString& taskId,
                         const QString& sessionId,
                         quint64 generation,
                         comparetask::TaskState state);
    void handleTaskProgress(const QString& taskId,
                            const QString& sessionId,
                            quint64 generation,
                            const textcompare::TextProgress& progress);
    void handleTaskResult(const texttask::TextTaskResult& result);

    void cancelLargeFileWindow();
    void requestLargeFileWindow(const QString& leftPath,
                                const QString& rightPath,
                                const QString& leftEnc,
                                const QString& rightEnc,
                                quint64 offsetA,
                                quint64 offsetB,
                                quint64 lineHintA,
                                quint64 lineHintB,
                                int highlightRow);

    int largeWindowTargetBlockA() const { return largeWindowTargetBlockA_; }
    int largeWindowTargetBlockB() const { return largeWindowTargetBlockB_; }
    void setLargeWindowTargetBlocks(int blockA, int blockB);
    QString applyLargeWindowSlices(const textwindow::TextWindowSlice& leftSlice,
                                   const textwindow::TextWindowSlice& rightSlice,
                                   int highlightRow,
                                   TextPreviewEdit* leftPreview,
                                   TextPreviewEdit* rightPreview,
                                   DiffOverviewWidget* overview);

signals:
    void taskStateChanged(const QString& taskId,
                          const QString& sessionId,
                          quint64 generation,
                          comparetask::TaskState state);
    void progressUpdated(const textcompare::TextProgress& progress);
    void comparisonCompleted(bool equal,
                             bool maxDifferencesReached,
                             quint64 differencesFound,
                             const QVector<textcompare::TextDifference>& differences,
                             const QString& notice);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);
    void taskFinished();
    void largeWindowLoaded(const textwindow::TextWindowSlice& leftSlice,
                           const textwindow::TextWindowSlice& rightSlice,
                           int highlightRow);

private:
    struct PendingLargeWindow {
        QString leftPath;
        QString rightPath;
        QString leftEnc;
        QString rightEnc;
        quint64 offsetA = 0;
        quint64 offsetB = 0;
        quint64 lineHintA = 0;
        quint64 lineHintB = 0;
        int highlightRow = -1;
    };

    void updateTaskState(comparetask::TaskState state);
    void launchLargeFileWindowWorker(quint64 gen, const PendingLargeWindow& req);

    comparetask::AsyncTaskHost* compareTaskHost_ = nullptr;
    comparetask::AsyncTaskHost* largeWindowHost_ = nullptr;
    texttask::TextTaskRequest activeTaskRequest_;
    QString taskSessionId_;
    QString currentTaskSessionId_;
    QString currentTaskId_;
    comparetask::TaskState taskState_ = comparetask::TaskState::Created;
    bool taskResultHandled_ = false;
    quint64 taskGeneration_ = 0;
    QElapsedTimer compareTimer_;

    quint64 largeWindowGen_ = 0;
    bool hasPendingLargeWindow_ = false;
    PendingLargeWindow pendingLargeWindow_;
    int largeWindowTargetBlockA_ = -1;
    int largeWindowTargetBlockB_ = -1;
    std::shared_ptr<PreparedPreview> lastPreparedPreview_;
};

#endif // TEXTCOMPARETASKRUNNER_H
