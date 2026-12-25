#ifndef BFC_TEXTCOMPARER_INTERNAL_H
#define BFC_TEXTCOMPARER_INTERNAL_H

#include "textcomparer.h"
#include "textcodec.h"
#include "textlexer.h"

#include <QBuffer>
#include <QByteArray>
#include <QFile>
#include <QIODevice>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <deque>

namespace textcompare {
namespace detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct TextSegment {
    quint64 lineNumber = 0;
    quint64 offset = 0;
    QByteArray rawBody;
    QByteArray rawEol;
    QByteArray normalized;
    QString preview;
};

struct CompiledReplacement {
    QRegularExpression pattern;
    QString replacement;
};

struct AlignPair {
    int a;
    int b;
};

constexpr quint64 kMaxAlignBytes = 64ull * 1024ull * 1024ull;
constexpr int kMaxAlignSegments = 500000;

bool compileIgnorePatterns(const QStringList& patterns,
                           QVector<QRegularExpression>* compiled,
                           QString* error);
bool compileReplacementRules(const QStringList& rules,
                             QVector<CompiledReplacement>* compiled,
                             QString* error);
bool rawSegmentsDiffer(const TextSegment& a,
                       const TextSegment& b,
                       const TextCompareOptions& options);
bool isMinorOrphan(const TextSegment& seg,
                   const TextCompareOptions& options);
QString segmentPreviewText(const QByteArray& rawBody);
QByteArray normalizeSegmentLine(const QByteArray& rawBody,
                                const QByteArray& rawEol,
                                const TextCompareOptions& options,
                                const QVector<QRegularExpression>& ignoreRegexes,
                                const QVector<CompiledReplacement>& replacementRules,
                                textlexer::Language language,
                                textlexer::LexState* commentState);

class SegmentReader {
public:
    SegmentReader(const QString& path,
                  const QString& name,
                  const TextCompareOptions& options,
                  const QVector<QRegularExpression>& ignoreRegexes,
                  const QVector<CompiledReplacement>& replacementRules,
                  textlexer::Language language = textlexer::Language::Plain,
                  const QString& encodingOverride = QString());

    SegmentReader(const QByteArray& data,
                  const QString& name,
                  const TextCompareOptions& options,
                  const QVector<QRegularExpression>& ignoreRegexes,
                  const QVector<CompiledReplacement>& replacementRules,
                  textlexer::Language language = textlexer::Language::Plain,
                  const QString& encodingOverride = QString());

    bool open();
    bool read(TextSegment* segment);

    quint64 bytesRead() const { return bytesRead_; }
    bool failed() const { return failed_; }
    QString error() const { return error_; }

private:
    bool refillBuffer();

    QByteArray data_;
    QFile file_;
    QBuffer buffer_;
    QIODevice* device_;
    QString path_;
    QString name_;
    QString encodingOverride_;
    TextCompareOptions options_;
    QVector<QRegularExpression> ignoreRegexes_;
    QVector<CompiledReplacement> replacementRules_;
    textlexer::Language language_;
    textlexer::LexState commentState_;
    textcodec::Encoding encoding_;
    QByteArray readBuf_;
    int readBufPos_ = 0;
    qint64 logicalPos_ = 0;
    quint64 lineNumber_;
    quint64 bytesRead_;
    bool failed_;
    QString error_;
};

void fillBuffer(std::deque<TextSegment>* buffer,
                SegmentReader* reader,
                int targetSize);
bool findResync(const std::deque<TextSegment>& left,
                const std::deque<TextSegment>& right,
                int* leftIndex,
                int* rightIndex);

void histogramMatches(const QVector<TextSegment>& segsA,
                      int a0,
                      int a1,
                      const QVector<TextSegment>& segsB,
                      int b0,
                      int b1,
                      int maxSteps,
                      const CancelCallback& shouldCancel,
                      bool* canceled,
                      QVector<AlignPair>* out);
void myersMatches(const QVector<TextSegment>& segsA,
                  int a0,
                  int a1,
                  const QVector<TextSegment>& segsB,
                  int b0,
                  int b1,
                  int maxSteps,
                  const CancelCallback& shouldCancel,
                  bool* canceled,
                  QVector<AlignPair>* out);
void patienceMatches(const QVector<TextSegment>& segsA,
                     int a0,
                     int a1,
                     const QVector<TextSegment>& segsB,
                     int b0,
                     int b1,
                     int maxSteps,
                     const CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<AlignPair>* out);
QVector<AlignPair> closenessPairs(const QVector<TextSegment>& segsA,
                                  int ga0,
                                  int ga1,
                                  const QVector<TextSegment>& segsB,
                                  int gb0,
                                  int gb1);

using DifferenceEmitter = std::function<void(DifferenceKind kind,
                                             const TextSegment* segA,
                                             const TextSegment* segB,
                                             quint64 insertionLineA,
                                             quint64 insertionLineB,
                                             bool minor)>;

void compareSegmentRange(const QVector<TextSegment>& left,
                         int a0,
                         int a1,
                         const QVector<TextSegment>& right,
                         int b0,
                         int b1,
                         const QVector<bool>* isolatedA,
                         const QVector<bool>* isolatedB,
                         const TextCompareOptions& options,
                         const CancelCallback& shouldCancel,
                         const std::function<bool()>& shouldStopEarly,
                         bool* canceled,
                         const DifferenceEmitter& emitDiff);

void compareUnsortedSegments(const QVector<TextSegment>& left,
                             const QVector<TextSegment>& right,
                             const TextCompareOptions& options,
                             const CancelCallback& shouldCancel,
                             const std::function<bool()>& shouldStopEarly,
                             bool* canceled,
                             const DifferenceEmitter& emitDiff);

} // namespace detail
} // namespace textcompare

#endif // BFC_TEXTCOMPARER_INTERNAL_H
