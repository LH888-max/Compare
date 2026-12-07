#ifndef EXECUTABLECOMPARETHREAD_H
#define EXECUTABLECOMPARETHREAD_H

#include "executablecomparer.h"
#include "taskframework.h"

#include <QThread>

class ExecutableCompareThread : public QThread {
    Q_OBJECT

public:
    ExecutableCompareThread(const QString& leftPath,
                            const QString& rightPath,
                            QObject* parent = 0);
    ~ExecutableCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const executablecompare::ExecutableCompareResult& result() const { return result_; }

signals:
    void progressUpdated(int filesProcessed, int filesTotal);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    comparetask::TaskCancellation cancellation_;
    executablecompare::ExecutableCompareResult result_;
};

#endif // EXECUTABLECOMPARETHREAD_H
