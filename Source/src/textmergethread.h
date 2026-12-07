#ifndef TEXTMERGETHREAD_H
#define TEXTMERGETHREAD_H

#include "textmerger.h"
#include "taskframework.h"

#include <QThread>

class TextMergeThread : public QThread {
    Q_OBJECT

public:
    TextMergeThread(const QString& basePath,
                    const QString& leftPath,
                    const QString& rightPath,
                    const textmerge::TextMergeOptions& options,
                    QObject* parent = 0);
    ~TextMergeThread() override { requestCancel(); wait(); }

    void requestCancel();
    bool cancelRequested() const { return cancellation_.isCancelRequested(); }
    const textmerge::TextMergeResult& result() const { return result_; }

signals:
    void progressUpdated(quint64 totalInputBytes,
                         quint64 inputBytesRead,
                         quint64 conflictsFound);

protected:
    void run() override;

private:
    QString basePath_;
    QString leftPath_;
    QString rightPath_;
    textmerge::TextMergeOptions options_;
    comparetask::TaskCancellation cancellation_;
    textmerge::TextMergeResult result_;
};

#endif // TEXTMERGETHREAD_H
