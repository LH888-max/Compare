#ifndef FILEREPLACETHREAD_H
#define FILEREPLACETHREAD_H

#include <QByteArray>
#include <QString>
#include <QThread>

#include <atomic>

class FileReplaceThread : public QThread {
    Q_OBJECT

public:
    FileReplaceThread(const QString& path,
                      const QByteArray& pattern,
                      const QByteArray& mask,
                      const QByteArray& replacement,
                      quint64 startOffset,
                      quint64 endOffset,
                      qint64 blockSize,
                      QObject* parent = 0);
    ~FileReplaceThread() override { requestCancel(); wait(); }

    void requestCancel();

signals:
    void progressUpdated(quint64 totalBytes, quint64 bytesProcessed,
                         quint64 replacements);
    void replacementCompleted(quint64 replacements);
    void replacementCanceled(quint64 replacements, quint64 bytesProcessed);
    void replacementFailed(const QString& error);

protected:
    void run() override;

private:
    QString path_;
    QByteArray pattern_;
    QByteArray mask_;
    QByteArray replacement_;
    quint64 startOffset_;
    quint64 endOffset_;
    qint64 blockSize_;
    std::atomic_bool cancelRequested_;
};

#endif // FILEREPLACETHREAD_H
