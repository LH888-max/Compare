#ifndef TABLECOMPARETHREAD_H
#define TABLECOMPARETHREAD_H

#include "tablecomparer.h"

#include <QThread>

#include <atomic>

class TableCompareThread : public QThread {
    Q_OBJECT

public:
    TableCompareThread(const QString& leftPath,
                       const QString& rightPath,
                       const tablecompare::TableCompareOptions& options,
                       QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(quint64 sizeA,
                         quint64 sizeB,
                         quint64 bytesReadA,
                         quint64 bytesReadB,
                         quint64 differencesFound,
                         int phase);
    void comparisonCompleted(const tablecompare::TableCompareResult& result);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    tablecompare::TableCompareOptions options_;
    std::atomic_bool cancelRequested_;
};

#endif // TABLECOMPARETHREAD_H
