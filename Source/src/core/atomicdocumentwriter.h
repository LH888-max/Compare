#ifndef ATOMICDOCUMENTWRITER_H
#define ATOMICDOCUMENTWRITER_H

#include "textcodec.h"

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QtGlobal>
#include <functional>

class QIODevice;

namespace atomicwriter {

struct FileSnapshot {
    QString path;
    QByteArray sha256;
    qint64 size = -1;
    QDateTime modified;
    textcodec::Encoding encoding = textcodec::Encoding::Utf8;
    bool hasBom = false;
    QByteArray lineEnding = QByteArrayLiteral("\n");
    bool valid = false;
};

bool readBoundedFile(const QString& path,
                     qint64 maxBytes,
                     QByteArray* dataOut,
                     QString* error = nullptr);

bool captureSnapshot(const QString& path,
                     FileSnapshot* out,
                     QString* error = nullptr,
                     quint64 maxHashBytes = 64ull * 1024ull * 1024ull);

bool verifySnapshotUnchanged(const FileSnapshot& snapshot,
                             QString* error = nullptr);

bool writeBytes(const QString& path,
                const QByteArray& bytes,
                QString* error = nullptr);

bool writeBytes(const QString& path,
                const QByteArray& bytes,
                const FileSnapshot* expectedSnapshot,
                FileSnapshot* updatedSnapshot = nullptr,
                QString* error = nullptr);

using StreamWriter = std::function<bool(QIODevice& output, QString* writerError)>;

bool writeStream(const QString& path,
                 const StreamWriter& writer,
                 const FileSnapshot* expectedSnapshot = nullptr,
                 QString* error = nullptr);

bool writeTextWithEncoding(const QString& path,
                           const QString& text,
                           textcodec::Encoding encoding,
                           bool hasBom,
                           const QByteArray& lineEnding,
                           QString* error = nullptr);

bool writeTextDocument(const QString& path,
                       const QString& text,
                       const FileSnapshot* expectedSnapshot = nullptr,
                       FileSnapshot* updatedSnapshot = nullptr,
                       QString* error = nullptr);

} // namespace atomicwriter

#endif // ATOMICDOCUMENTWRITER_H
