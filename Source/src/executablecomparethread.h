#ifndef EXECUTABLECOMPARETHREAD_H
#define EXECUTABLECOMPARETHREAD_H

#include "executablecomparer.h"

#include <QThread>

#include <atomic>

class ExecutableCompareThread : public QThread {
    Q_OBJECT

public:
    ExecutableCompareThread(const QString& leftPath,
                            const QString& rightPath,
                            QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(int filesProcessed, int filesTotal);
    void comparisonCompleted(const executablecompare::ExecutableCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    std::atomic_bool cancelRequested_;
};

#endif // EXECUTABLECOMPARETHREAD_H
