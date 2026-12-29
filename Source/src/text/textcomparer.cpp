#include "textcomparer.h"
#include "filecontentpipeline.h"
#include "textcomparer_internal.h"
#include "textmovedetect.h"
#include "textcodec.h"
#include "textlexer.h"
#include "i18n.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QRegularExpression>

#include <algorithm>
#include <deque>
#include <limits>
#include <utility>

namespace textcompare {

using detail::AlignPair;
using detail::CompiledReplacement;
using detail::SegmentReader;
using detail::TextSegment;
using detail::closenessPairs;
using detail::compileIgnorePatterns;
using detail::compileReplacementRules;
using detail::fillBuffer;
using detail::findResync;
using detail::isMinorOrphan;
using detail::kMaxAlignBytes;
using detail::kMaxAlignSegments;
using detail::histogramMatches;
using detail::myersMatches;
using detail::patienceMatches;
using detail::rawSegmentsDiffer;

TextDifference::TextDifference()
    : kind(Modified),
      lineA(0),
      lineB(0),
      insertionLineA(0),
      insertionLineB(0),
      offsetA(0),
      offsetB(0),
      minor(false),
      moved(false),
      movedModified(false),
      movedBlockId(0),
      movedPairLine(0)
{
}

InlineDifferenceRange::InlineDifferenceRange()
    : start(0), length(0)
{
}

InlineDifference::InlineDifference()
    : boundedFallback(false)
{
}

InlineAlignment::InlineAlignment()
    : truncated(false)
{
}

TextCompareOptions::TextCompareOptions()
    : ignoreWhitespace(false),
      ignoreLeadWs(false),
      ignoreInnerWs(false),
      ignoreTrailWs(false),
      ignoreCase(false),
      compareEol(false),
      ignoreComments(false),
      ignoreStrings(false),
      ignoreNumbers(false),
      ignoreIdentifiers(false),
      ignorePreprocessor(false),
      inlineDiffMode(InlineDiffMode::Word),
      orphansImportant(true),
      hideMinor(false),
      detectMovedBlocks(true),
      structuredFormat(StructuredFormat::None),
      alignMode(AlignMode::Standard),
      skewTolerance(2000),
      useCloseness(true),
      neverAlignDiffs(false),
      lookaheadLines(32),
      maxSegmentBytes(256ll * 1024ll),
      maxDifferences(10000),
      stopAfterMaxDifferences(true)
{
}

TextProgress::TextProgress()
    : sizeA(0),
      sizeB(0),
      bytesReadA(0),
      bytesReadB(0),
      differencesFound(0),
      minorFound(0)
{
}

TextCompareResult::TextCompareResult()
    : ok(false),
      canceled(false),
      equal(false),
      maxDifferencesReached(false)
{
}

QString differenceKindName(DifferenceKind kind)
{
    switch (kind) {
    case Modified:
        return i18n::tr("修改");
    case LeftOnly:
        return i18n::tr("仅左侧");
    case RightOnly:
        return i18n::tr("仅右侧");
    }
    return QString();
}

QString alignModeKey(AlignMode mode)
{
    switch (mode) {
    case AlignMode::Standard:
        return QStringLiteral("standard");
    case AlignMode::Myers:
        return QStringLiteral("myers");
    case AlignMode::Patience:
        return QStringLiteral("patience");
    case AlignMode::Unaligned:
        return QStringLiteral("unaligned");
    case AlignMode::Unsorted:
        return QStringLiteral("unsorted");
    }
    return QStringLiteral("standard");
}

AlignMode parseAlignMode(const QString& key, bool* ok)
{
    const QString lowered = key.trimmed().toLower();
    if (ok) *ok = true;
    if (lowered.isEmpty() || lowered == QLatin1String("standard")) {
        return AlignMode::Standard;
    }
    if (lowered == QLatin1String("myers")) {
        return AlignMode::Myers;
    }
    if (lowered == QLatin1String("patience")) {
        return AlignMode::Patience;
    }
    if (lowered == QLatin1String("unaligned")) {
        return AlignMode::Unaligned;
    }
    if (lowered == QLatin1String("unsorted")) {
        return AlignMode::Unsorted;
    }
    if (ok) *ok = false;
    return AlignMode::Standard;
}

QString alignModeLabel(AlignMode mode)
{
    switch (mode) {
    case AlignMode::Standard:
        return i18n::tr("标准对齐");
    case AlignMode::Myers:
        return i18n::tr("最小改动对齐");
    case AlignMode::Patience:
        return i18n::tr("结构块对齐");
    case AlignMode::Unaligned:
        return i18n::tr("不对齐");
    case AlignMode::Unsorted:
        return i18n::tr("忽略行序");
    }
    return i18n::tr("标准对齐");
}

bool manualAlignmentConflicts(const QVector<ManualAlignment>& existingList,
                              const ManualAlignment& alignment)
{
    const auto overlaps = [](quint64 fA, quint64 lA, quint64 fB, quint64 lB) {
        return fA != 0 && fB != 0 && fA <= lB && fB <= lA;
    };
    for (const ManualAlignment& existing : existingList) {
        if (overlaps(alignment.firstLineA, alignment.lastLineA, existing.firstLineA, existing.lastLineA)
            || overlaps(alignment.firstLineB, alignment.lastLineB, existing.firstLineB, existing.lastLineB)) {
            return true;
        }
        if (alignment.kind == ManualAlignment::AlignLines
            && existing.kind == ManualAlignment::AlignLines) {
            const bool beforeA = alignment.lastLineA < existing.firstLineA;
            const bool beforeB = alignment.lastLineB < existing.firstLineB;
            const bool afterA = alignment.firstLineA > existing.lastLineA;
            const bool afterB = alignment.firstLineB > existing.lastLineB;
            if ((beforeA && !beforeB) || (afterA && !afterB)) return true;
        }
    }
    return false;
}


static TextCompareResult compareTextReaders(SegmentReader& readerA,
                                            SegmentReader& readerB,
                                            quint64 sizeA,
                                            quint64 sizeB,
                                            const TextCompareOptions& options,
                                            CancelCallback shouldCancel,
                                            ProgressCallback onProgress)
{
    TextCompareResult result;
    if (options.lookaheadLines < 1 || options.lookaheadLines > 4096
        || options.skewTolerance < 1 || options.skewTolerance > 100000
        || options.maxSegmentBytes < 2 || options.maxSegmentBytes > 16ll * 1024ll * 1024ll
        || options.maxDifferences == 0) {
        result.error = i18n::tr("文本比较参数超出有效范围。");
        return result;
    }

    result.progress.sizeA = sizeA;
    result.progress.sizeB = sizeB;
    if (!readerA.open() || !readerB.open()) {
        result.error = readerA.failed() ? readerA.error() : readerB.error();
        return result;
    }

    QElapsedTimer progressTimer;
    const auto updateProgress = [&](bool force = false) {
        if (!force && progressTimer.isValid() && progressTimer.elapsed() < 50) {
            return;
        }
        progressTimer.start();
        result.progress.bytesReadA = readerA.bytesRead();
        result.progress.bytesReadB = readerB.bytesRead();
        if (onProgress) {
            onProgress(result.progress);
        }
    };
    const auto appendDifference = [&](DifferenceKind kind,
                                      const TextSegment* segmentA,
                                      const TextSegment* segmentB,
                                      quint64 insertionLineA,
                                      quint64 insertionLineB,
                                      bool minor = false) {
        if (!minor) {
            if (kind == LeftOnly && segmentA && isMinorOrphan(*segmentA, options)) {
                minor = true;
            } else if (kind == RightOnly && segmentB && isMinorOrphan(*segmentB, options)) {
                minor = true;
            }
        }
        if (minor && options.hideMinor) {
            return;
        }
        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            return;
        }
        ++result.progress.differencesFound;
        if (minor) {
            ++result.progress.minorFound;
        }
        if (static_cast<quint64>(result.differences.size()) < options.maxDifferences
            && result.differences.size() < (std::numeric_limits<int>::max)()) {
            TextDifference difference;
            difference.kind = kind;
            difference.insertionLineA = insertionLineA;
            difference.insertionLineB = insertionLineB;
            difference.minor = minor;
            if (segmentA) {
                difference.lineA = segmentA->lineNumber;
                difference.offsetA = segmentA->offset;
                difference.textA = segmentA->preview.isEmpty()
                    ? detail::segmentPreviewText(segmentA->rawBody) : segmentA->preview;
            }
            if (segmentB) {
                difference.lineB = segmentB->lineNumber;
                difference.offsetB = segmentB->offset;
                difference.textB = segmentB->preview.isEmpty()
                    ? detail::segmentPreviewText(segmentB->rawBody) : segmentB->preview;
            }
            result.differences.append(difference);
        }
        if (result.progress.differencesFound >= options.maxDifferences) {
            result.maxDifferencesReached = true;
        }
    };

    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        updateProgress();
        return result;
    }

    // Mode 1: Unaligned (strict 1-to-1 streaming, O(1) memory even for 100+ GB files)
    if (options.alignMode == AlignMode::Unaligned) {
        while (true) {
            if (shouldCancel && shouldCancel()) {
                result.canceled = true;
                updateProgress();
                return result;
            }
            TextSegment segA;
            TextSegment segB;
            const bool hasA = readerA.read(&segA);
            const bool hasB = readerB.read(&segB);
            if (readerA.failed() || readerB.failed()) {
                result.error = readerA.failed() ? readerA.error() : readerB.error();
                updateProgress();
                return result;
            }
            updateProgress();
            if (!hasA && !hasB) break;
            if (hasA && hasB) {
                if (segA.normalized != segB.normalized) {
                    if (options.neverAlignDiffs) {
                        appendDifference(LeftOnly, &segA, 0, 0, segB.lineNumber);
                        appendDifference(RightOnly, 0, &segB, 0, 0);
                    } else {
                        appendDifference(Modified, &segA, &segB, 0, 0);
                    }
                } else if (!options.hideMinor && rawSegmentsDiffer(segA, segB, options)) {
                    appendDifference(Modified, &segA, &segB, 0, 0, true);
                }
            } else if (hasA) {
                appendDifference(LeftOnly, &segA, 0, 0, 0);
            } else {
                appendDifference(RightOnly, 0, &segB, 0, 0);
            }
            if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
                updateProgress();
                result.equal = false;
                result.ok = true;
                return result;
            }
        }
        updateProgress(true);
        if (!options.manualAlignments.isEmpty()) {
            result.notice = i18n::tr("当前为逐行不对齐模式，手动行对齐规则未生效。");
        }
        result.equal = result.progress.differencesFound == 0;
        result.ok = true;
        return result;
    }

    QVector<TextSegment> left;
    QVector<TextSegment> right;
    bool useWholeFileAlign = (sizeA + sizeB <= kMaxAlignBytes);

    // Mode 2: Bounded whole-file alignment (Standard / Myers O(ND) / Patience Diff)
    if (useWholeFileAlign) {
        bool overflowed = false;
        int readTick = 0;
        while (true) {
            if ((++readTick & 1023) == 0 && shouldCancel && shouldCancel()) {
                result.canceled = true;
                updateProgress();
                return result;
            }
            TextSegment segA;
            const bool hasA = readerA.read(&segA);
            if (readerA.failed()) {
                result.error = readerA.error();
                updateProgress();
                return result;
            }
            if (!hasA) break;
            left.append(segA);
            if (left.size() > kMaxAlignSegments) {
                overflowed = true;
                break;
            }
        }
        if (!overflowed) {
            while (true) {
                if ((++readTick & 1023) == 0 && shouldCancel && shouldCancel()) {
                    result.canceled = true;
                    updateProgress();
                    return result;
                }
                TextSegment segB;
                const bool hasB = readerB.read(&segB);
                if (readerB.failed()) {
                    result.error = readerB.error();
                    updateProgress();
                    return result;
                }
                if (!hasB) break;
                right.append(segB);
                if (right.size() > kMaxAlignSegments) {
                    overflowed = true;
                    break;
                }
            }
        }
        if (!overflowed) {
            updateProgress(true);
            const auto shouldStopEarly = [&]() {
                return result.maxDifferencesReached && options.stopAfterMaxDifferences;
            };
            if (options.alignMode == AlignMode::Unsorted) {
                bool canceled = false;
                detail::compareUnsortedSegments(left, right, options, shouldCancel,
                                                shouldStopEarly, &canceled, appendDifference);
                if (canceled) {
                    result.canceled = true;
                    updateProgress();
                    return result;
                }
                if (!options.manualAlignments.isEmpty()) {
                    result.notice = i18n::tr("当前为忽略行序模式，手动行对齐规则未生效。");
                }
                updateProgress(true);
                result.equal = result.progress.differencesFound == 0;
                result.ok = true;
                return result;
            }
            QVector<ManualAlignment> alignAnchors;
            QVector<bool> isolatedA;
            QVector<bool> isolatedB;
            int skippedManual = 0;
            if (!options.manualAlignments.isEmpty()) {
                QVector<ManualAlignment> accepted;
                for (const ManualAlignment& a : options.manualAlignments) {
                    bool validRange = false;
                    if (a.kind == ManualAlignment::AlignLines) {
                        validRange = (a.firstLineA >= 1 && a.lastLineA >= a.firstLineA
                                      && a.lastLineA <= static_cast<quint64>(left.size())
                                      && a.firstLineB >= 1 && a.lastLineB >= a.firstLineB
                                      && a.lastLineB <= static_cast<quint64>(right.size()));
                    } else if (a.kind == ManualAlignment::IsolateLeftLines) {
                        validRange = (a.firstLineA >= 1 && a.lastLineA >= a.firstLineA
                                      && a.lastLineA <= static_cast<quint64>(left.size()));
                    } else if (a.kind == ManualAlignment::IsolateRightLines) {
                        validRange = (a.firstLineB >= 1 && a.lastLineB >= a.firstLineB
                                      && a.lastLineB <= static_cast<quint64>(right.size()));
                    }
                    if (!validRange || manualAlignmentConflicts(accepted, a)) {
                        ++skippedManual;
                        continue;
                    }
                    accepted.append(a);
                    if (a.kind == ManualAlignment::AlignLines) {
                        alignAnchors.append(a);
                    } else if (a.kind == ManualAlignment::IsolateLeftLines) {
                        if (isolatedA.isEmpty()) isolatedA.fill(false, left.size());
                        for (quint64 ln = a.firstLineA; ln <= a.lastLineA; ++ln) {
                            isolatedA[static_cast<int>(ln - 1)] = true;
                        }
                    } else if (a.kind == ManualAlignment::IsolateRightLines) {
                        if (isolatedB.isEmpty()) isolatedB.fill(false, right.size());
                        for (quint64 ln = a.firstLineB; ln <= a.lastLineB; ++ln) {
                            isolatedB[static_cast<int>(ln - 1)] = true;
                        }
                    }
                }
                std::sort(alignAnchors.begin(), alignAnchors.end(),
                          [](const ManualAlignment& x, const ManualAlignment& y) {
                              return x.firstLineA != y.firstLineA
                                  ? x.firstLineA < y.firstLineA : x.firstLineB < y.firstLineB;
                          });
                if (skippedManual > 0) {
                    result.notice = i18n::tr("已忽略 %1 条超出范围或冲突的手动对齐规则。").arg(skippedManual);
                }
            }

            const QVector<bool>* isoAPtr = isolatedA.isEmpty() ? nullptr : &isolatedA;
            const QVector<bool>* isoBPtr = isolatedB.isEmpty() ? nullptr : &isolatedB;
            bool canceled = false;
            int posA = 0;
            int posB = 0;
            for (const ManualAlignment& anchor : std::as_const(alignAnchors)) {
                const int la0 = static_cast<int>(anchor.firstLineA - 1);
                const int la1 = static_cast<int>(anchor.lastLineA);
                const int lb0 = static_cast<int>(anchor.firstLineB - 1);
                const int lb1 = static_cast<int>(anchor.lastLineB);
                detail::compareSegmentRange(left, posA, la0, right, posB, lb0,
                                            isoAPtr, isoBPtr, options, shouldCancel,
                                            shouldStopEarly, &canceled, appendDifference);
                if (canceled) {
                    result.canceled = true;
                    updateProgress();
                    return result;
                }
                if (shouldStopEarly()) {
                    updateProgress();
                    result.equal = false;
                    result.ok = true;
                    return result;
                }
                const int lenA = la1 - la0;
                const int lenB = lb1 - lb0;
                const int paired = qMin(lenA, lenB);
                for (int k = 0; k < paired; ++k) {
                    const TextSegment& sA = left.at(la0 + k);
                    const TextSegment& sB = right.at(lb0 + k);
                    if (sA.normalized == sB.normalized) {
                        if (!options.hideMinor && rawSegmentsDiffer(sA, sB, options)) {
                            appendDifference(Modified, &sA, &sB, 0, 0, true);
                        }
                    } else {
                        appendDifference(Modified, &sA, &sB, 0, 0, false);
                    }
                }
                const quint64 nextLineA = la1 < left.size() ? left.at(la1).lineNumber : 0;
                const quint64 nextLineB = lb1 < right.size() ? right.at(lb1).lineNumber : 0;
                for (int k = paired; k < lenA; ++k) {
                    appendDifference(LeftOnly, &left.at(la0 + k), 0, 0, nextLineB, false);
                }
                for (int k = paired; k < lenB; ++k) {
                    appendDifference(RightOnly, 0, &right.at(lb0 + k), nextLineA, 0, false);
                }
                if (shouldStopEarly()) {
                    updateProgress();
                    result.equal = false;
                    result.ok = true;
                    return result;
                }
                posA = la1;
                posB = lb1;
            }
            detail::compareSegmentRange(left, posA, left.size(), right, posB, right.size(),
                                        isoAPtr, isoBPtr, options, shouldCancel,
                                        shouldStopEarly, &canceled, appendDifference);
            if (canceled) {
                result.canceled = true;
                updateProgress();
                return result;
            }
            if (shouldStopEarly()) {
                updateProgress();
                result.equal = false;
                result.ok = true;
                return result;
            }
            if (options.detectMovedBlocks) {
                annotateMovedBlocks(&result.differences, options, shouldCancel);
            }
            updateProgress(true);
            result.equal = result.progress.differencesFound == 0;
            result.ok = true;
            return result;
        }
    }

    // Mode 3: Bounded streaming lookahead fallback (> 64 MiB or > 500k lines)
    std::deque<TextSegment> qLeft;
    std::deque<TextSegment> qRight;
    for (int i = 0; i < left.size(); ++i) qLeft.push_back(std::move(left[i]));
    for (int i = 0; i < right.size(); ++i) qRight.push_back(std::move(right[i]));
    left.clear();
    right.clear();
    const int bufferSize = options.lookaheadLines + 1;
    while (true) {
        if (shouldCancel && shouldCancel()) {
            result.canceled = true;
            updateProgress();
            return result;
        }
        fillBuffer(&qLeft, &readerA, bufferSize);
        fillBuffer(&qRight, &readerB, bufferSize);
        if (readerA.failed() || readerB.failed()) {
            result.error = readerA.failed() ? readerA.error() : readerB.error();
            updateProgress();
            return result;
        }
        updateProgress();

        if (qLeft.empty() && qRight.empty()) {
            break;
        }
        if (qLeft.empty()) {
            appendDifference(RightOnly, 0, &qRight.front(), 0, 0);
            qRight.pop_front();
        } else if (qRight.empty()) {
            appendDifference(LeftOnly, &qLeft.front(), 0, 0, 0);
            qLeft.pop_front();
        } else if (qLeft.front().normalized == qRight.front().normalized) {
            if (!options.hideMinor && rawSegmentsDiffer(qLeft.front(), qRight.front(), options)) {
                appendDifference(Modified, &qLeft.front(), &qRight.front(), 0, 0, true);
            }
            qLeft.pop_front();
            qRight.pop_front();
        } else {
            int leftIndex = -1;
            int rightIndex = -1;
            if (findResync(qLeft, qRight, &leftIndex, &rightIndex)) {
                if (options.neverAlignDiffs) {
                    const quint64 gapStartB = qRight.front().lineNumber;
                    for (int i = 0; i < leftIndex; ++i) {
                        appendDifference(LeftOnly, &qLeft[i], 0, 0, gapStartB);
                    }
                    for (int i = 0; i < rightIndex; ++i) {
                        appendDifference(RightOnly, 0, &qRight[i],
                                         qLeft[leftIndex].lineNumber, 0);
                    }
                } else {
                    const int paired = qMin(leftIndex, rightIndex);
                    for (int i = 0; i < paired; ++i) {
                        appendDifference(Modified, &qLeft[i], &qRight[i], 0, 0);
                    }
                    for (int i = paired; i < leftIndex; ++i) {
                        appendDifference(LeftOnly, &qLeft[i], 0, 0,
                                         qRight[rightIndex].lineNumber);
                    }
                    for (int i = paired; i < rightIndex; ++i) {
                        appendDifference(RightOnly, 0, &qRight[i],
                                         qLeft[leftIndex].lineNumber, 0);
                    }
                }
                qLeft.erase(qLeft.begin(), qLeft.begin() + leftIndex);
                qRight.erase(qRight.begin(), qRight.begin() + rightIndex);
            } else {
                if (options.neverAlignDiffs) {
                    appendDifference(LeftOnly, &qLeft.front(), 0, 0, qRight.front().lineNumber);
                    appendDifference(RightOnly, 0, &qRight.front(), 0, 0);
                } else {
                    appendDifference(Modified, &qLeft.front(), &qRight.front(), 0, 0);
                }
                qLeft.pop_front();
                qRight.pop_front();
            }
        }

        if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
            updateProgress();
            result.equal = false;
            result.ok = true;
            return result;
        }
    }

    if (options.detectMovedBlocks) {
        annotateMovedBlocks(&result.differences, options, shouldCancel);
    }
    if (options.alignMode == AlignMode::Unsorted) {
        result.notice = i18n::tr("当前文件超过忽略行序内存上限，已切换至大文件顺序比较模式。");
    } else if (!options.manualAlignments.isEmpty()) {
        result.notice = i18n::tr("当前文件过大，已切换至大文件快速比较模式，手动行对齐规则未生效。");
    }

    updateProgress(true);
    result.equal = result.progress.differencesFound == 0;
    result.ok = true;
    return result;
}

TextCompareResult compareTextFiles(const QString& pathA,
                                   const QString& pathB,
                                   const TextCompareOptions& options,
                                   CancelCallback shouldCancel,
                                   ProgressCallback onProgress)
{
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    if (!infoA.exists() || !infoA.isFile() || infoA.size() < 0
        || !infoB.exists() || !infoB.isFile() || infoB.size() < 0) {
        TextCompareResult result;
        result.error = i18n::tr("左侧或右侧文本文件不存在。");
        return result;
    }
    if (isDocumentTextPath(pathA) || isDocumentTextPath(pathB)) {
        contentpipeline::ExtractOptions optsA;
        optsA.allowExternalConverter = true;
        optsA.allowDocumentExtract = true;
        optsA.allowStructuredNormalize = false;
        optsA.encodingOverride = options.leftEncodingOverride;
        optsA.maxBytes = 64ll * 1024ll * 1024ll;
        const auto extA = contentpipeline::extractFileContent(pathA, optsA, shouldCancel);
        if (extA.canceled) {
            TextCompareResult res;
            res.canceled = true;
            return res;
        }
        if (!extA.ok) {
            TextCompareResult res;
            res.error = extA.error;
            return res;
        }
        contentpipeline::ExtractOptions optsB = optsA;
        optsB.encodingOverride = options.rightEncodingOverride;
        const auto extB = contentpipeline::extractFileContent(pathB, optsB, shouldCancel);
        if (extB.canceled) {
            TextCompareResult res;
            res.canceled = true;
            return res;
        }
        if (!extB.ok) {
            TextCompareResult res;
            res.error = extB.error;
            return res;
        }
        return compareTextContents(extA.text, extB.text, options, shouldCancel, onProgress);
    }
    if (options.structuredFormat != StructuredFormat::None) {
        StructuredFormat effFormat = options.structuredFormat;
        if (effFormat == StructuredFormat::Auto) {
            effFormat = detectStructuredFormat(pathA);
            if (effFormat == StructuredFormat::None) effFormat = detectStructuredFormat(pathB);
        }
        if (effFormat != StructuredFormat::None) {
            constexpr qint64 kMaxStructuredFileBytes = 16ll * 1024ll * 1024ll;
            if (infoA.size() <= kMaxStructuredFileBytes && infoB.size() <= kMaxStructuredFileBytes) {
                contentpipeline::ExtractOptions sOptsA;
                sOptsA.allowExternalConverter = false;
                sOptsA.allowDocumentExtract = false;
                sOptsA.allowStructuredNormalize = false;
                sOptsA.encodingOverride = options.leftEncodingOverride;
                sOptsA.maxBytes = kMaxStructuredFileBytes;
                contentpipeline::ExtractOptions sOptsB = sOptsA;
                sOptsB.encodingOverride = options.rightEncodingOverride;
                const auto extA = contentpipeline::extractFileContent(pathA, sOptsA, shouldCancel);
                const auto extB = contentpipeline::extractFileContent(pathB, sOptsB, shouldCancel);
                if (extA.ok && extB.ok) {
                    TextCompareOptions effectiveOpts = options;
                    effectiveOpts.structuredFormat = effFormat;
                    if (effectiveOpts.languageHintPath.isEmpty()) {
                        effectiveOpts.languageHintPath =
                            textlexer::detectLanguage(pathA) != textlexer::Language::Plain
                                ? pathA : pathB;
                    }
                    return compareTextContents(extA.text, extB.text, effectiveOpts, shouldCancel, onProgress);
                }
            } else {
                TextCompareOptions rawOpts = options;
                rawOpts.structuredFormat = StructuredFormat::None;
                TextCompareResult res = compareTextFiles(pathA, pathB, rawOpts, shouldCancel, onProgress);
                res.notice = i18n::tr("文件超过 16 MiB，已回退为原始文本比较");
                return res;
            }
        }
    }
    QVector<QRegularExpression> ignoreRegexes;
    QString regexError;
    if (!compileIgnorePatterns(options.ignorePatterns, &ignoreRegexes, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    QVector<CompiledReplacement> replacementRules;
    if (!compileReplacementRules(options.replacementRules, &replacementRules, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    textlexer::Language lang = textlexer::detectLanguage(pathA);
    if (lang == textlexer::Language::Plain) {
        lang = textlexer::detectLanguage(pathB);
    }
    SegmentReader readerA(pathA, i18n::tr("左侧文件"), options, ignoreRegexes, replacementRules, lang,
                          options.leftEncodingOverride);
    SegmentReader readerB(pathB, i18n::tr("右侧文件"), options, ignoreRegexes, replacementRules, lang,
                          options.rightEncodingOverride);
    return compareTextReaders(readerA, readerB,
                              static_cast<quint64>(infoA.size()),
                              static_cast<quint64>(infoB.size()),
                              options, shouldCancel, onProgress);
}

TextCompareResult compareTextContents(const QString& textA,
                                      const QString& textB,
                                      const TextCompareOptions& options,
                                      CancelCallback shouldCancel,
                                      ProgressCallback onProgress)
{
    QVector<QRegularExpression> ignoreRegexes;
    QString regexError;
    if (!compileIgnorePatterns(options.ignorePatterns, &ignoreRegexes, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    QVector<CompiledReplacement> replacementRules;
    if (!compileReplacementRules(options.replacementRules, &replacementRules, &regexError)) {
        TextCompareResult result;
        result.error = regexError;
        return result;
    }
    QString effectiveA = textA;
    QString effectiveB = textB;
    QString structuredNotice;
    if (options.structuredFormat != StructuredFormat::None
        && options.structuredFormat != StructuredFormat::Auto) {
        QString fmtA;
        QString warnA;
        if (preprocessStructuredText(textA, options.structuredFormat, &fmtA, &warnA)) {
            effectiveA = fmtA;
        } else if (!warnA.isEmpty()) {
            structuredNotice = i18n::tr("左侧") + warnA;
        }
        QString fmtB;
        QString warnB;
        if (preprocessStructuredText(textB, options.structuredFormat, &fmtB, &warnB)) {
            effectiveB = fmtB;
        } else if (!warnB.isEmpty()) {
            if (!structuredNotice.isEmpty()) structuredNotice.append(i18n::tr("；"));
            structuredNotice.append(i18n::tr("右侧") + warnB);
        }
    }
    const QByteArray dataA = effectiveA.toUtf8();
    const QByteArray dataB = effectiveB.toUtf8();
    const textlexer::Language lang = textlexer::detectLanguage(options.languageHintPath);
    SegmentReader readerA(dataA, i18n::tr("左侧未保存文本"), options, ignoreRegexes, replacementRules, lang);
    SegmentReader readerB(dataB, i18n::tr("右侧未保存文本"), options, ignoreRegexes, replacementRules, lang);
    TextCompareResult res = compareTextReaders(readerA, readerB,
                                               static_cast<quint64>(dataA.size()),
                                               static_cast<quint64>(dataB.size()),
                                               options, shouldCancel, onProgress);
    if (!structuredNotice.isEmpty()) res.notice = structuredNotice;
    return res;
}

} // namespace textcompare
