#ifndef FILESEARCHTHREAD_H
#define FILESEARCHTHREAD_H

#include <QByteArray>
#include <QThread>
#include <QString>

#include <atomic>

class FileSearchThread : public QThread {
    Q_OBJECT

public:
    FileSearchThread(const QString& path,
                     const QByteArray& pattern,
                     const QByteArray& mask,
                     quint64 startOffset,
                     quint64 endOffset,
                     qint64 blockSize,
                     bool backwards,
                     QObject* parent = 0);
    ~FileSearchThread() override { requestCancel(); wait(); }

    void requestCancel();

signals:
    void progressUpdated(quint64 totalBytes, quint64 bytesScanned);
    void searchCompleted(bool found, quint64 offset, quint64 bytesScanned);
    void searchCanceled(quint64 bytesScanned);
    void searchFailed(const QString& error);

protected:
    void run() override;

private:
    QString path_;
    QByteArray pattern_;
    QByteArray mask_;
    quint64 startOffset_;
    quint64 endOffset_;
    qint64 blockSize_;
    bool backwards_;
    std::atomic_bool cancelRequested_;
};

#endif // FILESEARCHTHREAD_H
