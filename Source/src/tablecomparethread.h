#ifndef TABLECOMPARETHREAD_H
#define TABLECOMPARETHREAD_H

#include "tablecomparer.h"
#include "taskframework.h"

#include <QThread>

class TableCompareThread : public QThread {
    Q_OBJECT

public:
    TableCompareThread(const QString& leftPath,
                       const QString& rightPath,
                       const tablecompare::TableCompareOptions& options,
                       QObject* parent = 0);
    ~TableCompareThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const tablecompare::TableCompareResult& result() const { return result_; }

signals:
    void progressUpdated(const tablecompare::TableProgress& progress);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    tablecompare::TableCompareOptions options_;
    comparetask::TaskCancellation cancellation_;
    tablecompare::TableCompareResult result_;
};

#endif // TABLECOMPARETHREAD_H
