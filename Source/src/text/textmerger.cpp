#include "textmerger.h"
#include "textmerger_internal.h"
#include "textmerger_resolve.h"
#include "linediff.h"
#include "textcodec.h"
#include "textlexer.h"
#include "i18n.h"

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
        result.error = i18n::tr("文本合并参数超出有效范围。");
        return result;
    }
    if (!validateMergeRules(options, &result.error)) {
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
            result.error = twoWay ? i18n::tr("左侧或右侧文本文件不存在。")
                                  : i18n::tr("基准、左侧或右侧文本文件不存在。");
            return result;
        }
        result.progress.totalInputBytes += static_cast<quint64>(info.size());
        snapshots.append(FileSnapshot{info.size(), info.lastModified()});
    }
    if (result.progress.totalInputBytes > options.maxInputBytes) {
        result.error = i18n::tr("输入文件总大小超过文本合并内存上限。");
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
        QByteArray raw;
        QString readErr;
        if (!atomicwriter::readBoundedFile(paths.at(i), static_cast<qint64>(options.maxInputBytes),
                                           &raw, &readErr)
            || raw.size() != snapshots.at(i).size) {
            result.error = i18n::tr("读取文本文件失败：") + paths.at(i);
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
            result.error = i18n::tr("文本行数超过合并上限。");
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
                result.error = i18n::tr("合并期间输入文件发生变化，请重新执行。");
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
        result.error = i18n::tr("文本行数超过合并上限。");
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
            result.error = i18n::tr("合并期间输入文件发生变化，请重新执行。");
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
