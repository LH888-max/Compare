#ifndef TEXTCOMPARETHREAD_H
#define TEXTCOMPARETHREAD_H

#include "textcomparer.h"
#include "taskframework.h"

#include <QThread>

#include <atomic>

class TextCompareThread : public QThread {
    Q_OBJECT

public:
    TextCompareThread(const QString& leftPath,
                      const QString& rightPath,
                      const textcompare::TextCompareOptions& options,
                      QObject* parent = 0);

    void requestCancel();

signals:
    void progressUpdated(quint64 sizeA,
                         quint64 sizeB,
                         quint64 bytesReadA,
                         quint64 bytesReadB,
                         quint64 differencesFound);
    void comparisonCompleted(bool equal,
                             bool maxDifferencesReached,
                             quint64 differencesFound,
                             const QVector<textcompare::TextDifference>& differences);
    void comparisonCanceled();
    void comparisonFailed(const QString& error);

protected:
    void run() override;

private:
    QString leftPath_;
    QString rightPath_;
    textcompare::TextCompareOptions options_;
    std::atomic_bool cancelRequested_;
};

#endif // TEXTCOMPARETHREAD_H
