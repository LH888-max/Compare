#ifndef MEDIACOMPARER_H
#define MEDIACOMPARER_H

#include <QMap>
#include <QMetaType>
#include <QString>
#include <QVector>

#include <functional>

namespace mediacompare {

struct MediaMetadata {
    MediaMetadata();

    QString path;
    QString format;
    qint64 fileSize;
    qint64 metadataBytesRead;
    QMap<QString, QString> fields;
};

struct MediaDifference {
    QString field;
    QString leftValue;
    QString rightValue;
};

struct MediaProgress {
    MediaProgress();

    int filesProcessed;
    int filesTotal;
    quint64 metadataBytesRead;
};

struct MediaCompareResult {
    MediaCompareResult();

    bool ok;
    bool canceled;
    bool equal;
    QString error;
    MediaMetadata left;
    MediaMetadata right;
    QVector<MediaDifference> differences;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const MediaProgress&)> ProgressCallback;

MediaCompareResult compareMediaTags(
    const QString& leftPath,
    const QString& rightPath,
    CancelCallback shouldCancel = CancelCallback(),
    ProgressCallback onProgress = ProgressCallback());

} // namespace mediacompare

Q_DECLARE_METATYPE(mediacompare::MediaCompareResult)

#endif // MEDIACOMPARER_H
