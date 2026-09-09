#include "textmerger.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>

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

QByteArray normalize(const QByteArray& data,
                     const textmerge::TextMergeOptions& options)
{
    const QByteArray withoutEnding = stripLineEnding(data);
    if (!options.ignoreWhitespace && !options.ignoreCase) {
        return withoutEnding;
    }
    QString value = QString::fromUtf8(withoutEnding);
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

QVector<Change> buildChanges(const QVector<QByteArray>& baseLines,
                             const QVector<QByteArray>& sideLines,
                             const textmerge::TextMergeOptions& options,
                             const textmerge::CancelCallback& shouldCancel,
                             bool* canceled)
{
    const QVector<QByteArray> baseNormalized = normalizedLines(baseLines, options);
    const QVector<QByteArray> sideNormalized = normalizedLines(sideLines, options);
    QVector<Change> changes;
    int baseIndex = 0;
    int sideIndex = 0;
    quint64 iterations = 0;
    while (baseIndex < baseLines.size() || sideIndex < sideLines.size()) {
        if ((++iterations & 0x3ffu) == 0 && shouldCancel && shouldCancel()) {
            *canceled = true;
            return QVector<Change>();
        }
        if (baseIndex < baseLines.size() && sideIndex < sideLines.size()
            && baseNormalized.at(baseIndex) == sideNormalized.at(sideIndex)) {
            ++baseIndex;
            ++sideIndex;
            continue;
        }

        int matchBase = -1;
        int matchSide = -1;
        int bestScore = (std::numeric_limits<int>::max)();
        const int baseEnd = qMin(baseLines.size(), baseIndex + options.lookaheadLines + 1);
        const int sideEnd = qMin(sideLines.size(), sideIndex + options.lookaheadLines + 1);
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
        } else if (baseIndex >= baseLines.size()) {
            change.baseEnd = baseIndex;
            while (sideIndex < sideLines.size()) {
                change.replacement.append(sideLines.at(sideIndex++));
            }
        } else if (sideIndex >= sideLines.size()) {
            change.baseEnd = baseLines.size();
            baseIndex = baseLines.size();
        } else {
            change.baseEnd = baseIndex + 1;
            change.replacement.append(sideLines.at(sideIndex));
            ++baseIndex;
            ++sideIndex;
        }

        if (!changes.isEmpty() && changes.last().baseEnd == change.baseStart) {
            changes.last().baseEnd = change.baseEnd;
            changes.last().replacement += change.replacement;
        } else {
            changes.append(change);
        }
    }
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

    const QStringList paths = QStringList() << basePath << leftPath << rightPath;
    QVector<FileSnapshot> snapshots;
    QVector<QByteArray> contents;
    for (int i = 0; i < paths.size(); ++i) {
        QFileInfo info(paths.at(i));
        if (!info.exists() || !info.isFile() || info.size() < 0) {
            result.error = text("基准、左侧或右侧文本文件不存在。");
            return result;
        }
        result.progress.totalInputBytes += static_cast<quint64>(info.size());
        snapshots.append(FileSnapshot{info.size(), info.lastModified()});
    }
    if (result.progress.totalInputBytes > options.maxInputBytes) {
        result.error = text("三个输入文件总大小超过文本合并内存上限。");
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
        const QByteArray content = file.readAll();
        if (file.error() != QFile::NoError || content.size() != snapshots.at(i).size) {
            result.error = text("读取文本文件失败：") + paths.at(i);
            return result;
        }
        contents.append(content);
        result.progress.inputBytesRead += static_cast<quint64>(content.size());
        if (onProgress) onProgress(result.progress);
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

    bool canceled = false;
    const QVector<Change> leftChanges = buildChanges(
        baseLines, leftLines, options, shouldCancel, &canceled);
    if (canceled) {
        result.canceled = true;
        return result;
    }
    const QVector<Change> rightChanges = buildChanges(
        baseLines, rightLines, options, shouldCancel, &canceled);
    if (canceled) {
        result.canceled = true;
        return result;
    }

    QByteArray output;
    int leftIndex = 0;
    int rightIndex = 0;
    int basePosition = 0;
    const QByteArray lineEnding = lineEndingFor(baseLines, leftLines, rightLines);
    while (leftIndex < leftChanges.size() || rightIndex < rightChanges.size()) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            return result;
        }
        const Change* left = leftIndex < leftChanges.size() ? &leftChanges.at(leftIndex) : 0;
        const Change* right = rightIndex < rightChanges.size() ? &rightChanges.at(rightIndex) : 0;
        const int nextStart = qMin(left ? left->baseStart : baseLines.size(),
                                   right ? right->baseStart : baseLines.size());
        if (!appendLines(&output, baseLines, basePosition, nextStart,
                         options.maxOutputBytes, &result.error)) return result;
        basePosition = nextStart;

        if (left && (!right || left->baseStart < right->baseStart
                     || (left->baseStart == right->baseStart
                         && left->baseEnd == left->baseStart
                         && right->baseEnd > right->baseStart))) {
            if (!right || left->baseEnd <= right->baseStart) {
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
            if (!appendBytes(&output, leftOutput, options.maxOutputBytes, &result.error)) return result;
        } else if (equivalent(leftOutput, baseOutput, options)) {
            if (!appendBytes(&output, rightOutput, options.maxOutputBytes, &result.error)) return result;
        } else if (equivalent(rightOutput, baseOutput, options)) {
            if (!appendBytes(&output, leftOutput, options.maxOutputBytes, &result.error)) return result;
        } else {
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
