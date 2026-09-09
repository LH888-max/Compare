#ifndef FILEREPLACER_H
#define FILEREPLACER_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>

#include <functional>

namespace binreplace {

struct ReplaceResult {
    ReplaceResult();

    bool ok;
    bool canceled;
    QString error;
    quint64 fileSize;
    quint64 bytesProcessed;
    quint64 replacements;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(quint64 totalBytes, quint64 bytesProcessed,
                           quint64 replacements)> ProgressCallback;

ReplaceResult replaceAllInFile(const QString& path,
                               const QByteArray& pattern,
                               const QByteArray& replacement,
                               quint64 startOffset,
                               quint64 endOffset,
                               qint64 blockSize,
                               CancelCallback shouldCancel = CancelCallback(),
                               ProgressCallback onProgress = ProgressCallback());

ReplaceResult replaceAllInFileMasked(const QString& path,
                                     const QByteArray& pattern,
                                     const QByteArray& mask,
                                     const QByteArray& replacement,
                                     quint64 startOffset,
                                     quint64 endOffset,
                                     qint64 blockSize,
                                     CancelCallback shouldCancel = CancelCallback(),
                                     ProgressCallback onProgress = ProgressCallback());

} // namespace binreplace

#endif // FILEREPLACER_H
