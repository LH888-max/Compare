#ifndef FILESEARCHER_H
#define FILESEARCHER_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>

#include <functional>

namespace binsearch {

struct SearchResult {
    SearchResult();

    bool ok;
    bool canceled;
    bool found;
    QString error;
    quint64 offset;
    quint64 totalBytes;
    quint64 bytesScanned;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(quint64 totalBytes, quint64 bytesScanned)> ProgressCallback;

SearchResult searchFile(const QString& path,
                        const QByteArray& pattern,
                        quint64 startOffset,
                        quint64 endOffset,
                        qint64 blockSize,
                        CancelCallback shouldCancel = CancelCallback(),
                        ProgressCallback onProgress = ProgressCallback());

SearchResult searchFileMasked(const QString& path,
                              const QByteArray& pattern,
                              const QByteArray& mask,
                              quint64 startOffset,
                              quint64 endOffset,
                              qint64 blockSize,
                              CancelCallback shouldCancel = CancelCallback(),
                              ProgressCallback onProgress = ProgressCallback());

SearchResult searchFileBackward(const QString& path,
                                const QByteArray& pattern,
                                quint64 startOffset,
                                quint64 endOffset,
                                qint64 blockSize,
                                CancelCallback shouldCancel = CancelCallback(),
                                ProgressCallback onProgress = ProgressCallback());

SearchResult searchFileBackwardMasked(const QString& path,
                                      const QByteArray& pattern,
                                      const QByteArray& mask,
                                      quint64 startOffset,
                                      quint64 endOffset,
                                      qint64 blockSize,
                                      CancelCallback shouldCancel = CancelCallback(),
                                      ProgressCallback onProgress = ProgressCallback());

} // namespace binsearch

#endif // FILESEARCHER_H
