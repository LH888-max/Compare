#ifndef TEXTCOMPARETHREAD_H
#define TEXTCOMPARETHREAD_H

#include "textcomparer.h"
#include "taskframework.h"
#include "texttask.h"

#include <QThread>

class TextCompareThread : public QThread {
    Q_OBJECT

public:
    explicit TextCompareThread(const texttask::TextTaskRequest& request,
                      QObject* parent = 0);
    ~TextCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    const texttask::TextTaskRequest& request() const { return request_; }

signals:
    void taskStateChanged(const QString& taskId,
                          const QString& sessionId,
                          quint64 generation,
                          comparetask::TaskState state);
    void progressUpdated(const QString& taskId,
                         const QString& sessionId,
                         quint64 generation,
                         const textcompare::TextProgress& progress);
    void resultReady(const texttask::TextTaskResult& result);

protected:
    void run() override;

private:
    void emitTaskState(comparetask::TaskState state);

    texttask::TextTaskRequest request_;
    comparetask::TaskCancellation cancellation_;
};

#endif // TEXTCOMPARETHREAD_H
