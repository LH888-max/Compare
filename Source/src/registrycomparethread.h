#ifndef REGISTRYCOMPARETHREAD_H
#define REGISTRYCOMPARETHREAD_H

#include "registrycomparer.h"
#include "taskframework.h"

#include <QThread>

class RegistryCompareThread : public QThread {
    Q_OBJECT

public:
    RegistryCompareThread(const QString& leftPath,
                          const QString& rightPath,
                          const registrycompare::RegistryCompareOptions& options,
                          QObject* parent = 0);
    ~RegistryCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const registrycompare::RegistryCompareResult& result() const { return result_; }

signals:
    void progressUpdated(int phase, quint64 bytesReadA, quint64 bytesReadB,
                         quint64 sizeA, quint64 sizeB, quint64 entries,
                         quint64 differences);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    registrycompare::RegistryCompareOptions options_;
    comparetask::TaskCancellation cancellation_;
    registrycompare::RegistryCompareResult result_;
};

#endif // REGISTRYCOMPARETHREAD_H
