#ifndef BFC_TEXTMERGER_INTERNAL_H
#define BFC_TEXTMERGER_INTERNAL_H

#include "textmerger.h"
#include "textlexer.h"

#include <QByteArray>
#include <QDateTime>
#include <QPair>
#include <QString>
#include <QVector>

namespace textmerge {
namespace detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct FileSnapshot {
    qint64 size = 0;
    QDateTime modified;
};

struct Change {
    int baseStart = 0;
    int baseEnd = 0;
    int sideStart = 0;
    int sideEnd = 0;
    QVector<QByteArray> replacement;
};

struct OutputTracker {
    QByteArray* output = nullptr;
    QVector<TextMergeSection>* sections = nullptr;
    QByteArray lineEnding;
    quint64 maxOutputBytes = 0;
    quint64 currentLine = 1;

    bool ensureBreak(bool incomingNonEmpty, QString* error);
    void recordSection(SectionSource source,
                       int baseStart0, int baseCount,
                       int leftStart0, int leftCount,
                       int rightStart0, int rightCount,
                       quint64 offsetBefore,
                       int conflictIdx,
                       const QByteArray& baseTxt,
                       const QByteArray& leftTxt,
                       const QByteArray& rightTxt,
                       const QString& resolutionNote = QString());
};

QVector<QByteArray> splitLines(const QByteArray& data);
QByteArray normalizeLineEnding(const QByteArray& line, const QByteArray& targetEol);
QByteArray normalizeTextLineEndings(const QByteArray& text, const QByteArray& targetEol);
QByteArray joinLines(const QVector<QByteArray>& lines, int start, int end);
bool appendBytes(QByteArray* output,
                 const QByteArray& value,
                 quint64 maxOutputBytes,
                 QString* error);
bool appendLines(QByteArray* output,
                 const QVector<QByteArray>& lines,
                 int start,
                 int end,
                 quint64 maxOutputBytes,
                 QString* error,
                 const QByteArray& lineEnding = QByteArray());
bool prepareAnchors(const QVector<MergeAnchor>& allAnchors,
                    bool filterBySide,
                    bool rightSide,
                    int baseCount,
                    int sideCount,
                    QVector<QPair<int, int> >* outAnchors,
                    QString* error);
QVector<Change> buildChanges(const QVector<QByteArray>& baseLines,
                             const QVector<QByteArray>& sideLines,
                             const QVector<QPair<int, int> >& anchors,
                             const TextMergeOptions& options,
                             textlexer::Language language,
                             const CancelCallback& shouldCancel,
                             bool* canceled);
QByteArray lineEndingFor(const QVector<QByteArray>& base,
                         const QVector<QByteArray>& left,
                         const QVector<QByteArray>& right);
QByteArray changeOutput(const QVector<QByteArray>& base,
                        int start,
                        int end,
                        const QVector<Change>& changes,
                        int first,
                        int last);
bool equivalent(const QByteArray& left,
                const QByteArray& right,
                const TextMergeOptions& options,
                textlexer::Language language);
bool validateMergeRules(const TextMergeOptions& options, QString* error);
QByteArray normalizeMergeLine(const QByteArray& data,
                              const TextMergeOptions& options,
                              textlexer::Language language,
                              textlexer::LexState* commentState = nullptr);
bool appendConflictSection(QByteArray* output,
                           const QByteArray& marker,
                           const QByteArray& content,
                           const QByteArray& lineEnding,
                           quint64 maxOutputBytes,
                           QString* error);
bool sameSnapshot(const QString& path, const FileSnapshot& snapshot);

} // namespace detail
} // namespace textmerge

#endif // BFC_TEXTMERGER_INTERNAL_H
