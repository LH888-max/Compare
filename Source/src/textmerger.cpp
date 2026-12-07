#include "textmerger.h"
#include "textcodec.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringList>

#include <algorithm>
#include <limits>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

struct FileSnapshot {
    qint64 size;
    QDateTime modified;
};

struct Change {
    int baseStart;
    int baseEnd;
    QVector<QByteArray> replacement;
};

QByteArray stripLineEnding(const QByteArray& data)
{
    int length = data.size();
    while (length > 0 && (data.at(length - 1) == '\n' || data.at(length - 1) == '\r')) {
        --length;
    }
    return data.left(length);
}

bool isMergeCPreprocessor(const QString& value, int hashPos)
{
    static const QRegularExpression ppRx(
        QStringLiteral("^#(include|define|undef|ifdef|ifndef|if|elif|else|endif|pragma|error|line|warning)\\b"));
    return ppRx.match(value.mid(hashPos)).hasMatch();
}

QString stripMergeComments(const QString& input)
{
    QString out;
    out.reserve(input.size());
    const int n = input.size();
    bool inSingle = false;
    bool inDouble = false;
    bool inBlock = false;
    int i = 0;
    while (i < n) {
        const QChar ch = input.at(i);
        const QChar next = (i + 1 < n) ? input.at(i + 1) : QChar();
        if (inBlock) {
            if (ch == QLatin1Char('*') && next == QLatin1Char('/')) {
                inBlock = false;
                i += 2;
            } else {
                ++i;
            }
            continue;
        }
        if (inSingle) {
            out.append(ch);
            if (ch == QLatin1Char('\\') && i + 1 < n) {
                out.append(next);
                i += 2;
                continue;
            }
            if (ch == QLatin1Char('\'')) inSingle = false;
            ++i;
            continue;
        }
        if (inDouble) {
            out.append(ch);
            if (ch == QLatin1Char('\\') && i + 1 < n) {
                out.append(next);
                i += 2;
                continue;
            }
            if (ch == QLatin1Char('"')) inDouble = false;
            ++i;
            continue;
        }
        if (ch == QLatin1Char('\'')) {
            inSingle = true;
            out.append(ch);
            ++i;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            inDouble = true;
            out.append(ch);
            ++i;
            continue;
        }
        if (ch == QLatin1Char('/') && next == QLatin1Char('/')) {
            while (!out.isEmpty() && (out.back() == QLatin1Char(' ') || out.back() == QLatin1Char('\t'))) {
                out.chop(1);
            }
            break;
        }
        if (ch == QLatin1Char('/') && next == QLatin1Char('*')) {
            inBlock = true;
            i += 2;
            continue;
        }
        if (ch == QLatin1Char('-') && next == QLatin1Char('-')
            && (i == 0 || input.at(i - 1).isSpace() || input.at(i - 1) == QLatin1Char(';') || input.at(i - 1) == QLatin1Char(','))
            && (i + 2 == n || input.at(i + 2).isSpace())) {
            while (!out.isEmpty() && (out.back() == QLatin1Char(' ') || out.back() == QLatin1Char('\t'))) {
                out.chop(1);
            }
            break;
        }
        if (ch == QLatin1Char('#') && !isMergeCPreprocessor(input, i)) {
            while (!out.isEmpty() && (out.back() == QLatin1Char(' ') || out.back() == QLatin1Char('\t'))) {
                out.chop(1);
            }
            break;
        }
        out.append(ch);
        ++i;
    }
    return out;
}

QByteArray normalize(const QByteArray& data,
                     const textmerge::TextMergeOptions& options)
{
    const QByteArray withoutEnding = stripLineEnding(data);
    if (!options.ignoreWhitespace && !options.ignoreCase && !options.ignoreComments) {
        return withoutEnding;
    }
    QString value = QString::fromUtf8(withoutEnding);
    if (options.ignoreComments) {
        value = stripMergeComments(value);
    }
    if (options.ignoreWhitespace) {
        value = value.simplified();
    }
    if (options.ignoreCase) {
        value = value.toCaseFolded();
    }
    return value.toUtf8();
}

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

QVector<QByteArray> normalizedLines(const QVector<QByteArray>& lines,
                                    const textmerge::TextMergeOptions& options)
{
    QVector<QByteArray> values;
    values.reserve(lines.size());
    for (int i = 0; i < lines.size(); ++i) {
        values.append(normalize(lines.at(i), options));
    }
    return values;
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
                 QString* error)
{
    for (int i = start; i < end; ++i) {
        if (!appendBytes(output, lines.at(i), maxOutputBytes, error)) {
            return false;
        }
    }
    return true;
}

void appendChangeMerged(QVector<Change>* changes, const Change& change)
{
    if (!changes->isEmpty() && changes->last().baseEnd == change.baseStart) {
        changes->last().baseEnd = change.baseEnd;
        changes->last().replacement += change.replacement;
    } else {
        changes->append(change);
    }
}

void buildChangesSlice(const QVector<QByteArray>& baseLines,
                       const QVector<QByteArray>& baseNormalized,
                       int baseFrom,
                       int baseTo,
                       const QVector<QByteArray>& sideLines,
                       const QVector<QByteArray>& sideNormalized,
                       int sideFrom,
                       int sideTo,
                       const textmerge::TextMergeOptions& options,
                       const textmerge::CancelCallback& shouldCancel,
                       bool* canceled,
                       QVector<Change>* changes)
{
    int baseIndex = baseFrom;
    int sideIndex = sideFrom;
    quint64 iterations = 0;
    while (baseIndex < baseTo || sideIndex < sideTo) {
        if ((++iterations & 0x3ffu) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return;
        }
        if (baseIndex < baseTo && sideIndex < sideTo
            && baseNormalized.at(baseIndex) == sideNormalized.at(sideIndex)) {
            ++baseIndex;
            ++sideIndex;
            continue;
        }

        int matchBase = -1;
        int matchSide = -1;
        int bestScore = (std::numeric_limits<int>::max)();
        const int baseEnd = qMin(baseTo, baseIndex + options.lookaheadLines + 1);
        const int sideEnd = qMin(sideTo, sideIndex + options.lookaheadLines + 1);
        for (int i = baseIndex; i < baseEnd; ++i) {
            for (int j = sideIndex; j < sideEnd; ++j) {
                if (i == baseIndex && j == sideIndex) {
                    continue;
                }
                if (baseNormalized.at(i) != sideNormalized.at(j)) {
                    continue;
                }
                const int score = (i - baseIndex) + (j - sideIndex);
                if (score < bestScore
                    || (score == bestScore
                        && qAbs((i - baseIndex) - (j - sideIndex))
                            < qAbs((matchBase - baseIndex) - (matchSide - sideIndex)))) {
                    bestScore = score;
                    matchBase = i;
                    matchSide = j;
                }
            }
        }

        Change change;
        change.baseStart = baseIndex;
        if (matchBase >= 0) {
            change.baseEnd = matchBase;
            for (int i = sideIndex; i < matchSide; ++i) {
                change.replacement.append(sideLines.at(i));
            }
            baseIndex = matchBase;
            sideIndex = matchSide;
        } else if (baseIndex >= baseTo) {
            change.baseEnd = baseIndex;
            while (sideIndex < sideTo) {
                change.replacement.append(sideLines.at(sideIndex++));
            }
        } else if (sideIndex >= sideTo) {
            change.baseEnd = baseTo;
            baseIndex = baseTo;
        } else {
            change.baseEnd = baseIndex + 1;
            change.replacement.append(sideLines.at(sideIndex));
            ++baseIndex;
            ++sideIndex;
        }
        appendChangeMerged(changes, change);
    }
}

bool prepareSideAnchors(const QVector<textmerge::MergeAnchor>& allAnchors,
                        bool rightSide,
                        int baseCount,
                        int sideCount,
                        QVector<QPair<int, int> >* outAnchors,
                        QString* error)
{
    outAnchors->clear();
    for (const textmerge::MergeAnchor& anchor : allAnchors) {
        if (anchor.rightSide != rightSide) continue;
        if (anchor.baseLine == 0 || anchor.baseLine > static_cast<quint64>(baseCount)
            || anchor.sideLine == 0 || anchor.sideLine > static_cast<quint64>(sideCount)) {
            if (error) {
                *error = text("三方合并手工对齐锚点行号超出文件范围，请检查后重试。");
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
                *error = text("三方合并手工对齐锚点存在重复或交叉冲突，请检查后重试。");
            }
            return false;
        }
    }
    return true;
}

QVector<Change> buildChanges(const QVector<QByteArray>& baseLines,
                             const QVector<QByteArray>& sideLines,
                             const QVector<QPair<int, int> >& anchors,
                             const textmerge::TextMergeOptions& options,
                             const textmerge::CancelCallback& shouldCancel,
                             bool* canceled)
{
    const QVector<QByteArray> baseNormalized = normalizedLines(baseLines, options);
    const QVector<QByteArray> sideNormalized = normalizedLines(sideLines, options);
    QVector<Change> changes;
    if (anchors.isEmpty()) {
        buildChangesSlice(baseLines, baseNormalized, 0, baseLines.size(),
                          sideLines, sideNormalized, 0, sideLines.size(),
                          options, shouldCancel, canceled, &changes);
        return changes;
    }

    int curBase = 0;
    int curSide = 0;
    for (const QPair<int, int>& anchor : anchors) {
        buildChangesSlice(baseLines, baseNormalized, curBase, anchor.first,
                          sideLines, sideNormalized, curSide, anchor.second,
                          options, shouldCancel, canceled, &changes);
        if (*canceled) return QVector<Change>();
        if (baseNormalized.at(anchor.first) != sideNormalized.at(anchor.second)) {
            Change pinned;
            pinned.baseStart = anchor.first;
            pinned.baseEnd = anchor.first + 1;
            pinned.replacement.append(sideLines.at(anchor.second));
            changes.append(pinned);
        }
        curBase = anchor.first + 1;
        curSide = anchor.second + 1;
    }
    buildChangesSlice(baseLines, baseNormalized, curBase, baseLines.size(),
                      sideLines, sideNormalized, curSide, sideLines.size(),
                      options, shouldCancel, canceled, &changes);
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
                const textmerge::TextMergeOptions& options)
{
    const QVector<QByteArray> leftLines = splitLines(left);
    const QVector<QByteArray> rightLines = splitLines(right);
    if (leftLines.size() != rightLines.size()) return false;
    for (int i = 0; i < leftLines.size(); ++i) {
        if (normalize(leftLines.at(i), options) != normalize(rightLines.at(i), options)) {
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
    if (!content.isEmpty() && !content.endsWith('\n')) {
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

} // namespace

namespace textmerge {

TextMergeOptions::TextMergeOptions()
    : ignoreWhitespace(false),
      ignoreCase(false),
      ignoreComments(false),
      lookaheadLines(64),
      maxInputBytes(64ull * 1024ull * 1024ull),
      maxOutputBytes(256ull * 1024ull * 1024ull),
      maxLines(1000000),
      leftLabel(QStringLiteral("LEFT")),
      baseLabel(QStringLiteral("BASE")),
      rightLabel(QStringLiteral("RIGHT"))
{
}

TextMergeConflict::TextMergeConflict()
    : baseStartLine(0), baseEndLine(0), outputOffset(0), outputLength(0)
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
        if (textcodec::decodeBytes(raw, &decoded, &enc, &hasBom)) {
            if (i == 0 || (contents.at(0).isEmpty() && !raw.isEmpty()
                           && result.detectedEncoding == textcodec::Encoding::Utf8 && !result.detectedBom)) {
                result.detectedEncoding = enc;
                result.detectedBom = hasBom;
            }
            if (enc != textcodec::Encoding::Utf8 || hasBom) {
                content = decoded.toUtf8();
            }
        }
        contents.append(content);
        result.progress.inputBytesRead += static_cast<quint64>(raw.size());
        if (onProgress) onProgress(result.progress);
    }

    if (twoWay) {
        const QVector<QByteArray> leftLines = splitLines(contents.at(0));
        const QVector<QByteArray> rightLines = splitLines(contents.at(1));
        if (static_cast<quint64>(leftLines.size()) > options.maxLines
            || static_cast<quint64>(rightLines.size()) > options.maxLines) {
            result.error = text("文本行数超过合并上限。");
            return result;
        }
        bool canceled = false;
        const QVector<Change> changes = buildChanges(
            leftLines, rightLines, QVector<QPair<int, int> >(), options, shouldCancel, &canceled);
        if (canceled) {
            result.canceled = true;
            return result;
        }
        QByteArray output;
        const QByteArray lineEnding = lineEndingFor(leftLines, rightLines, QVector<QByteArray>());
        result.detectedLineEnding = lineEnding;
        const auto ensureBreak = [&](bool incomingNonEmpty) -> bool {
            if (incomingNonEmpty && !output.isEmpty()
                && !output.endsWith('\n') && !output.endsWith('\r')) {
                return appendBytes(&output, lineEnding, options.maxOutputBytes, &result.error);
            }
            return true;
        };
        int pos = 0;
        for (const Change& ch : changes) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                return result;
            }
            if (ch.baseStart > pos && !ensureBreak(true)) return result;
            if (!appendLines(&output, leftLines, pos, ch.baseStart,
                             options.maxOutputBytes, &result.error)) return result;
            pos = ch.baseEnd;
            QByteArray leftOut;
            for (int i = ch.baseStart; i < ch.baseEnd; ++i) leftOut.append(leftLines.at(i));
            QByteArray rightOut;
            for (const QByteArray& ln : ch.replacement) rightOut.append(ln);
            if (equivalent(leftOut, rightOut, options)) {
                if (!ensureBreak(!leftOut.isEmpty())) return result;
                if (!appendBytes(&output, leftOut, options.maxOutputBytes, &result.error)) return result;
            } else {
                if (!ensureBreak(true)) return result;
                TextMergeConflict conflict;
                conflict.baseStartLine = static_cast<quint64>(ch.baseStart) + 1;
                conflict.baseEndLine = static_cast<quint64>(ch.baseEnd);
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
                result.conflicts.append(conflict);
                result.progress.conflictsFound = static_cast<quint64>(result.conflicts.size());
            }
            if (onProgress) onProgress(result.progress);
        }
        if (pos < leftLines.size() && !ensureBreak(true)) return result;
        if (!appendLines(&output, leftLines, pos, leftLines.size(),
                         options.maxOutputBytes, &result.error)) return result;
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
    if (!prepareSideAnchors(options.anchors, false, baseLines.size(), leftLines.size(),
                            &leftAnchors, &result.error)
        || !prepareSideAnchors(options.anchors, true, baseLines.size(), rightLines.size(),
                               &rightAnchors, &result.error)) {
        return result;
    }

    bool canceled = false;
    const QVector<Change> leftChanges = buildChanges(
        baseLines, leftLines, leftAnchors, options, shouldCancel, &canceled);
    if (canceled) {
        result.canceled = true;
        return result;
    }
    const QVector<Change> rightChanges = buildChanges(
        baseLines, rightLines, rightAnchors, options, shouldCancel, &canceled);
    if (canceled) {
        result.canceled = true;
        return result;
    }

    QByteArray output;
    int leftIndex = 0;
    int rightIndex = 0;
    int basePosition = 0;
    const QByteArray lineEnding = lineEndingFor(baseLines, leftLines, rightLines);
    result.detectedLineEnding = lineEnding;
    const auto ensureLineBreakBeforeAppend = [&](bool incomingNonEmpty) -> bool {
        if (incomingNonEmpty && !output.isEmpty()
            && !output.endsWith('\n') && !output.endsWith('\r')) {
            return appendBytes(&output, lineEnding, options.maxOutputBytes, &result.error);
        }
        return true;
    };
    while (leftIndex < leftChanges.size() || rightIndex < rightChanges.size()) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        const Change* left = leftIndex < leftChanges.size() ? &leftChanges.at(leftIndex) : 0;
        const Change* right = rightIndex < rightChanges.size() ? &rightChanges.at(rightIndex) : 0;
        const int nextStart = qMin(left ? left->baseStart : baseLines.size(),
                                   right ? right->baseStart : baseLines.size());
        if (nextStart > basePosition && !ensureLineBreakBeforeAppend(true)) return result;
        if (!appendLines(&output, baseLines, basePosition, nextStart,
                         options.maxOutputBytes, &result.error)) return result;
        basePosition = nextStart;

        if (left && (!right || left->baseStart < right->baseStart
                     || (left->baseStart == right->baseStart
                         && left->baseEnd == left->baseStart
                         && right->baseEnd > right->baseStart))) {
            if (!right || left->baseEnd <= right->baseStart) {
                if (!ensureLineBreakBeforeAppend(!left->replacement.isEmpty())) return result;
                if (!appendLines(&output, left->replacement, 0, left->replacement.size(),
                                 options.maxOutputBytes, &result.error)) return result;
                basePosition = left->baseEnd;
                ++leftIndex;
                continue;
            }
        }
        if (right && (!left || right->baseStart < left->baseStart
                      || (right->baseStart == left->baseStart
                          && right->baseEnd == right->baseStart
                          && left->baseEnd > left->baseStart))) {
            if (!left || right->baseEnd <= left->baseStart) {
                if (!ensureLineBreakBeforeAppend(!right->replacement.isEmpty())) return result;
                if (!appendLines(&output, right->replacement, 0, right->replacement.size(),
                                 options.maxOutputBytes, &result.error)) return result;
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
        const QByteArray leftOutput = changeOutput(
            baseLines, clusterStart, clusterEnd, leftChanges, leftIndex, leftEndIndex);
        const QByteArray rightOutput = changeOutput(
            baseLines, clusterStart, clusterEnd, rightChanges, rightIndex, rightEndIndex);
        QByteArray baseOutput;
        for (int i = clusterStart; i < clusterEnd; ++i) baseOutput.append(baseLines.at(i));

        if (equivalent(leftOutput, rightOutput, options)) {
            if (!ensureLineBreakBeforeAppend(!leftOutput.isEmpty())) return result;
            if (!appendBytes(&output, leftOutput, options.maxOutputBytes, &result.error)) return result;
        } else if (equivalent(leftOutput, baseOutput, options)) {
            if (!ensureLineBreakBeforeAppend(!rightOutput.isEmpty())) return result;
            if (!appendBytes(&output, rightOutput, options.maxOutputBytes, &result.error)) return result;
        } else if (equivalent(rightOutput, baseOutput, options)) {
            if (!ensureLineBreakBeforeAppend(!leftOutput.isEmpty())) return result;
            if (!appendBytes(&output, leftOutput, options.maxOutputBytes, &result.error)) return result;
        } else {
            if (!ensureLineBreakBeforeAppend(true)) return result;
            TextMergeConflict conflict;
            conflict.baseStartLine = static_cast<quint64>(clusterStart) + 1;
            conflict.baseEndLine = static_cast<quint64>(clusterEnd);
            conflict.outputOffset = static_cast<quint64>(output.size());
            conflict.baseText = baseOutput;
            conflict.leftText = leftOutput;
            conflict.rightText = rightOutput;
            if (!appendConflictSection(&output, QByteArray("<<<<<<< ") + options.leftLabel.toUtf8(),
                                       leftOutput, lineEnding, options.maxOutputBytes, &result.error)
                || !appendConflictSection(&output, QByteArray("||||||| ") + options.baseLabel.toUtf8(),
                                           baseOutput, lineEnding, options.maxOutputBytes, &result.error)
                || !appendConflictSection(&output, QByteArray("======="),
                                           rightOutput, lineEnding, options.maxOutputBytes, &result.error)
                || !appendBytes(&output, QByteArray(">>>>>>> ") + options.rightLabel.toUtf8()
                                + lineEnding, options.maxOutputBytes, &result.error)) {
                return result;
            }
            conflict.outputLength = static_cast<quint64>(output.size()) - conflict.outputOffset;
            result.conflicts.append(conflict);
            result.progress.conflictsFound = static_cast<quint64>(result.conflicts.size());
        }
        basePosition = clusterEnd;
        leftIndex = leftEndIndex;
        rightIndex = rightEndIndex;
        if (onProgress) onProgress(result.progress);
    }
    if (!appendLines(&output, baseLines, basePosition, baseLines.size(),
                     options.maxOutputBytes, &result.error)) return result;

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
                    QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = text("无法创建合并结果：") + path;
        return false;
    }
    if (file.write(mergedText) != mergedText.size() || !file.commit()) {
        if (error) *error = text("无法原子保存合并结果：") + path;
        return false;
    }
    return true;
}

} // namespace textmerge
