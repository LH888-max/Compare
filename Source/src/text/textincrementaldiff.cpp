#include "textincrementaldiff.h"
#include "textcomparer_internal.h"
#include "textmovedetect.h"

#include <QHash>

#include <algorithm>
#include <limits>
#include <utility>

namespace textcompare {
namespace {

constexpr int kAnchorRunLength = 8;
constexpr int kMaxEditLines = 2000;
constexpr int kMaxWindowTotalLines = 8192;

bool optionsCompatibleForIncremental(const TextCompareOptions& a, const TextCompareOptions& b)
{
    return a.ignoreWhitespace == b.ignoreWhitespace
        && a.ignoreLeadWs == b.ignoreLeadWs
        && a.ignoreInnerWs == b.ignoreInnerWs
        && a.ignoreTrailWs == b.ignoreTrailWs
        && a.ignoreCase == b.ignoreCase
        && a.compareEol == b.compareEol
        && a.ignoreComments == b.ignoreComments
        && a.ignoreStrings == b.ignoreStrings
        && a.ignoreNumbers == b.ignoreNumbers
        && a.ignoreIdentifiers == b.ignoreIdentifiers
        && a.ignorePreprocessor == b.ignorePreprocessor
        && a.orphansImportant == b.orphansImportant
        && a.hideMinor == b.hideMinor
        && a.ignorePatterns == b.ignorePatterns
        && a.replacementRules == b.replacementRules
        && a.detectMovedBlocks == b.detectMovedBlocks
        && a.structuredFormat == b.structuredFormat
        && a.alignMode == b.alignMode
        && a.skewTolerance == b.skewTolerance
        && a.useCloseness == b.useCloseness
        && a.neverAlignDiffs == b.neverAlignDiffs
        && a.maxDifferences == b.maxDifferences
        && a.stopAfterMaxDifferences == b.stopAfterMaxDifferences
        && a.languageHintPath == b.languageHintPath
        && a.manualAlignments == b.manualAlignments;
}

bool usesLexState(const TextCompareOptions& o)
{
    return o.ignoreComments || o.ignoreStrings || o.ignoreNumbers
        || o.ignoreIdentifiers || o.ignorePreprocessor;
}

bool optionsEligible(const TextCompareOptions& o)
{
    if (o.structuredFormat != StructuredFormat::None) return false;
    if (o.alignMode == AlignMode::Unaligned || o.alignMode == AlignMode::Unsorted) return false;
    if (!o.manualAlignments.isEmpty()) return false;
    if (o.compareEol) return false;
    if (o.maxDifferences == 0) return false;
    return true;
}

bool splitIntoSegments(const QByteArray& utf8,
                       const TextCompareOptions& options,
                       const QVector<QRegularExpression>& ignoreRegexes,
                       const QVector<detail::CompiledReplacement>& replacementRules,
                       textlexer::Language language,
                       QVector<detail::TextSegment>* outSegs,
                       QVector<textlexer::LexState>* outEndStates)
{
    outSegs->clear();
    outEndStates->clear();
    if (utf8.isEmpty()) return true;

    const bool trackLex = usesLexState(options);
    textlexer::LexState lexState = textlexer::LexState::Normal;
    quint64 lineNum = 1;
    int pos = 0;
    const int n = utf8.size();
    while (pos < n) {
        const int lineStart = pos;
        int bodyEnd = pos;
        while (bodyEnd < n && utf8.at(bodyEnd) != '\n' && utf8.at(bodyEnd) != '\r') {
            ++bodyEnd;
        }
        int eolEnd = bodyEnd;
        if (eolEnd < n) {
            if (utf8.at(eolEnd) == '\r') {
                ++eolEnd;
                if (eolEnd < n && utf8.at(eolEnd) == '\n') ++eolEnd;
            } else if (utf8.at(eolEnd) == '\n') {
                ++eolEnd;
            }
        }
        if (eolEnd - lineStart > options.maxSegmentBytes) {
            outSegs->clear();
            outEndStates->clear();
            return false;
        }
        detail::TextSegment seg;
        seg.lineNumber = lineNum++;
        seg.offset = static_cast<quint64>(lineStart);
        seg.rawBody = utf8.mid(lineStart, bodyEnd - lineStart);
        seg.rawEol = utf8.mid(bodyEnd, eolEnd - bodyEnd);
        seg.normalized = detail::normalizeSegmentLine(
            seg.rawBody, seg.rawEol, options, ignoreRegexes, replacementRules,
            language, &lexState);
        outSegs->append(std::move(seg));
        if (trackLex) {
            outEndStates->append(lexState);
        }
        pos = eolEnd;
    }
    return true;
}

bool rebuildMatchArrays(const QVector<detail::TextSegment>& leftSegs,
                        const QVector<detail::TextSegment>& rightSegs,
                        const QVector<TextDifference>& diffs,
                        QVector<int>* leftToRight,
                        QVector<int>* rightToLeft)
{
    const int leftCount = leftSegs.size();
    const int rightCount = rightSegs.size();
    leftToRight->fill(-1, leftCount);
    rightToLeft->fill(-1, rightCount);

    QVector<bool> diffLeft(leftCount, false);
    QVector<bool> diffRight(rightCount, false);
    for (const TextDifference& d : diffs) {
        if (d.lineA >= 1 && d.lineA <= static_cast<quint64>(leftCount)) {
            diffLeft[static_cast<int>(d.lineA - 1)] = true;
        }
        if (d.lineB >= 1 && d.lineB <= static_cast<quint64>(rightCount)) {
            diffRight[static_cast<int>(d.lineB - 1)] = true;
        }
    }

    int i = 0;
    int j = 0;
    while (i < leftCount && j < rightCount) {
        if (diffLeft.at(i)) { ++i; continue; }
        if (diffRight.at(j)) { ++j; continue; }
        if (leftSegs.at(i).normalized != rightSegs.at(j).normalized) {
            // Suppressed minor orphan or desynchronized baseline -> decline incremental path
            return false;
        }
        (*leftToRight)[i] = j;
        (*rightToLeft)[j] = i;
        ++i;
        ++j;
    }
    while (i < leftCount && diffLeft.at(i)) ++i;
    while (j < rightCount && diffRight.at(j)) ++j;
    return (i == leftCount && j == rightCount);
}

bool isValidStrictAnchorRun(const QVector<int>& sideToPeer,
                            int startIdx,
                            int len,
                            int sideCount,
                            int peerCount)
{
    if (startIdx < 0 || startIdx + len > sideCount) return false;
    const int firstPeer = sideToPeer.at(startIdx);
    if (firstPeer < 0 || firstPeer + len > peerCount) return false;
    for (int k = 0; k < len; ++k) {
        if (sideToPeer.at(startIdx + k) != firstPeer + k) return false;
    }
    return true;
}

bool findPreAnchor(const QVector<int>& sideToPeer,
                   int editStart,
                   int sideCount,
                   int peerCount,
                   int* winSide0,
                   int* winPeer0)
{
    for (int idx = editStart - 1; idx >= kAnchorRunLength - 1; --idx) {
        const int runStart = idx - kAnchorRunLength + 1;
        if (isValidStrictAnchorRun(sideToPeer, runStart, kAnchorRunLength, sideCount, peerCount)) {
            // Inner boundary starts just after the anchor run
            *winSide0 = idx + 1;
            *winPeer0 = sideToPeer.at(idx) + 1;
            return true;
        }
    }
    *winSide0 = 0;
    *winPeer0 = 0;
    return true;
}

bool findPostAnchor(const QVector<int>& sideToPeer,
                    int editEnd,
                    int sideCount,
                    int peerCount,
                    int* winSide1,
                    int* winPeer1)
{
    for (int idx = editEnd; idx + kAnchorRunLength <= sideCount; ++idx) {
        if (isValidStrictAnchorRun(sideToPeer, idx, kAnchorRunLength, sideCount, peerCount)) {
            *winSide1 = idx;
            *winPeer1 = sideToPeer.at(idx);
            return true;
        }
    }
    *winSide1 = sideCount;
    *winPeer1 = peerCount;
    return true;
}

bool diffBeforeWindow(const TextDifference& d, int winA0, int winB0)
{
    const quint64 wA = static_cast<quint64>(winA0);
    const quint64 wB = static_cast<quint64>(winB0);
    const quint64 effA = d.lineA > 0 ? d.lineA : d.insertionLineA;
    const quint64 effB = d.lineB > 0 ? d.lineB : d.insertionLineB;
    if (d.kind == Modified) {
        return d.lineA <= wA && d.lineB <= wB;
    }
    if (d.kind == LeftOnly) {
        return d.lineA <= wA && (effB == 0 ? (winB0 == 0 ? false : d.lineA <= wA) : effB <= wB + 1);
    }
    return d.lineB <= wB && (effA == 0 ? (winA0 == 0 ? false : d.lineB <= wB) : effA <= wA + 1);
}

bool diffAfterWindow(const TextDifference& d, int oldWinA1, int oldWinB1)
{
    const quint64 wA1 = static_cast<quint64>(oldWinA1);
    const quint64 wB1 = static_cast<quint64>(oldWinB1);
    if (d.kind == Modified) {
        return d.lineA > wA1 && d.lineB > wB1;
    }
    if (d.kind == LeftOnly) {
        return d.lineA > wA1;
    }
    return d.lineB > wB1;
}

} // namespace

struct IncrementalDiffSession::Impl {
    bool valid = false;
    TextCompareOptions options;
    QVector<QRegularExpression> ignoreRegexes;
    QVector<detail::CompiledReplacement> replacementRules;
    textlexer::Language language = textlexer::Language::Plain;
    QByteArray rawLeftUtf8;
    QByteArray rawRightUtf8;
    QVector<detail::TextSegment> leftSegs;
    QVector<detail::TextSegment> rightSegs;
    QVector<textlexer::LexState> leftEndStates;
    QVector<textlexer::LexState> rightEndStates;
    QVector<int> leftToRight;
    QVector<int> rightToLeft;
    TextCompareResult currentResult;
};

IncrementalDiffSession::IncrementalDiffSession()
    : d_(std::make_unique<Impl>())
{
}

IncrementalDiffSession::~IncrementalDiffSession() = default;

void IncrementalDiffSession::clear()
{
    d_->valid = false;
    d_->rawLeftUtf8.clear();
    d_->rawRightUtf8.clear();
    d_->leftSegs.clear();
    d_->rightSegs.clear();
    d_->leftEndStates.clear();
    d_->rightEndStates.clear();
    d_->leftToRight.clear();
    d_->rightToLeft.clear();
    d_->currentResult = TextCompareResult();
}

bool IncrementalDiffSession::isValid() const
{
    return d_->valid;
}

int IncrementalDiffSession::leftLineCount() const
{
    return d_->leftSegs.size();
}

int IncrementalDiffSession::rightLineCount() const
{
    return d_->rightSegs.size();
}

bool IncrementalDiffSession::reset(const QString& leftText,
                                   const QString& rightText,
                                   const TextCompareOptions& options,
                                   const TextCompareResult& baselineResult)
{
    clear();
    if (!baselineResult.ok || baselineResult.canceled || baselineResult.maxDifferencesReached) {
        return false;
    }
    if (!optionsEligible(options)) return false;

    const QByteArray bytesA = leftText.toUtf8();
    const QByteArray bytesB = rightText.toUtf8();
    if (static_cast<quint64>(bytesA.size()) + static_cast<quint64>(bytesB.size()) > detail::kMaxAlignBytes) {
        return false;
    }
    QString err;
    if (!detail::compileIgnorePatterns(options.ignorePatterns, &d_->ignoreRegexes, &err)
        || !detail::compileReplacementRules(options.replacementRules, &d_->replacementRules, &err)) {
        return false;
    }

    d_->options = options;
    d_->language = textlexer::detectLanguage(options.languageHintPath);
    d_->rawLeftUtf8 = bytesA;
    d_->rawRightUtf8 = bytesB;
    if (!splitIntoSegments(bytesA, options, d_->ignoreRegexes, d_->replacementRules,
                           d_->language, &d_->leftSegs, &d_->leftEndStates)
        || !splitIntoSegments(bytesB, options, d_->ignoreRegexes, d_->replacementRules,
                              d_->language, &d_->rightSegs, &d_->rightEndStates)) {
        clear();
        return false;
    }
    if (d_->leftSegs.size() > detail::kMaxAlignSegments
        || d_->rightSegs.size() > detail::kMaxAlignSegments) {
        clear();
        return false;
    }

    d_->currentResult = baselineResult;
    if (!rebuildMatchArrays(d_->leftSegs, d_->rightSegs,
                            d_->currentResult.differences, &d_->leftToRight, &d_->rightToLeft)) {
        clear();
        return false;
    }
    d_->valid = true;
    return true;
}

IncrementalUpdateResult IncrementalDiffSession::applyEdit(const EditDelta& delta,
                                                          const TextCompareOptions& options,
                                                          const CancelCallback& shouldCancel)
{
    IncrementalUpdateResult out;
    if (!d_->valid) return out;
    if (!optionsEligible(options) || !optionsCompatibleForIncremental(d_->options, options)) {
        return out;
    }
    // Patience Diff depends on global unique line counts across the whole file;
    // safely fall back to full compare so global uniqueness anchors never drift.
    if (options.alignMode == AlignMode::Patience) {
        return out;
    }
    if (delta.removedLineCount < 0 || delta.removedLineCount > kMaxEditLines
        || delta.insertedLines.size() > kMaxEditLines) {
        return out;
    }

    QVector<detail::TextSegment>& editSegs = delta.rightSide ? d_->rightSegs : d_->leftSegs;
    QVector<textlexer::LexState>& editStates = delta.rightSide ? d_->rightEndStates : d_->leftEndStates;
    const QVector<detail::TextSegment>& peerSegs = delta.rightSide ? d_->leftSegs : d_->rightSegs;
    const QVector<int>& sideToPeer = delta.rightSide ? d_->rightToLeft : d_->leftToRight;

    const int oldSideCount = editSegs.size();
    const int peerCount = peerSegs.size();
    if (delta.startLine0 < 0 || delta.startLine0 > oldSideCount
        || delta.startLine0 + delta.removedLineCount > oldSideCount) {
        return out;
    }

    const int insCount = delta.insertedLines.size();
    const int newSideCount = oldSideCount - delta.removedLineCount + insCount;
    if (newSideCount > detail::kMaxAlignSegments) {
        return out;
    }

    // 1. Find safe anchor boundaries on the pre-edit match arrays
    int winSide0 = 0;
    int winPeer0 = 0;
    int oldWinSide1 = oldSideCount;
    int winPeer1 = peerCount;
    findPreAnchor(sideToPeer, delta.startLine0, oldSideCount, peerCount, &winSide0, &winPeer0);
    findPostAnchor(sideToPeer, delta.startLine0 + delta.removedLineCount,
                   oldSideCount, peerCount, &oldWinSide1, &winPeer1);

    const int lineDelta = insCount - delta.removedLineCount;
    const int newWinSide1 = oldWinSide1 + lineDelta;
    if (newWinSide1 < winSide0 || winPeer1 < winPeer0) {
        return out;
    }
    if ((newWinSide1 - winSide0) + (winPeer1 - winPeer0) > kMaxWindowTotalLines) {
        return out;
    }

    // 2. Build replacement segments and verify cross-line lex state invariant
    const bool trackLex = usesLexState(options);
    textlexer::LexState startState = textlexer::LexState::Normal;
    if (trackLex && delta.startLine0 > 0) {
        startState = editStates.at(delta.startLine0 - 1);
    }
    textlexer::LexState curState = startState;
    const QByteArray defaultEol = (delta.startLine0 < oldSideCount && !editSegs.at(delta.startLine0).rawEol.isEmpty())
        ? editSegs.at(delta.startLine0).rawEol
        : (oldSideCount > 0 && !editSegs.first().rawEol.isEmpty() ? editSegs.first().rawEol : QByteArray("\n"));

    qint64 oldRegionBytes = 0;
    for (int i = delta.startLine0; i < delta.startLine0 + delta.removedLineCount; ++i) {
        oldRegionBytes += editSegs.at(i).rawBody.size() + editSegs.at(i).rawEol.size();
    }
    const quint64 regionStartOffset = (delta.startLine0 < oldSideCount)
        ? editSegs.at(delta.startLine0).offset
        : (oldSideCount > 0
               ? (editSegs.last().offset
                  + static_cast<quint64>(editSegs.last().rawBody.size() + editSegs.last().rawEol.size()))
               : 0);

    // If inserting at the very end after a line with empty EOL, we would need to add an EOL to the previous line;
    // bail out to full compare to preserve exact EOF-newline semantics.
    if (delta.startLine0 == oldSideCount && oldSideCount > 0 && editSegs.last().rawEol.isEmpty() && insCount > 0) {
        return out;
    }

    QVector<detail::TextSegment> newSegs;
    QVector<textlexer::LexState> newStates;
    newSegs.reserve(insCount);
    if (trackLex) newStates.reserve(insCount);

    quint64 runningOffset = regionStartOffset;
    qint64 newRegionBytes = 0;
    const bool replacesTailWithoutEol = (delta.startLine0 + delta.removedLineCount == oldSideCount)
        && delta.removedLineCount > 0
        && editSegs.at(delta.startLine0 + delta.removedLineCount - 1).rawEol.isEmpty();

    const bool hasExplicitEols = (delta.insertedEols.size() == insCount);
    for (int k = 0; k < insCount; ++k) {
        detail::TextSegment seg;
        seg.lineNumber = static_cast<quint64>(delta.startLine0 + k + 1);
        seg.offset = runningOffset;
        seg.rawBody = delta.insertedLines.at(k).toUtf8();
        const bool isLastInFile = (k + 1 == insCount) && (delta.startLine0 + delta.removedLineCount == oldSideCount);
        seg.rawEol = hasExplicitEols
            ? delta.insertedEols.at(k)
            : ((isLastInFile && replacesTailWithoutEol) ? QByteArray() : defaultEol);
        if (seg.rawBody.isEmpty() && seg.rawEol.isEmpty()) {
            // Never create a 0-byte phantom segment; defer to full compare
            return out;
        }
        const qint64 segBytes = seg.rawBody.size() + seg.rawEol.size();
        if (segBytes > options.maxSegmentBytes) {
            return out;
        }
        seg.normalized = detail::normalizeSegmentLine(
            seg.rawBody, seg.rawEol, options, d_->ignoreRegexes, d_->replacementRules,
            d_->language, &curState);
        runningOffset += static_cast<quint64>(segBytes);
        newRegionBytes += segBytes;
        newSegs.append(std::move(seg));
        if (trackLex) newStates.append(curState);
    }

    if (trackLex) {
        const textlexer::LexState expectedAfterState = (delta.removedLineCount > 0)
            ? editStates.at(delta.startLine0 + delta.removedLineCount - 1)
            : startState;
        if (curState != expectedAfterState) {
            // Multiline comment/string state changed across edit boundary -> full compare required
            return out;
        }
    }

    const qint64 byteDelta = newRegionBytes - oldRegionBytes;
    const quint64 newTotalBytes = static_cast<quint64>(
        static_cast<qint64>(d_->rawLeftUtf8.size())
        + static_cast<qint64>(d_->rawRightUtf8.size())
        + byteDelta);
    if (newTotalBytes > detail::kMaxAlignBytes) {
        return out;
    }

    // 3. Splice updated segments & shift line numbers/offsets for tail segments
    const int tailStartOld = delta.startLine0 + delta.removedLineCount;
    QVector<detail::TextSegment> rebuiltSegs;
    rebuiltSegs.reserve(newSideCount);
    for (int i = 0; i < delta.startLine0; ++i) rebuiltSegs.append(std::move(editSegs[i]));
    for (int i = 0; i < insCount; ++i) rebuiltSegs.append(std::move(newSegs[i]));
    for (int i = tailStartOld; i < oldSideCount; ++i) {
        detail::TextSegment tailSeg = std::move(editSegs[i]);
        tailSeg.lineNumber = static_cast<quint64>(static_cast<qint64>(tailSeg.lineNumber) + lineDelta);
        tailSeg.offset = static_cast<quint64>(static_cast<qint64>(tailSeg.offset) + byteDelta);
        rebuiltSegs.append(std::move(tailSeg));
    }
    editSegs = std::move(rebuiltSegs);

    if (trackLex) {
        QVector<textlexer::LexState> rebuiltStates;
        rebuiltStates.reserve(newSideCount);
        for (int i = 0; i < delta.startLine0; ++i) rebuiltStates.append(editStates.at(i));
        for (int i = 0; i < insCount; ++i) rebuiltStates.append(newStates.at(i));
        for (int i = tailStartOld; i < oldSideCount; ++i) rebuiltStates.append(editStates.at(i));
        editStates = std::move(rebuiltStates);
    }

    // Update cached raw UTF-8 buffer in place so subsequent updateFromTexts() stays exact
    QByteArray& rawBuf = delta.rightSide ? d_->rawRightUtf8 : d_->rawLeftUtf8;
    QByteArray replacementRaw;
    replacementRaw.reserve(static_cast<int>((std::max)(qint64(0), newRegionBytes)));
    for (int k = 0; k < insCount; ++k) {
        const detail::TextSegment& s = editSegs.at(delta.startLine0 + k);
        replacementRaw.append(s.rawBody);
        replacementRaw.append(s.rawEol);
    }
    rawBuf.replace(static_cast<int>(regionStartOffset),
                   static_cast<int>(oldRegionBytes),
                   replacementRaw);

    // 4. Run the exact same core compareSegmentRange() ONLY on the bounded local window
    const int winA0 = delta.rightSide ? winPeer0 : winSide0;
    const int winB0 = delta.rightSide ? winSide0 : winPeer0;
    const int newWinA1 = delta.rightSide ? winPeer1 : newWinSide1;
    const int newWinB1 = delta.rightSide ? newWinSide1 : winPeer1;
    const int oldWinA1 = delta.rightSide ? winPeer1 : oldWinSide1;
    const int oldWinB1 = delta.rightSide ? oldWinSide1 : winPeer1;

    QVector<TextDifference> windowDiffs;
    bool canceled = false;
    bool hitLimit = false;
    const auto emitLocal = [&](DifferenceKind kind,
                               const detail::TextSegment* segA,
                               const detail::TextSegment* segB,
                               quint64 insertionLineA,
                               quint64 insertionLineB,
                               bool minor) {
        if (!minor) {
            if (kind == LeftOnly && segA && detail::isMinorOrphan(*segA, options)) minor = true;
            else if (kind == RightOnly && segB && detail::isMinorOrphan(*segB, options)) minor = true;
        }
        if (minor && options.hideMinor) return;
        TextDifference diff;
        diff.kind = kind;
        diff.insertionLineA = insertionLineA;
        diff.insertionLineB = insertionLineB;
        diff.minor = minor;
        if (segA) {
            diff.lineA = segA->lineNumber;
            diff.offsetA = segA->offset;
            diff.textA = segA->preview.isEmpty() ? detail::segmentPreviewText(segA->rawBody) : segA->preview;
        }
        if (segB) {
            diff.lineB = segB->lineNumber;
            diff.offsetB = segB->offset;
            diff.textB = segB->preview.isEmpty() ? detail::segmentPreviewText(segB->rawBody) : segB->preview;
        }
        windowDiffs.append(std::move(diff));
        if (static_cast<quint64>(windowDiffs.size()) >= options.maxDifferences) {
            hitLimit = true;
        }
    };

    detail::compareSegmentRange(d_->leftSegs, winA0, newWinA1,
                                d_->rightSegs, winB0, newWinB1,
                                nullptr, nullptr, options, shouldCancel,
                                [&]() { return hitLimit && options.stopAfterMaxDifferences; },
                                &canceled, emitLocal);
    if (canceled) {
        d_->valid = false;
        out.result.canceled = true;
        return out;
    }

    // 5. Stitch prefix diffs + window diffs + shifted suffix diffs
    const QVector<TextDifference>& oldDiffs = d_->currentResult.differences;
    int prefixEnd = 0;
    while (prefixEnd < oldDiffs.size() && diffBeforeWindow(oldDiffs.at(prefixEnd), winA0, winB0)) {
        ++prefixEnd;
    }
    int suffixStart = oldDiffs.size();
    while (suffixStart > prefixEnd && diffAfterWindow(oldDiffs.at(suffixStart - 1), oldWinA1, oldWinB1)) {
        --suffixStart;
    }

    QVector<TextDifference> merged;
    merged.reserve(prefixEnd + windowDiffs.size() + (oldDiffs.size() - suffixStart));
    for (int i = 0; i < prefixEnd; ++i) {
        merged.append(oldDiffs.at(i));
    }
    for (TextDifference& wd : windowDiffs) {
        merged.append(std::move(wd));
    }
    for (int i = suffixStart; i < oldDiffs.size(); ++i) {
        TextDifference sd = oldDiffs.at(i);
        if (!delta.rightSide) {
            if (sd.lineA > 0) sd.lineA = static_cast<quint64>(static_cast<qint64>(sd.lineA) + lineDelta);
            if (sd.insertionLineA > 0) sd.insertionLineA = static_cast<quint64>(static_cast<qint64>(sd.insertionLineA) + lineDelta);
            if (sd.lineA > 0) sd.offsetA = static_cast<quint64>(static_cast<qint64>(sd.offsetA) + byteDelta);
        } else {
            if (sd.lineB > 0) sd.lineB = static_cast<quint64>(static_cast<qint64>(sd.lineB) + lineDelta);
            if (sd.insertionLineB > 0) sd.insertionLineB = static_cast<quint64>(static_cast<qint64>(sd.insertionLineB) + lineDelta);
            if (sd.lineB > 0) sd.offsetB = static_cast<quint64>(static_cast<qint64>(sd.offsetB) + byteDelta);
        }
        merged.append(std::move(sd));
    }

    if (static_cast<quint64>(merged.size()) >= options.maxDifferences) {
        // Defer to full compare when maxDifferences cap is reached
        d_->valid = false;
        return out;
    }

    if (options.detectMovedBlocks) {
        annotateMovedBlocks(&merged, options, shouldCancel);
    } else {
        for (TextDifference& d : merged) {
            d.moved = false;
            d.movedModified = false;
            d.movedBlockId = 0;
            d.movedPairLine = 0;
        }
    }

    quint64 minorFound = 0;
    for (const TextDifference& d : std::as_const(merged)) {
        if (d.minor) ++minorFound;
    }

    TextCompareResult newRes;
    newRes.ok = true;
    newRes.canceled = false;
    newRes.maxDifferencesReached = false;
    newRes.equal = merged.isEmpty();
    newRes.progress.sizeA = static_cast<quint64>(d_->rawLeftUtf8.size());
    newRes.progress.sizeB = static_cast<quint64>(d_->rawRightUtf8.size());
    newRes.progress.bytesReadA = newRes.progress.sizeA;
    newRes.progress.bytesReadB = newRes.progress.sizeB;
    newRes.progress.differencesFound = static_cast<quint64>(merged.size());
    newRes.progress.minorFound = minorFound;
    newRes.differences = std::move(merged);

    if (!rebuildMatchArrays(d_->leftSegs, d_->rightSegs,
                            newRes.differences, &d_->leftToRight, &d_->rightToLeft)) {
        d_->valid = false;
        return out;
    }
    d_->currentResult = newRes;

    out.applied = true;
    out.affectedDiffStart = prefixEnd;
    out.affectedDiffOldEnd = suffixStart;
    out.affectedDiffNewEnd = prefixEnd + windowDiffs.size();
    out.result = std::move(newRes);
    return out;
}

IncrementalUpdateResult IncrementalDiffSession::updateFromTexts(const QString& newLeftText,
                                                                const QString& newRightText,
                                                                const TextCompareOptions& options,
                                                                const CancelCallback& shouldCancel)
{
    IncrementalUpdateResult out;
    if (!d_->valid) return out;
    if (!optionsEligible(options) || !optionsCompatibleForIncremental(d_->options, options)) {
        return out;
    }

    const QByteArray newLeftBytes = newLeftText.toUtf8();
    const QByteArray newRightBytes = newRightText.toUtf8();
    const bool leftChanged = (newLeftBytes != d_->rawLeftUtf8);
    const bool rightChanged = (newRightBytes != d_->rawRightUtf8);
    if (!leftChanged && !rightChanged) {
        out.applied = true;
        out.affectedDiffStart = 0;
        out.affectedDiffOldEnd = 0;
        out.affectedDiffNewEnd = 0;
        out.result = d_->currentResult;
        return out;
    }
    if (leftChanged && rightChanged) {
        // Simultaneous two-side edits fall back to full compare
        return out;
    }

    const bool rightSide = rightChanged;
    const QByteArray& oldBytes = rightSide ? d_->rawRightUtf8 : d_->rawLeftUtf8;
    const QByteArray& newBytes = rightSide ? newRightBytes : newLeftBytes;
    const QVector<detail::TextSegment>& oldSegs = rightSide ? d_->rightSegs : d_->leftSegs;

    // Linear common prefix / suffix scan in UTF-8 bytes
    const int oldLen = oldBytes.size();
    const int newLen = newBytes.size();
    int prefix = 0;
    const int minLen = (std::min)(oldLen, newLen);
    while (prefix < minLen && oldBytes.at(prefix) == newBytes.at(prefix)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < minLen - prefix
           && oldBytes.at(oldLen - 1 - suffix) == newBytes.at(newLen - 1 - suffix)) {
        ++suffix;
    }

    // Snap prefix back to line start (never split inside CRLF) and suffix forward to line end
    int oldLineStartByte = prefix;
    if (oldLineStartByte > 0 && oldLineStartByte < oldLen
        && oldBytes.at(oldLineStartByte - 1) == '\r' && oldBytes.at(oldLineStartByte) == '\n') {
        --oldLineStartByte;
    }
    while (oldLineStartByte > 0 && oldBytes.at(oldLineStartByte - 1) != '\n'
           && oldBytes.at(oldLineStartByte - 1) != '\r') {
        --oldLineStartByte;
    }
    int oldLineEndByte = oldLen - suffix;
    if (oldLineEndByte > 0 && oldLineEndByte < oldLen
        && oldBytes.at(oldLineEndByte - 1) == '\r' && oldBytes.at(oldLineEndByte) == '\n') {
        ++oldLineEndByte;
    } else {
        while (oldLineEndByte < oldLen && oldBytes.at(oldLineEndByte) != '\n'
               && oldBytes.at(oldLineEndByte) != '\r') {
            ++oldLineEndByte;
        }
        if (oldLineEndByte < oldLen) {
            if (oldBytes.at(oldLineEndByte) == '\r') {
                ++oldLineEndByte;
                if (oldLineEndByte < oldLen && oldBytes.at(oldLineEndByte) == '\n') ++oldLineEndByte;
            } else if (oldBytes.at(oldLineEndByte) == '\n') {
                ++oldLineEndByte;
            }
        }
    }
    // If editing right at EOF after a line without trailing EOL, include that line so its new EOL is captured
    if (oldLineStartByte == oldLen && !oldSegs.isEmpty() && oldSegs.last().rawEol.isEmpty()) {
        oldLineStartByte = static_cast<int>(oldSegs.last().offset);
    }
    const int tailKeep = oldLen - oldLineEndByte;
    const int newLineStartByte = oldLineStartByte;
    const int newLineEndByte = newLen - tailKeep;
    if (newLineEndByte < newLineStartByte) {
        return out;
    }

    // Binary search oldSegs by offset to find [startLine0, endLine0)
    auto itStart = std::lower_bound(
        oldSegs.constBegin(), oldSegs.constEnd(), static_cast<quint64>(oldLineStartByte),
        [](const detail::TextSegment& seg, quint64 off) { return seg.offset < off; });
    const int startLine0 = static_cast<int>(itStart - oldSegs.constBegin());
    int endLine0 = startLine0;
    while (endLine0 < oldSegs.size()
           && oldSegs.at(endLine0).offset < static_cast<quint64>(oldLineEndByte)) {
        ++endLine0;
    }

    // Parse replacement lines + exact raw EOLs from newBytes[newLineStartByte .. newLineEndByte)
    QStringList inserted;
    QVector<QByteArray> insertedEols;
    int p = newLineStartByte;
    while (p < newLineEndByte) {
        int bEnd = p;
        while (bEnd < newLineEndByte && newBytes.at(bEnd) != '\n' && newBytes.at(bEnd) != '\r') {
            ++bEnd;
        }
        const int eStart = bEnd;
        int eEnd = eStart;
        if (eEnd < newLineEndByte) {
            if (newBytes.at(eEnd) == '\r') {
                ++eEnd;
                if (eEnd < newLineEndByte && newBytes.at(eEnd) == '\n') ++eEnd;
            } else if (newBytes.at(eEnd) == '\n') {
                ++eEnd;
            }
        }
        inserted.append(QString::fromUtf8(newBytes.constData() + p, eStart - p));
        insertedEols.append(newBytes.mid(eStart, eEnd - eStart));
        p = eEnd;
    }

    EditDelta delta;
    delta.rightSide = rightSide;
    delta.startLine0 = startLine0;
    delta.removedLineCount = endLine0 - startLine0;
    delta.insertedLines = std::move(inserted);
    delta.insertedEols = std::move(insertedEols);
    return applyEdit(delta, options, shouldCancel);
}

} // namespace textcompare
