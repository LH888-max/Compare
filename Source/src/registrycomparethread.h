#ifndef REGISTRYCOMPARETHREAD_H
#define REGISTRYCOMPARETHREAD_H

#include "registrycomparer.h"

#include <QThread>

#include <atomic>

class RegistryCompareThread : public QThread {
    Q_OBJECT

public:
    RegistryCompareThread(const QString& leftPath,
                          const QString& rightPath,
                          const registrycompare::RegistryCompareOptions& options,
                          QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(int phase, quint64 bytesReadA, quint64 bytesReadB,
                         quint64 sizeA, quint64 sizeB, quint64 entries,
                         quint64 differences);
    void comparisonCompleted(const registrycompare::RegistryCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    registrycompare::RegistryCompareOptions options_;
    std::atomic_bool cancelRequested_;
};

#endif // REGISTRYCOMPARETHREAD_H
