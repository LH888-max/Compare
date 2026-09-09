#ifndef TEXTMERGER_H
#define TEXTMERGER_H

#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace textmerge {

struct TextMergeOptions {
    TextMergeOptions();

    bool ignoreWhitespace;
    bool ignoreCase;
    int lookaheadLines;
    quint64 maxInputBytes;
    quint64 maxOutputBytes;
    quint64 maxLines;
    QString leftLabel;
    QString baseLabel;
    QString rightLabel;
};

struct TextMergeConflict {
    TextMergeConflict();

    quint64 baseStartLine;
    quint64 baseEndLine;
    quint64 outputOffset;
    quint64 outputLength;
    QByteArray baseText;
    QByteArray leftText;
    QByteArray rightText;
};

struct TextMergeProgress {
    TextMergeProgress();

    quint64 totalInputBytes;
    quint64 inputBytesRead;
    quint64 conflictsFound;
};

struct TextMergeResult {
    TextMergeResult();

    bool ok;
    bool canceled;
    bool clean;
    QString error;
    QByteArray mergedText;
    QVector<TextMergeConflict> conflicts;
    TextMergeProgress progress;
};

typedef std::function<bool()> CancelCallback;
typedef std::function<void(const TextMergeProgress&)> ProgressCallback;

TextMergeResult mergeTextFiles(const QString& basePath,
                               const QString& leftPath,
                               const QString& rightPath,
                               const TextMergeOptions& options = TextMergeOptions(),
                               CancelCallback shouldCancel = CancelCallback(),
                               ProgressCallback onProgress = ProgressCallback());

bool saveMergedText(const QString& path,
                    const QByteArray& mergedText,
                    QString* error = 0);

} // namespace textmerge

Q_DECLARE_METATYPE(QVector<textmerge::TextMergeConflict>)

#endif // TEXTMERGER_H
