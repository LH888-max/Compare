#include "textmerger.h"
#include "textmerger_resolve.h"
#include "linediff.h"
#include "textcodec.h"
#include "textlexer.h"

#include <QByteArray>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <limits>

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

namespace {

QByteArray stripLineEnding(const QByteArray& data)
{
    int length = data.size();
    while (length > 0 && (data.at(length - 1) == '\n' || data.at(length - 1) == '\r')) {
        --length;
    }
    return data.left(length);
}

QByteArray normalize(const QByteArray& data,
                     const TextMergeOptions& options,
                     textlexer::Language language,
                     textlexer::LexState* commentState)
{
    const QByteArray withoutEnding = stripLineEnding(data);
    if (!options.ignoreWhitespace && !options.ignoreCase && !options.ignoreComments) {
        return withoutEnding;
    }
    QString value = QString::fromUtf8(withoutEnding);
    if (options.ignoreComments) {
        value = textlexer::stripComments(language, value, commentState);
    }
    if (options.ignoreWhitespace) {
        value = value.simplified();
    }
    if (options.ignoreCase) {
        value = value.toCaseFolded();
    }
    return value.toUtf8();
}

QVector<QByteArray> normalizedLines(const QVector<QByteArray>& lines,
                                    const TextMergeOptions& options,
                                    textlexer::Language language)
{
    QVector<QByteArray> values;
    values.reserve(lines.size());
    textlexer::LexState commentState = textlexer::LexState::Normal;
    for (int i = 0; i < lines.size(); ++i) {
        values.append(normalize(lines.at(i), options, language, &commentState));
    }
    return values;
}

void buildChangesSlice(const QVector<QByteArray>& baseNormalized,
                       int baseFrom,
                       int baseTo,
                       const QVector<QByteArray>& sideLines,
                       const QVector<QByteArray>& sideNormalized,
                       int sideFrom,
                       int sideTo,
                       const CancelCallback& shouldCancel,
                       bool* canceled,
                       QVector<Change>* changes)
{
    if (*canceled) return;
    if (baseFrom >= baseTo && sideFrom >= sideTo) return;
    const int n = baseTo - baseFrom;
    const int m = sideTo - sideFrom;
    const int maxSteps = qMax(4096, qMin(65536, (n + m + 1) / 2));

    QVector<linediff::MatchPair> matches;
    linediff::patienceMatches(baseNormalized, baseFrom, baseTo,
                              sideNormalized, sideFrom, sideTo,
                              maxSteps, shouldCancel, canceled, &matches);
    if (*canceled) return;

    int curB = baseFrom;
    int curS = sideFrom;
    const auto emitGap = [&](int nextB, int nextS) {
        if (curB >= nextB && curS >= nextS) return;
        Change change;
        change.baseStart = curB;
        change.baseEnd = nextB;
        change.sideStart = curS;
        change.sideEnd = nextS;
        change.replacement.reserve(nextS - curS);
        for (int s = curS; s < nextS; ++s) {
            change.replacement.append(sideLines.at(s));
        }
        if (!changes->isEmpty() && changes->last().baseEnd == change.baseStart
            && changes->last().sideEnd == change.sideStart) {
            changes->last().baseEnd = change.baseEnd;
            changes->last().sideEnd = change.sideEnd;
            changes->last().replacement += change.replacement;
        } else {
            changes->append(change);
        }
    };

    for (const linediff::MatchPair& pair : matches) {
        emitGap(pair.a, pair.b);
        curB = pair.a + 1;
        curS = pair.b + 1;
    }
    emitGap(baseTo, sideTo);
}

} // namespace

QVector<QByteArray> splitLines(const QByteArray& data)
{
    QVector<QByteArray> lines;
    int start = 0;
    for (int i = 0; i < data.size(); ++i) {
        if (data.at(i) == '\n') {
            lines.append(data.mid(start, i - start + 1));
            start = i + 1;
        } else if (data.at(i) == '\r') {
            if (i + 1 < data.size() && data.at(i + 1) == '\n') {
                ++i;
            }
            lines.append(data.mid(start, i - start + 1));
            start = i + 1;
        }
    }
    if (start < data.size()) {
        lines.append(data.mid(start));
    }
    return lines;
}

QByteArray normalizeLineEnding(const QByteArray& line, const QByteArray& targetEol)
{
    if (targetEol.isEmpty() || line.isEmpty()) return line;
    if (line.endsWith("\r\n")) {
        return targetEol == "\r\n" ? line : (line.left(line.size() - 2) + targetEol);
    }
    if (line.endsWith('\n') || line.endsWith('\r')) {
        return (targetEol.size() == 1 && line.endsWith(targetEol.at(0)))
            ? line
            : (line.left(line.size() - 1) + targetEol);
    }
    // Preserve absence of trailing EOL on EOF lines.
    return line;
}

QByteArray normalizeTextLineEndings(const QByteArray& text, const QByteArray& targetEol)
{
    if (targetEol.isEmpty() || text.isEmpty()) return text;
    const QVector<QByteArray> lines = splitLines(text);
    QByteArray out;
    out.reserve(text.size() + lines.size());
    for (const QByteArray& line : lines) {
        out.append(normalizeLineEnding(line, targetEol));
    }
    return out;
}

QByteArray joinLines(const QVector<QByteArray>& lines, int start, int end)
{
    QByteArray out;
    int bytes = 0;
    for (int i = start; i < end; ++i) bytes += lines.at(i).size();
    out.reserve(bytes);
    for (int i = start; i < end; ++i) out.append(lines.at(i));
    return out;
}

bool appendBytes(QByteArray* output,
                 const QByteArray& value,
                 quint64 maxOutputBytes,
                 QString* error)
{
    if (static_cast<quint64>(output->size()) + static_cast<quint64>(value.size())
        > maxOutputBytes
        || static_cast<quint64>(output->size()) + static_cast<quint64>(value.size())
            > static_cast<quint64>((std::numeric_limits<int>::max)())) {
        *error = text("合并结果超过配置的内存上限。");
        return false;
    }
    output->append(value);
    return true;
}

bool appendLines(QByteArray* output,
                 const QVector<QByteArray>& lines,
                 int start,
                 int end,
                 quint64 maxOutputBytes,
                 QString* error,
                 const QByteArray& lineEnding = QByteArray())
{
    for (int i = start; i < end; ++i) {
        const QByteArray& raw = lines.at(i);
        const QByteArray line = lineEnding.isEmpty() ? raw : normalizeLineEnding(raw, lineEnding);
        if (!appendBytes(output, line, maxOutputBytes, error)) {
            return false;
        }
    }
    return true;
}

bool prepareAnchors(const QVector<MergeAnchor>& allAnchors,
                    bool filterBySide,
                    bool rightSide,
                    int baseCount,
                    int sideCount,
                    QVector<QPair<int, int> >* outAnchors,
                    QString* error)
{
    outAnchors->clear();
    for (const MergeAnchor& anchor : allAnchors) {
        if (filterBySide && anchor.rightSide != rightSide) continue;
        if (anchor.baseLine == 0 || anchor.baseLine > static_cast<quint64>(baseCount)
            || anchor.sideLine == 0 || anchor.sideLine > static_cast<quint64>(sideCount)) {
            if (error) {
                *error = text("合并手工对齐锚点行号超出文件范围，请检查后重试。");
            }
            return false;
        }
        outAnchors->append(qMakePair(static_cast<int>(anchor.baseLine - 1),
                                     static_cast<int>(anchor.sideLine - 1)));
    }
    std::sort(outAnchors->begin(), outAnchors->end(),
              [](const QPair<int, int>& a, const QPair<int, int>& b) {
                  return a.first != b.first ? a.first < b.first : a.second < b.second;
              });
    for (int i = 1; i < outAnchors->size(); ++i) {
        if (outAnchors->at(i).first <= outAnchors->at(i - 1).first
            || outAnchors->at(i).second <= outAnchors->at(i - 1).second) {
            if (error) {
                *error = text("合并手工对齐锚点存在重复或交叉冲突，请检查后重试。");
            }
            return false;
        }
    }
    return true;
}

QVector<Change> buildChanges(const QVector<QByteArray>& baseLines,
                             const QVector<QByteArray>& sideLines,
                             const QVector<QPair<int, int> >& anchors,
                             const TextMergeOptions& options,
                             textlexer::Language language,
                             const CancelCallback& shouldCancel,
                             bool* canceled)
{
    const QVector<QByteArray> baseNormalized = normalizedLines(baseLines, options, language);
    const QVector<QByteArray> sideNormalized = normalizedLines(sideLines, options, language);
    QVector<Change> changes;
    if (anchors.isEmpty()) {
        buildChangesSlice(baseNormalized, 0, baseLines.size(),
                          sideLines, sideNormalized, 0, sideLines.size(),
                          shouldCancel, canceled, &changes);
        return changes;
    }

    int curBase = 0;
    int curSide = 0;
    for (const QPair<int, int>& anchor : anchors) {
        buildChangesSlice(baseNormalized, curBase, anchor.first,
                          sideLines, sideNormalized, curSide, anchor.second,
                          shouldCancel, canceled, &changes);
        if (*canceled) return QVector<Change>();
        if (baseNormalized.at(anchor.first) != sideNormalized.at(anchor.second)) {
            Change pinned;
            pinned.baseStart = anchor.first;
            pinned.baseEnd = anchor.first + 1;
            pinned.sideStart = anchor.second;
            pinned.sideEnd = anchor.second + 1;
            pinned.replacement.append(sideLines.at(anchor.second));
            changes.append(pinned);
        }
        curBase = anchor.first + 1;
        curSide = anchor.second + 1;
    }
    buildChangesSlice(baseNormalized, curBase, baseLines.size(),
                      sideLines, sideNormalized, curSide, sideLines.size(),
                      shouldCancel, canceled, &changes);
    return changes;
}

QByteArray lineEndingFor(const QVector<QByteArray>& base,
                         const QVector<QByteArray>& left,
                         const QVector<QByteArray>& right)
{
    const QVector<QVector<QByteArray> > groups = QVector<QVector<QByteArray> >()
        << base << left << right;
    for (int group = 0; group < groups.size(); ++group) {
        for (int i = 0; i < groups.at(group).size(); ++i) {
            const QByteArray& line = groups.at(group).at(i);
            if (line.endsWith("\r\n")) return QByteArray("\r\n");
            if (line.endsWith('\n')) return QByteArray("\n");
            if (line.endsWith('\r')) return QByteArray("\r");
        }
    }
    return QByteArray("\n");
}

QByteArray changeOutput(const QVector<QByteArray>& base,
                        int start,
                        int end,
                        const QVector<Change>& changes,
                        int first,
                        int last)
{
    QByteArray output;
    int position = start;
    for (int i = first; i < last; ++i) {
        const Change& change = changes.at(i);
        for (; position < change.baseStart; ++position) output.append(base.at(position));
        for (int j = 0; j < change.replacement.size(); ++j) {
            output.append(change.replacement.at(j));
        }
        position = change.baseEnd;
    }
    for (; position < end; ++position) output.append(base.at(position));
    return output;
}

bool equivalent(const QByteArray& left,
                const QByteArray& right,
                const TextMergeOptions& options,
                textlexer::Language language)
{
    const QVector<QByteArray> leftLines = splitLines(left);
    const QVector<QByteArray> rightLines = splitLines(right);
    if (leftLines.size() != rightLines.size()) return false;
    textlexer::LexState stateA = textlexer::LexState::Normal;
    textlexer::LexState stateB = textlexer::LexState::Normal;
    for (int i = 0; i < leftLines.size(); ++i) {
        if (normalize(leftLines.at(i), options, language, &stateA)
            != normalize(rightLines.at(i), options, language, &stateB)) {
            return false;
        }
    }
    return true;
}

bool appendConflictSection(QByteArray* output,
                           const QByteArray& marker,
                           const QByteArray& content,
                           const QByteArray& lineEnding,
                           quint64 maxOutputBytes,
                           QString* error)
{
    if (!appendBytes(output, marker + lineEnding, maxOutputBytes, error)
        || !appendBytes(output, content, maxOutputBytes, error)) {
        return false;
    }
    if (!content.isEmpty() && !content.endsWith('\n') && !content.endsWith('\r')) {
        return appendBytes(output, lineEnding, maxOutputBytes, error);
    }
    return true;
}

bool sameSnapshot(const QString& path, const FileSnapshot& snapshot)
{
    QFileInfo info(path);
    return info.exists() && info.isFile() && info.size() == snapshot.size
        && info.lastModified() == snapshot.modified;
}

bool OutputTracker::ensureBreak(bool incomingNonEmpty, QString* error)
{
    if (incomingNonEmpty && !output->isEmpty()
        && !output->endsWith('\n') && !output->endsWith('\r')) {
        if (!appendBytes(output, lineEnding, maxOutputBytes, error)) {
            return false;
        }
        // Attach the separator break to the preceding non-empty section so
        // section byte spans remain a contiguous partition of output.
        for (int i = sections->size() - 1; i >= 0; --i) {
            if ((*sections)[i].outputLength > 0) {
                (*sections)[i].outputLength += static_cast<quint64>(lineEnding.size());
                break;
            }
        }
    }
    return true;
}

void OutputTracker::recordSection(SectionSource source,
                                  int baseStart0, int baseCount,
                                  int leftStart0, int leftCount,
                                  int rightStart0, int rightCount,
                                  quint64 offsetBefore,
                                  int conflictIdx,
                                  const QByteArray& baseTxt,
                                  const QByteArray& leftTxt,
                                  const QByteArray& rightTxt,
                                  const QString& resolutionNote)
{
    const quint64 len = static_cast<quint64>(output->size()) - offsetBefore;
    const quint64 outLines = len == 0
        ? 0ull
        : static_cast<quint64>(splitLines(output->mid(static_cast<int>(offsetBefore),
                                                      static_cast<int>(len))).size());
    TextMergeSection sec;
    sec.source = source;
    sec.baseStartLine = static_cast<quint64>(qMax(0, baseStart0)) + 1;
    sec.baseLineCount = static_cast<quint64>(qMax(0, baseCount));
    sec.leftStartLine = static_cast<quint64>(qMax(0, leftStart0)) + 1;
    sec.leftLineCount = static_cast<quint64>(qMax(0, leftCount));
    sec.rightStartLine = static_cast<quint64>(qMax(0, rightStart0)) + 1;
    sec.rightLineCount = static_cast<quint64>(qMax(0, rightCount));
    sec.outputStartLine = currentLine;
    sec.outputLineCount = outLines;
    sec.outputOffset = offsetBefore;
    sec.outputLength = len;
    sec.conflictIndex = conflictIdx;
    sec.resolutionNote = resolutionNote;
    if (source != SectionSource::Common) {
        sec.baseText = baseTxt;
        sec.leftText = leftTxt;
        sec.rightText = rightTxt;
        if (source == SectionSource::AutoMerged) {
            sec.mergedText = output->mid(static_cast<int>(offsetBefore), static_cast<int>(len));
        }
    }
    sections->append(sec);
    currentLine += outLines;
}

} // namespace detail

using namespace detail;

TextMergeOptions::TextMergeOptions()
    : ignoreWhitespace(false),
      ignoreCase(false),
      ignoreComments(false),
      refineConflictHunks(true),
      enableIntraLineMerge(true),
      preferSubstantiveOverWhitespace(false),
      lookaheadLines(64),
      maxInputBytes(kDefaultMaxInputBytes),
      maxOutputBytes(256ull * 1024ull * 1024ull),
      maxLines(1000000),
      leftLabel(QStringLiteral("LEFT")),
      baseLabel(QStringLiteral("BASE")),
      rightLabel(QStringLiteral("RIGHT"))
{
}

TextMergeConflict::TextMergeConflict()
    : baseStartLine(0),
      baseEndLine(0),
      leftStartLine(0),
      leftEndLine(0),
      rightStartLine(0),
      rightEndLine(0),
      outputOffset(0),
      outputLength(0)
{
}

TextMergeProgress::TextMergeProgress()
    : totalInputBytes(0), inputBytesRead(0), conflictsFound(0)
{
}

TextMergeResult::TextMergeResult()
    : ok(false), canceled(false), clean(false)
{
}

TextMergeResult mergeTextFiles(const QString& basePath,
                               const QString& leftPath,
                               const QString& rightPath,
                               const TextMergeOptions& options,
                               CancelCallback shouldCancel,
                               ProgressCallback onProgress)
{
    TextMergeResult result;
    if (options.lookaheadLines < 1 || options.lookaheadLines > 4096
        || options.maxInputBytes == 0 || options.maxInputBytes > 512ull * 1024ull * 1024ull
        || options.maxOutputBytes == 0 || options.maxOutputBytes > 1024ull * 1024ull * 1024ull
        || options.maxLines == 0 || options.maxLines > 5000000
        || options.leftLabel.contains('\n') || options.baseLabel.contains('\n')
        || options.rightLabel.contains('\n')) {
        result.error = text("文本合并参数超出有效范围。");
        return result;
    }

    const bool twoWay = basePath.trimmed().isEmpty();
    const QStringList paths = twoWay ? (QStringList() << leftPath << rightPath)
                                     : (QStringList() << basePath << leftPath << rightPath);
    QVector<FileSnapshot> snapshots;
    QVector<QByteArray> contents;
    for (int i = 0; i < paths.size(); ++i) {
        QFileInfo info(paths.at(i));
        if (!info.exists() || !info.isFile() || info.size() < 0) {
            result.error = twoWay ? text("左侧或右侧文本文件不存在。")
                                  : text("基准、左侧或右侧文本文件不存在。");
            return result;
        }
        result.progress.totalInputBytes += static_cast<quint64>(info.size());
        snapshots.append(FileSnapshot{info.size(), info.lastModified()});
    }
    if (result.progress.totalInputBytes > options.maxInputBytes) {
        result.error = text("输入文件总大小超过文本合并内存上限。");
        return result;
    }

    struct InputEncodingMeta {
        bool valid = false;
        bool empty = false;
        bool pureAscii = false;
        bool hasBom = false;
        textcodec::Encoding encoding = textcodec::Encoding::Utf8;
    };
    QVector<InputEncodingMeta> inputMetas;
    inputMetas.reserve(paths.size());
    for (int i = 0; i < paths.size(); ++i) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        QFile file(paths.at(i));
        if (!file.open(QIODevice::ReadOnly)) {
            result.error = text("无法打开文本文件：") + paths.at(i);
            return result;
        }
        const QByteArray raw = file.readAll();
        if (file.error() != QFile::NoError || raw.size() != snapshots.at(i).size) {
            result.error = text("读取文本文件失败：") + paths.at(i);
            return result;
        }
        QByteArray content = raw;
        QString decoded;
        textcodec::Encoding enc = textcodec::Encoding::Utf8;
        bool hasBom = false;
        InputEncodingMeta meta;
        meta.empty = raw.isEmpty();
        if (textcodec::decodeBytes(raw, &decoded, &enc, &hasBom)) {
            meta.valid = true;
            meta.encoding = enc;
            meta.hasBom = hasBom;
            meta.pureAscii = !hasBom && enc == textcodec::Encoding::Utf8
                && textcodec::looksPureAscii(raw);
            if (enc != textcodec::Encoding::Utf8 || hasBom) {
                content = decoded.toUtf8();
            }
        }
        inputMetas.append(meta);
        contents.append(content);
        result.progress.inputBytesRead += static_cast<quint64>(raw.size());
        if (onProgress) onProgress(result.progress);
    }
    const auto isNeutral = [](const InputEncodingMeta& m) {
        return !m.valid || m.empty || m.pureAscii;
    };
    if (!inputMetas.isEmpty() && !isNeutral(inputMetas.at(0))) {
        result.detectedEncoding = inputMetas.at(0).encoding;
        result.detectedBom = inputMetas.at(0).hasBom;
    } else {
        QVector<InputEncodingMeta> concrete;
        for (const InputEncodingMeta& m : inputMetas) {
            if (!isNeutral(m)) concrete.append(m);
        }
        if (concrete.size() == 1) {
            result.detectedEncoding = concrete.at(0).encoding;
            result.detectedBom = concrete.at(0).hasBom;
        } else if (concrete.size() >= 2) {
            bool allSame = true;
            bool anyBom = false;
            bool anyUtf8Bom = false;
            for (const InputEncodingMeta& m : concrete) {
                if (m.encoding != concrete.at(0).encoding) allSame = false;
                if (m.hasBom) anyBom = true;
                if (m.encoding == textcodec::Encoding::Utf8Bom) anyUtf8Bom = true;
            }
            if (allSame) {
                result.detectedEncoding = concrete.at(0).encoding;
                result.detectedBom = anyBom;
            } else if (anyUtf8Bom) {
                result.detectedEncoding = textcodec::Encoding::Utf8Bom;
                result.detectedBom = true;
            } else {
                result.detectedEncoding = textcodec::Encoding::Utf8;
                result.detectedBom = false;
            }
        }
    }

    textlexer::Language language = textlexer::detectLanguage(basePath);
    if (language == textlexer::Language::Plain) language = textlexer::detectLanguage(leftPath);
    if (language == textlexer::Language::Plain) language = textlexer::detectLanguage(rightPath);

    if (twoWay) {
        const QVector<QByteArray> leftLines = splitLines(contents.at(0));
        const QVector<QByteArray> rightLines = splitLines(contents.at(1));
        if (static_cast<quint64>(leftLines.size()) > options.maxLines
            || static_cast<quint64>(rightLines.size()) > options.maxLines) {
            result.error = text("文本行数超过合并上限。");
            return result;
        }
        QVector<QPair<int, int> > twoWayAnchors;
        if (!prepareAnchors(options.anchors, false, false, leftLines.size(), rightLines.size(),
                            &twoWayAnchors, &result.error)) {
            return result;
        }
        bool canceled = false;
        const QVector<Change> changes = buildChanges(
            leftLines, rightLines, twoWayAnchors, options, language, shouldCancel, &canceled);
        if (canceled) {
            result.canceled = true;
            return result;
        }
        QByteArray output;
        const QByteArray lineEnding = lineEndingFor(leftLines, rightLines, QVector<QByteArray>());
        result.detectedLineEnding = lineEnding;
        OutputTracker tracker{&output, &result.sections, lineEnding, options.maxOutputBytes, 1};

        int posL = 0;
        int posR = 0;
        for (const Change& ch : changes) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                return result;
            }
            if (ch.baseStart > posL) {
                if (!tracker.ensureBreak(true, &result.error)) return result;
                const quint64 off = static_cast<quint64>(output.size());
                if (!appendLines(&output, leftLines, posL, ch.baseStart,
                                 options.maxOutputBytes, &result.error, lineEnding)) return result;
                const int commonCount = ch.baseStart - posL;
                tracker.recordSection(SectionSource::Common,
                                      0, 0, posL, commonCount, posR, commonCount,
                                      off, -1, QByteArray(), QByteArray(), QByteArray());
            }
            posL = ch.baseEnd;
            posR = ch.sideEnd;
            const QByteArray leftOut = normalizeTextLineEndings(
                joinLines(leftLines, ch.baseStart, ch.baseEnd), lineEnding);
            const QByteArray rightOut = normalizeTextLineEndings(
                joinLines(ch.replacement, 0, ch.replacement.size()), lineEnding);
            const int leftCount = ch.baseEnd - ch.baseStart;
            const int rightCount = ch.sideEnd - ch.sideStart;
            if (equivalent(leftOut, rightOut, options, language)) {
                if (!tracker.ensureBreak(!leftOut.isEmpty(), &result.error)) return result;
                const quint64 off = static_cast<quint64>(output.size());
                if (!appendBytes(&output, leftOut, options.maxOutputBytes, &result.error)) return result;
                tracker.recordSection(SectionSource::Common,
                                      0, 0, ch.baseStart, leftCount, ch.sideStart, rightCount,
                                      off, -1, QByteArray(), QByteArray(), QByteArray());
            } else {
                if (!tracker.ensureBreak(true, &result.error)) return result;
                TextMergeConflict conflict;
                conflict.baseStartLine = static_cast<quint64>(ch.baseStart) + 1;
                conflict.baseEndLine = static_cast<quint64>(ch.baseEnd);
                conflict.leftStartLine = static_cast<quint64>(ch.baseStart) + 1;
                conflict.leftEndLine = static_cast<quint64>(ch.baseEnd);
                conflict.rightStartLine = static_cast<quint64>(ch.sideStart) + 1;
                conflict.rightEndLine = static_cast<quint64>(ch.sideEnd);
                conflict.outputOffset = static_cast<quint64>(output.size());
                conflict.leftText = leftOut;
                conflict.rightText = rightOut;
                if (!appendConflictSection(&output, QByteArray("<<<<<<< ") + options.leftLabel.toUtf8(),
                                           leftOut, lineEnding, options.maxOutputBytes, &result.error)
                    || !appendConflictSection(&output, QByteArray("======="),
                                               rightOut, lineEnding, options.maxOutputBytes, &result.error)
                    || !appendBytes(&output, QByteArray(">>>>>>> ") + options.rightLabel.toUtf8()
                                    + lineEnding, options.maxOutputBytes, &result.error)) {
                    return result;
                }
                conflict.outputLength = static_cast<quint64>(output.size()) - conflict.outputOffset;
                const int cIdx = result.conflicts.size();
                result.conflicts.append(conflict);
                ++result.summary.conflictCount;
                result.progress.conflictsFound = static_cast<quint64>(result.conflicts.size());
                tracker.recordSection(SectionSource::Conflict,
                                      0, 0, ch.baseStart, leftCount, ch.sideStart, rightCount,
                                      conflict.outputOffset, cIdx, QByteArray(), leftOut, rightOut);
            }
            if (onProgress) onProgress(result.progress);
        }
        if (posL < leftLines.size()) {
            if (!tracker.ensureBreak(true, &result.error)) return result;
            const quint64 off = static_cast<quint64>(output.size());
            if (!appendLines(&output, leftLines, posL, leftLines.size(),
                             options.maxOutputBytes, &result.error, lineEnding)) return result;
            const int tailCount = leftLines.size() - posL;
            tracker.recordSection(SectionSource::Common,
                                  0, 0, posL, tailCount, posR, qMin(tailCount, rightLines.size() - posR),
                                  off, -1, QByteArray(), QByteArray(), QByteArray());
        }
        for (int i = 0; i < paths.size(); ++i) {
            if (!sameSnapshot(paths.at(i), snapshots.at(i))) {
                result.error = text("合并期间输入文件发生变化，请重新执行。");
                return result;
            }
        }
        result.mergedText = output;
        result.clean = result.conflicts.isEmpty();
        result.ok = true;
        if (onProgress) onProgress(result.progress);
        return result;
    }

    const QVector<QByteArray> baseLines = splitLines(contents.at(0));
    const QVector<QByteArray> leftLines = splitLines(contents.at(1));
    const QVector<QByteArray> rightLines = splitLines(contents.at(2));
    if (static_cast<quint64>(baseLines.size()) > options.maxLines
        || static_cast<quint64>(leftLines.size()) > options.maxLines
        || static_cast<quint64>(rightLines.size()) > options.maxLines) {
        result.error = text("文本行数超过合并上限。");
        return result;
    }

    QVector<QPair<int, int> > leftAnchors;
    QVector<QPair<int, int> > rightAnchors;
    if (!prepareAnchors(options.anchors, true, false, baseLines.size(), leftLines.size(),
                        &leftAnchors, &result.error)
        || !prepareAnchors(options.anchors, true, true, baseLines.size(), rightLines.size(),
                           &rightAnchors, &result.error)) {
        return result;
    }

    bool canceled = false;
    const QVector<Change> leftChanges = buildChanges(
        baseLines, leftLines, leftAnchors, options, language, shouldCancel, &canceled);
    if (canceled) {
        result.canceled = true;
        return result;
    }
    const QVector<Change> rightChanges = buildChanges(
        baseLines, rightLines, rightAnchors, options, language, shouldCancel, &canceled);
    if (canceled) {
        result.canceled = true;
        return result;
    }

    QByteArray output;
    int leftIndex = 0;
    int rightIndex = 0;
    int leftDelta = 0;
    int rightDelta = 0;
    int basePosition = 0;
    const QByteArray lineEnding = lineEndingFor(baseLines, leftLines, rightLines);
    result.detectedLineEnding = lineEnding;
    OutputTracker tracker{&output, &result.sections, lineEnding, options.maxOutputBytes, 1};

    while (leftIndex < leftChanges.size() || rightIndex < rightChanges.size()) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        const Change* left = leftIndex < leftChanges.size() ? &leftChanges.at(leftIndex) : 0;
        const Change* right = rightIndex < rightChanges.size() ? &rightChanges.at(rightIndex) : 0;
        const int nextStart = qMin(left ? left->baseStart : baseLines.size(),
                                   right ? right->baseStart : baseLines.size());
        if (nextStart > basePosition) {
            if (!tracker.ensureBreak(true, &result.error)) return result;
            const quint64 off = static_cast<quint64>(output.size());
            if (!appendLines(&output, baseLines, basePosition, nextStart,
                             options.maxOutputBytes, &result.error, lineEnding)) return result;
            const int commonCount = nextStart - basePosition;
            tracker.recordSection(SectionSource::Common,
                                  basePosition, commonCount,
                                  basePosition + leftDelta, commonCount,
                                  basePosition + rightDelta, commonCount,
                                  off, -1, QByteArray(), QByteArray(), QByteArray());
        }
        basePosition = nextStart;

        if (left && (!right || left->baseStart < right->baseStart)) {
            if (!right || left->baseEnd <= right->baseStart) {
                if (!tracker.ensureBreak(!left->replacement.isEmpty(), &result.error)) return result;
                const quint64 off = static_cast<quint64>(output.size());
                if (!appendLines(&output, left->replacement, 0, left->replacement.size(),
                                 options.maxOutputBytes, &result.error, lineEnding)) return result;
                const QByteArray baseTxt = normalizeTextLineEndings(
                    joinLines(baseLines, left->baseStart, left->baseEnd), lineEnding);
                const QByteArray leftTxt = normalizeTextLineEndings(
                    joinLines(left->replacement, 0, left->replacement.size()), lineEnding);
                const int bCount = left->baseEnd - left->baseStart;
                tracker.recordSection(SectionSource::Left,
                                      left->baseStart, bCount,
                                      left->sideStart, left->replacement.size(),
                                      left->baseStart + rightDelta, bCount,
                                      off, -1, baseTxt, leftTxt, baseTxt);
                ++result.summary.autoLeftCount;
                leftDelta += left->replacement.size() - bCount;
                basePosition = left->baseEnd;
                ++leftIndex;
                continue;
            }
        }
        if (right && (!left || right->baseStart < left->baseStart)) {
            if (!left || right->baseEnd <= left->baseStart) {
                if (!tracker.ensureBreak(!right->replacement.isEmpty(), &result.error)) return result;
                const quint64 off = static_cast<quint64>(output.size());
                if (!appendLines(&output, right->replacement, 0, right->replacement.size(),
                                 options.maxOutputBytes, &result.error, lineEnding)) return result;
                const QByteArray baseTxt = normalizeTextLineEndings(
                    joinLines(baseLines, right->baseStart, right->baseEnd), lineEnding);
                const QByteArray rightTxt = normalizeTextLineEndings(
                    joinLines(right->replacement, 0, right->replacement.size()), lineEnding);
                const int bCount = right->baseEnd - right->baseStart;
                tracker.recordSection(SectionSource::Right,
                                      right->baseStart, bCount,
                                      right->baseStart + leftDelta, bCount,
                                      right->sideStart, right->replacement.size(),
                                      off, -1, baseTxt, baseTxt, rightTxt);
                ++result.summary.autoRightCount;
                rightDelta += right->replacement.size() - bCount;
                basePosition = right->baseEnd;
                ++rightIndex;
                continue;
            }
        }

        const int clusterStart = qMin(left->baseStart, right->baseStart);
        int clusterEnd = qMax(left->baseEnd, right->baseEnd);
        int leftEndIndex = leftIndex + 1;
        int rightEndIndex = rightIndex + 1;
        bool expanded = true;
        while (expanded) {
            expanded = false;
            while (leftEndIndex < leftChanges.size()
                   && leftChanges.at(leftEndIndex).baseStart < clusterEnd) {
                clusterEnd = qMax(clusterEnd, leftChanges.at(leftEndIndex).baseEnd);
                ++leftEndIndex;
                expanded = true;
            }
            while (rightEndIndex < rightChanges.size()
                   && rightChanges.at(rightEndIndex).baseStart < clusterEnd) {
                clusterEnd = qMax(clusterEnd, rightChanges.at(rightEndIndex).baseEnd);
                ++rightEndIndex;
                expanded = true;
            }
        }
        const QByteArray leftOutput = normalizeTextLineEndings(changeOutput(
            baseLines, clusterStart, clusterEnd, leftChanges, leftIndex, leftEndIndex), lineEnding);
        const QByteArray rightOutput = normalizeTextLineEndings(changeOutput(
            baseLines, clusterStart, clusterEnd, rightChanges, rightIndex, rightEndIndex), lineEnding);
        const QByteArray baseOutput = normalizeTextLineEndings(
            joinLines(baseLines, clusterStart, clusterEnd), lineEnding);
        const int baseLineCount = clusterEnd - clusterStart;
        const int leftStart0 = qMax(0, clusterStart + leftDelta);
        const int rightStart0 = qMax(0, clusterStart + rightDelta);
        const int leftLineCount = splitLines(leftOutput).size();
        const int rightLineCount = splitLines(rightOutput).size();

        if (equivalent(leftOutput, rightOutput, options, language)) {
            if (!tracker.ensureBreak(!leftOutput.isEmpty(), &result.error)) return result;
            const quint64 off = static_cast<quint64>(output.size());
            if (!appendBytes(&output, leftOutput, options.maxOutputBytes, &result.error)) return result;
            const bool unchanged = equivalent(leftOutput, baseOutput, options, language);
            tracker.recordSection(unchanged ? SectionSource::Common : SectionSource::BothSame,
                                  clusterStart, baseLineCount,
                                  leftStart0, leftLineCount,
                                  rightStart0, rightLineCount,
                                  off, -1, baseOutput, leftOutput, rightOutput);
            if (!unchanged) ++result.summary.autoBothSameCount;
        } else if (equivalent(leftOutput, baseOutput, options, language)) {
            if (!tracker.ensureBreak(!rightOutput.isEmpty(), &result.error)) return result;
            const quint64 off = static_cast<quint64>(output.size());
            if (!appendBytes(&output, rightOutput, options.maxOutputBytes, &result.error)) return result;
            tracker.recordSection(SectionSource::Right,
                                  clusterStart, baseLineCount,
                                  leftStart0, leftLineCount,
                                  rightStart0, rightLineCount,
                                  off, -1, baseOutput, leftOutput, rightOutput);
            ++result.summary.autoRightCount;
        } else if (equivalent(rightOutput, baseOutput, options, language)) {
            if (!tracker.ensureBreak(!leftOutput.isEmpty(), &result.error)) return result;
            const quint64 off = static_cast<quint64>(output.size());
            if (!appendBytes(&output, leftOutput, options.maxOutputBytes, &result.error)) return result;
            tracker.recordSection(SectionSource::Left,
                                  clusterStart, baseLineCount,
                                  leftStart0, leftLineCount,
                                  rightStart0, rightLineCount,
                                  off, -1, baseOutput, leftOutput, rightOutput);
            ++result.summary.autoLeftCount;
        } else {
            const QVector<QByteArray> cBaseLines = splitLines(baseOutput);
            const QVector<QByteArray> cLeftLines = splitLines(leftOutput);
            const QVector<QByteArray> cRightLines = splitLines(rightOutput);
            const QVector<ResolvedSubHunk> subHunks = resolveConflictCluster(
                cBaseLines, cLeftLines, cRightLines, lineEnding, options, language);
            for (const ResolvedSubHunk& sub : subHunks) {
                const int sb = clusterStart + sub.baseOffset;
                const int sl = leftStart0 + sub.leftOffset;
                const int sr = rightStart0 + sub.rightOffset;
                if (sub.source != SectionSource::Conflict) {
                    if (!tracker.ensureBreak(!sub.mergedBytes.isEmpty(), &result.error)) return result;
                    const quint64 off = static_cast<quint64>(output.size());
                    if (!appendBytes(&output, sub.mergedBytes, options.maxOutputBytes, &result.error)) return result;
                    tracker.recordSection(sub.source,
                                          sb, sub.baseCount,
                                          sl, sub.leftCount,
                                          sr, sub.rightCount,
                                          off, -1, sub.baseBytes, sub.leftBytes, sub.rightBytes,
                                          sub.resolutionNote);
                    if (sub.source == SectionSource::Left) ++result.summary.autoLeftCount;
                    else if (sub.source == SectionSource::Right) ++result.summary.autoRightCount;
                    else if (sub.source == SectionSource::BothSame) ++result.summary.autoBothSameCount;
                    else if (sub.source == SectionSource::AutoMerged) ++result.summary.autoMergedCount;
                } else {
                    if (!tracker.ensureBreak(true, &result.error)) return result;
                    TextMergeConflict conflict;
                    conflict.baseStartLine = static_cast<quint64>(sb) + 1;
                    conflict.baseEndLine = static_cast<quint64>(sb + sub.baseCount);
                    conflict.leftStartLine = static_cast<quint64>(sl) + 1;
                    conflict.leftEndLine = static_cast<quint64>(sl + sub.leftCount);
                    conflict.rightStartLine = static_cast<quint64>(sr) + 1;
                    conflict.rightEndLine = static_cast<quint64>(sr + sub.rightCount);
                    conflict.outputOffset = static_cast<quint64>(output.size());
                    conflict.baseText = sub.baseBytes;
                    conflict.leftText = sub.leftBytes;
                    conflict.rightText = sub.rightBytes;
                    if (!appendConflictSection(&output, QByteArray("<<<<<<< ") + options.leftLabel.toUtf8(),
                                               sub.leftBytes, lineEnding, options.maxOutputBytes, &result.error)
                        || !appendConflictSection(&output, QByteArray("||||||| ") + options.baseLabel.toUtf8(),
                                                   sub.baseBytes, lineEnding, options.maxOutputBytes, &result.error)
                        || !appendConflictSection(&output, QByteArray("======="),
                                                   sub.rightBytes, lineEnding, options.maxOutputBytes, &result.error)
                        || !appendBytes(&output, QByteArray(">>>>>>> ") + options.rightLabel.toUtf8()
                                        + lineEnding, options.maxOutputBytes, &result.error)) {
                        return result;
                    }
                    conflict.outputLength = static_cast<quint64>(output.size()) - conflict.outputOffset;
                    const int cIdx = result.conflicts.size();
                    result.conflicts.append(conflict);
                    ++result.summary.conflictCount;
                    result.progress.conflictsFound = static_cast<quint64>(result.conflicts.size());
                    tracker.recordSection(SectionSource::Conflict,
                                          sb, sub.baseCount,
                                          sl, sub.leftCount,
                                          sr, sub.rightCount,
                                          conflict.outputOffset, cIdx,
                                          sub.baseBytes, sub.leftBytes, sub.rightBytes);
                }
            }
        }
        for (int k = leftIndex; k < leftEndIndex; ++k) {
            leftDelta += leftChanges.at(k).replacement.size()
                - (leftChanges.at(k).baseEnd - leftChanges.at(k).baseStart);
        }
        for (int k = rightIndex; k < rightEndIndex; ++k) {
            rightDelta += rightChanges.at(k).replacement.size()
                - (rightChanges.at(k).baseEnd - rightChanges.at(k).baseStart);
        }
        basePosition = clusterEnd;
        leftIndex = leftEndIndex;
        rightIndex = rightEndIndex;
        if (onProgress) onProgress(result.progress);
    }
    if (basePosition < baseLines.size()) {
        if (!tracker.ensureBreak(true, &result.error)) return result;
        const quint64 off = static_cast<quint64>(output.size());
        if (!appendLines(&output, baseLines, basePosition, baseLines.size(),
                         options.maxOutputBytes, &result.error, lineEnding)) return result;
        const int tailCount = baseLines.size() - basePosition;
        tracker.recordSection(SectionSource::Common,
                              basePosition, tailCount,
                              basePosition + leftDelta, tailCount,
                              basePosition + rightDelta, tailCount,
                              off, -1, QByteArray(), QByteArray(), QByteArray());
    }

    for (int i = 0; i < paths.size(); ++i) {
        if (!sameSnapshot(paths.at(i), snapshots.at(i))) {
            result.error = text("合并期间输入文件发生变化，请重新执行。");
            return result;
        }
    }
    result.mergedText = output;
    result.clean = result.conflicts.isEmpty();
    result.ok = true;
    if (onProgress) onProgress(result.progress);
    return result;
}

bool saveMergedText(const QString& path,
                    const QByteArray& mergedText,
                    QString* error,
                    const atomicwriter::FileSnapshot* expectedSnapshot,
                    atomicwriter::FileSnapshot* updatedSnapshot)
{
    return atomicwriter::writeBytes(path, mergedText, expectedSnapshot, updatedSnapshot, error);
}

} // namespace textmerge
