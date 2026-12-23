#include "textcomparer.h"
#include "textcomparer_internal.h"
#include "textmovedetect.h"
#include "textcodec.h"
#include "textlexer.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QRegularExpression>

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
using detail::myersMatches;
using detail::patienceMatches;
using detail::rawSegmentsDiffer;
using detail::text;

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
        return text("修改");
    case LeftOnly:
        return text("仅左侧");
    case RightOnly:
        return text("仅右侧");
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
    }
    return QStringLiteral("standard");
}

AlignMode parseAlignMode(const QString& key, bool* ok)
{
    const QString lowered = key.trimmed().toLower();
    if (ok) *ok = true;
    if (lowered.isEmpty() || lowered == QLatin1String("standard")
        || lowered == QLatin1String("smart")) {
        return AlignMode::Standard;
    }
    if (lowered == QLatin1String("myers") || lowered == QLatin1String("quick")) {
        return AlignMode::Myers;
    }
    if (lowered == QLatin1String("patience")) {
        return AlignMode::Patience;
    }
    if (lowered == QLatin1String("unaligned") || lowered == QLatin1String("none")) {
        return AlignMode::Unaligned;
    }
    if (ok) *ok = false;
    return AlignMode::Standard;
}

QString alignModeLabel(AlignMode mode)
{
    switch (mode) {
    case AlignMode::Standard:
        return text("标准对齐");
    case AlignMode::Myers:
        return text("Myers O(ND)");
    case AlignMode::Patience:
        return text("Patience Diff");
    case AlignMode::Unaligned:
        return text("不对齐");
    }
    return text("标准对齐");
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
        result.error = text("文本比较参数超出有效范围。");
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
            const int maxSteps = qBound(256, options.skewTolerance * 2, 100000);
            bool canceled = false;
            QVector<AlignPair> matches;
            if (options.alignMode == AlignMode::Patience) {
                patienceMatches(left, 0, left.size(), right, 0, right.size(),
                                maxSteps, shouldCancel, &canceled, &matches);
            } else {
                myersMatches(left, 0, left.size(), right, 0, right.size(),
                             maxSteps, shouldCancel, &canceled, &matches);
            }
            if (canceled) {
                result.canceled = true;
                updateProgress();
                return result;
            }

            const auto emitPlainGap = [&](int ga0, int ga1, int gb0, int gb1,
                                          quint64 nextLineA, quint64 nextLineB) {
                if (options.neverAlignDiffs) {
                    const quint64 gapStartB = gb0 < right.size()
                        ? right.at(gb0).lineNumber : nextLineB;
                    for (int i = ga0; i < ga1; ++i) {
                        appendDifference(LeftOnly, &left.at(i), 0, 0, gapStartB);
                    }
                    for (int j = gb0; j < gb1; ++j) {
                        appendDifference(RightOnly, 0, &right.at(j), nextLineA, 0);
                    }
                    return;
                }
                const int lenA = ga1 - ga0;
                const int lenB = gb1 - gb0;
                const int paired = qMin(lenA, lenB);
                for (int k = 0; k < paired; ++k) {
                    appendDifference(Modified, &left.at(ga0 + k), &right.at(gb0 + k), 0, 0);
                }
                for (int k = paired; k < lenA; ++k) {
                    appendDifference(LeftOnly, &left.at(ga0 + k), 0, 0, nextLineB);
                }
                for (int k = paired; k < lenB; ++k) {
                    appendDifference(RightOnly, 0, &right.at(gb0 + k), nextLineA, 0);
                }
            };

            const auto emitGap = [&](int ga0, int ga1, int gb0, int gb1) {
                if (ga0 >= ga1 && gb0 >= gb1) return;
                const quint64 nextLineA = ga1 < left.size() ? left.at(ga1).lineNumber : 0;
                const quint64 nextLineB = gb1 < right.size() ? right.at(gb1).lineNumber : 0;
                const int lenA = ga1 - ga0;
                const int lenB = gb1 - gb0;
                if (!options.neverAlignDiffs
                    && options.alignMode == AlignMode::Standard
                    && options.useCloseness
                    && lenA > 0 && lenB > 0
                    && (lenA > 1 || lenB > 1)
                    && static_cast<qint64>(lenA) * static_cast<qint64>(lenB) <= 4096) {
                    const QVector<AlignPair> close = closenessPairs(
                        left, ga0, ga1, right, gb0, gb1);
                    if (!close.isEmpty()) {
                        int subA = ga0;
                        int subB = gb0;
                        for (const AlignPair& pair : close) {
                            const quint64 subNextA = left.at(pair.a).lineNumber;
                            const quint64 subNextB = right.at(pair.b).lineNumber;
                            emitPlainGap(subA, pair.a, subB, pair.b, subNextA, subNextB);
                            appendDifference(Modified, &left.at(pair.a), &right.at(pair.b), 0, 0);
                            subA = pair.a + 1;
                            subB = pair.b + 1;
                        }
                        emitPlainGap(subA, ga1, subB, gb1, nextLineA, nextLineB);
                        return;
                    }
                }
                emitPlainGap(ga0, ga1, gb0, gb1, nextLineA, nextLineB);
            };

            int curA = 0;
            int curB = 0;
            for (const AlignPair& m : matches) {
                emitGap(curA, m.a, curB, m.b);
                if (!options.hideMinor
                    && rawSegmentsDiffer(left.at(m.a), right.at(m.b), options)) {
                    appendDifference(Modified, &left.at(m.a), &right.at(m.b), 0, 0, true);
                }
                if (result.maxDifferencesReached && options.stopAfterMaxDifferences) {
                    updateProgress();
                    result.equal = false;
                    result.ok = true;
                    return result;
                }
                curA = m.a + 1;
                curB = m.b + 1;
            }
            emitGap(curA, left.size(), curB, right.size());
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
        result.error = text("左侧或右侧文本文件不存在。");
        return result;
    }
    const auto decodeFileWithOverride = [](const QString& path,
                                           const QString& overrideEnc,
                                           qint64 maxBytes,
                                           QString* out,
                                           QString* err) -> bool {
        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isFile() || fi.size() > maxBytes) {
            if (err) *err = text("文件不存在或超过内存读取上限：") + path;
            return false;
        }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            if (err) *err = text("无法读取文件：") + path;
            return false;
        }
        const QByteArray raw = f.read(maxBytes);
        textcodec::Encoding forced = textcodec::Encoding::Utf8;
        if (!overrideEnc.trimmed().isEmpty() && textcodec::parseEncodingName(overrideEnc, &forced)) {
            return textcodec::decodeBytesWithEncoding(raw, forced, out, nullptr, err);
        }
        if (textcodec::decodeBytes(raw, out, nullptr, nullptr, nullptr)) return true;
        *out = textcodec::decodePreview(raw, false);
        return true;
    };
    if (isDocumentTextPath(pathA) || isDocumentTextPath(pathB)) {
        constexpr qint64 kMaxDocSideBytes = 64ll * 1024ll * 1024ll;
        QString docA;
        QString docB;
        QString docErr;
        if (isDocumentTextPath(pathA)) {
            if (!extractDocumentText(pathA, &docA, &docErr)) {
                TextCompareResult res;
                res.error = docErr;
                return res;
            }
        } else if (!decodeFileWithOverride(pathA, options.leftEncodingOverride, kMaxDocSideBytes, &docA, &docErr)) {
            TextCompareResult res;
            res.error = docErr;
            return res;
        }
        if (isDocumentTextPath(pathB)) {
            if (!extractDocumentText(pathB, &docB, &docErr)) {
                TextCompareResult res;
                res.error = docErr;
                return res;
            }
        } else if (!decodeFileWithOverride(pathB, options.rightEncodingOverride, kMaxDocSideBytes, &docB, &docErr)) {
            TextCompareResult res;
            res.error = docErr;
            return res;
        }
        return compareTextContents(docA, docB, options, shouldCancel, onProgress);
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
                QString rawA;
                QString rawB;
                if (decodeFileWithOverride(pathA, options.leftEncodingOverride, kMaxStructuredFileBytes, &rawA, nullptr)
                    && decodeFileWithOverride(pathB, options.rightEncodingOverride, kMaxStructuredFileBytes, &rawB, nullptr)) {
                    TextCompareOptions effectiveOpts = options;
                    effectiveOpts.structuredFormat = effFormat;
                    if (effectiveOpts.languageHintPath.isEmpty()) {
                        effectiveOpts.languageHintPath =
                            textlexer::detectLanguage(pathA) != textlexer::Language::Plain
                                ? pathA : pathB;
                    }
                    return compareTextContents(rawA, rawB, effectiveOpts, shouldCancel, onProgress);
                }
            } else {
                TextCompareOptions rawOpts = options;
                rawOpts.structuredFormat = StructuredFormat::None;
                TextCompareResult res = compareTextFiles(pathA, pathB, rawOpts, shouldCancel, onProgress);
                res.notice = text("文件超过 16 MiB，已回退为原始文本比较");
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
    SegmentReader readerA(pathA, text("左侧文件"), options, ignoreRegexes, replacementRules, lang,
                          options.leftEncodingOverride);
    SegmentReader readerB(pathB, text("右侧文件"), options, ignoreRegexes, replacementRules, lang,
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
            structuredNotice = text("左侧") + warnA;
        }
        QString fmtB;
        QString warnB;
        if (preprocessStructuredText(textB, options.structuredFormat, &fmtB, &warnB)) {
            effectiveB = fmtB;
        } else if (!warnB.isEmpty()) {
            if (!structuredNotice.isEmpty()) structuredNotice.append(text("；"));
            structuredNotice.append(text("右侧") + warnB);
        }
    }
    const QByteArray dataA = effectiveA.toUtf8();
    const QByteArray dataB = effectiveB.toUtf8();
    const textlexer::Language lang = textlexer::detectLanguage(options.languageHintPath);
    SegmentReader readerA(dataA, text("左侧未保存文本"), options, ignoreRegexes, replacementRules, lang);
    SegmentReader readerB(dataB, text("右侧未保存文本"), options, ignoreRegexes, replacementRules, lang);
    TextCompareResult res = compareTextReaders(readerA, readerB,
                                               static_cast<quint64>(dataA.size()),
                                               static_cast<quint64>(dataB.size()),
                                               options, shouldCancel, onProgress);
    if (!structuredNotice.isEmpty()) res.notice = structuredNotice;
    return res;
}

} // namespace textcompare
