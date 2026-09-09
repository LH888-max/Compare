#ifndef TEXTMERGETHREAD_H
#define TEXTMERGETHREAD_H

#include "textmerger.h"

#include <QThread>

#include <atomic>

class TextMergeThread : public QThread {
    Q_OBJECT

public:
    TextMergeThread(const QString& basePath,
                    const QString& leftPath,
                    const QString& rightPath,
                    const textmerge::TextMergeOptions& options,
                    QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(quint64 totalInputBytes,
                         quint64 inputBytesRead,
                         quint64 conflictsFound);
    void mergeCompleted(bool clean,
                        const QByteArray& mergedText,
                        const QVector<textmerge::TextMergeConflict>& conflicts);
    void mergeCanceled();
    void mergeFailed(const QString& error);

protected:
    void run() override;

private:
    QString basePath_;
    QString leftPath_;
    QString rightPath_;
    textmerge::TextMergeOptions options_;
    std::atomic_bool cancelRequested_;
};

#endif // TEXTMERGETHREAD_H
