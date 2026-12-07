#ifndef COMPARETHREAD_H
#define COMPARETHREAD_H

#include "filecomparer.h"
#include "taskframework.h"

#include <QMetaType>
#include <QThread>
#include <QString>
#include <QVector>

class CompareThread : public QThread {
    Q_OBJECT

public:
    CompareThread(const QString& pathA,
                  const QString& pathB,
                  const bincompare::CompareOptions& options,
                  QObject* parent = 0);
    ~CompareThread() override { requestCancel(); wait(); }

    void requestCancel();

signals:
    void progressUpdated(quint64 totalBytes,
                         quint64 bytesCompared,
                         quint64 differencesFound);
    void compareCompleted(quint64 totalBytes,
                          quint64 bytesCompared,
                          bool equal,
                          bool sizeDifferent,
                          bool maxDifferencesReached,
                          const QVector<bincompare::DifferenceRange>& differences);
    void compareCanceled(quint64 totalBytes,
                         quint64 bytesCompared,
                         const QVector<bincompare::DifferenceRange>& differences);
    void compareFailed(const QString& error,
                       quint64 totalBytes,
                       quint64 bytesCompared,
                       const QVector<bincompare::DifferenceRange>& differences);

protected:
    void run() override;

private:
    QString pathA_;
    QString pathB_;
    bincompare::CompareOptions options_;
    comparetask::TaskCancellation cancellation_;
};

Q_DECLARE_METATYPE(bincompare::DifferenceRange)
Q_DECLARE_METATYPE(QVector<bincompare::DifferenceRange>)

#endif // COMPARETHREAD_H
