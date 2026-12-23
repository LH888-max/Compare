#include "textmerger_resolve.h"
#include "linediff.h"

#include <QHash>

#include <algorithm>
#include <utility>

namespace textmerge {
namespace detail {
namespace {

constexpr int kMaxIntraLineBytes = 4096;
constexpr int kMaxIntraLineTokens = 1024;
constexpr int kMaxMultiLineIntraBatch = 16;

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QByteArray stripEol(const QByteArray& line)
{
    int n = line.size();
    while (n > 0 && (line.at(n - 1) == '\n' || line.at(n - 1) == '\r')) --n;
    return line.left(n);
}

QByteArray extractEol(const QByteArray& line)
{
    int n = line.size();
    while (n > 0 && (line.at(n - 1) == '\n' || line.at(n - 1) == '\r')) --n;
    return line.mid(n);
}

QByteArray joinSlice(const QVector<QByteArray>& lines, int start, int count)
{
    QByteArray out;
    for (int i = start; i < start + count && i < lines.size(); ++i) {
        out.append(lines.at(i));
    }
    return out;
}

QByteArray stripAllWhitespace(const QByteArray& bytes)
{
    QByteArray out;
    out.reserve(bytes.size());
    for (const char ch : bytes) {
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') out.append(ch);
    }
    return out;
}

QByteArray normalizeLineForCompare(const QByteArray& raw,
                                   const TextMergeOptions& options,
                                   textlexer::Language language,
                                   textlexer::LexState* lexState = nullptr)
{
    if (!options.ignoreWhitespace && !options.ignoreCase && !options.ignoreComments) {
        return raw;
    }
    QByteArray body = stripEol(raw);
    if (options.ignoreComments) {
        textlexer::LexState localState = textlexer::LexState::Normal;
        textlexer::LexState* st = lexState ? lexState : &localState;
        body = textlexer::stripComments(language, QString::fromUtf8(body), st).toUtf8();
    }
    if (options.ignoreWhitespace) {
        body = QString::fromUtf8(body).simplified().toUtf8();
    }
    if (options.ignoreCase) {
        body = QString::fromUtf8(body).toCaseFolded().toUtf8();
    }
    return body;
}

bool linesEquivalent(const QByteArray& a,
                     const QByteArray& b,
                     const TextMergeOptions& options,
                     textlexer::Language language)
{
    if (a == b) return true;
    if (!options.ignoreWhitespace && !options.ignoreCase && !options.ignoreComments) {
        return false;
    }
    return normalizeLineForCompare(a, options, language)
        == normalizeLineForCompare(b, options, language);
}

bool slicesEquivalent(const QVector<QByteArray>& a, int a0, int aCount,
                      const QVector<QByteArray>& b, int b0, int bCount,
                      const TextMergeOptions& options,
                      textlexer::Language language)
{
    if (aCount != bCount) return false;
    for (int i = 0; i < aCount; ++i) {
        if (!linesEquivalent(a.at(a0 + i), b.at(b0 + i), options, language)) return false;
    }
    return true;
}

// Deterministic Unicode-safe tokenizer for intra-line 3-way merge
QVector<QByteArray> tokenizeLine(const QString& line)
{
    QVector<QByteArray> tokens;
    const int n = line.size();
    int i = 0;
    while (i < n) {
        const QChar ch = line.at(i);
        if (ch.isSpace()) {
            int j = i + 1;
            while (j < n && line.at(j).isSpace()) ++j;
            tokens.append(line.mid(i, j - i).toUtf8());
            i = j;
        } else if (ch.isLetterOrNumber() || ch == QLatin1Char('_')) {
            int j = i + 1;
            while (j < n && (line.at(j).isLetterOrNumber() || line.at(j) == QLatin1Char('_'))) ++j;
            tokens.append(line.mid(i, j - i).toUtf8());
            i = j;
        } else {
            tokens.append(line.mid(i, 1).toUtf8());
            ++i;
        }
    }
    return tokens;
}

bool isWhitespaceToken(const QByteArray& tok)
{
    if (tok.isEmpty()) return true;
    for (const char ch : tok) {
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') return false;
    }
    return true;
}

bool touchesQuoteOrEscape(const QVector<QByteArray>& toks, int start, int end)
{
    for (int i = start; i < end && i < toks.size(); ++i) {
        const QByteArray& t = toks.at(i);
        if (t == "\"" || t == "'" || t == "`" || t == "\\") return true;
    }
    return false;
}

bool touchesCommentDelimiter(const QVector<QByteArray>& toks, int start, int end)
{
    const int s = (std::max)(0, start - 1);
    const int e = (std::min)(static_cast<int>(toks.size()), end + 1);
    for (int i = s; i < e; ++i) {
        const QByteArray& t = toks.at(i);
        if (t == "#" || t == ";") {
            if (i >= start && i < end && t == "#") return true;
        }
        if (i + 1 < e) {
            const QByteArray pair = t + toks.at(i + 1);
            if ((pair == "//" || pair == "/*" || pair == "*/" || pair == "--")
                && (i + 1 >= start && i < end)) {
                return true;
            }
        }
    }
    return false;
}

struct TokenEdit {
    int baseStart = 0;
    int baseEnd = 0;
    QVector<QByteArray> replacement;
};

QVector<TokenEdit> diffTokens(const QVector<QByteArray>& baseToks,
                              const QVector<QByteArray>& sideToks)
{
    bool canceled = false;
    QVector<linediff::MatchPair> matches;
    linediff::myersMatches(baseToks, 0, baseToks.size(),
                           sideToks, 0, sideToks.size(),
                           2048, {}, &canceled, &matches);
    QVector<TokenEdit> edits;
    int curB = 0;
    int curS = 0;
    for (const linediff::MatchPair& m : std::as_const(matches)) {
        if (m.a > curB || m.b > curS) {
            TokenEdit e;
            e.baseStart = curB;
            e.baseEnd = m.a;
            for (int k = curS; k < m.b; ++k) e.replacement.append(sideToks.at(k));
            edits.append(std::move(e));
        }
        curB = m.a + 1;
        curS = m.b + 1;
    }
    if (curB < baseToks.size() || curS < sideToks.size()) {
        TokenEdit e;
        e.baseStart = curB;
        e.baseEnd = baseToks.size();
        for (int k = curS; k < sideToks.size(); ++k) e.replacement.append(sideToks.at(k));
        edits.append(std::move(e));
    }
    return edits;
}

bool hasSubstantiveAnchorBetween(const QVector<QByteArray>& baseToks, int gapStart, int gapEnd)
{
    if (gapEnd <= gapStart) return false;
    for (int i = gapStart; i < gapEnd && i < baseToks.size(); ++i) {
        if (!isWhitespaceToken(baseToks.at(i))) return true;
    }
    return false;
}

bool tryIntraLineMerge(const QByteArray& baseLine,
                       const QByteArray& leftLine,
                       const QByteArray& rightLine,
                       const QByteArray& fallbackEol,
                       QByteArray* mergedOut)
{
    if (baseLine.size() > kMaxIntraLineBytes
        || leftLine.size() > kMaxIntraLineBytes
        || rightLine.size() > kMaxIntraLineBytes) {
        return false;
    }

    const QByteArray eolB = extractEol(baseLine);
    const QByteArray eolL = extractEol(leftLine);
    const QByteArray eolR = extractEol(rightLine);
    // Strict EOL guard: if either side changed EOL differently from the other, stay Conflict
    if ((eolL != eolB || eolR != eolB) && eolL != eolR) {
        return false;
    }
    const QByteArray outEol = (eolL == eolR) ? eolL : fallbackEol;

    const QString strB = QString::fromUtf8(stripEol(baseLine));
    const QString strL = QString::fromUtf8(stripEol(leftLine));
    const QString strR = QString::fromUtf8(stripEol(rightLine));

    const QVector<QByteArray> tokB = tokenizeLine(strB);
    const QVector<QByteArray> tokL = tokenizeLine(strL);
    const QVector<QByteArray> tokR = tokenizeLine(strR);
    if (tokB.isEmpty()
        || tokB.size() > kMaxIntraLineTokens
        || tokL.size() > kMaxIntraLineTokens
        || tokR.size() > kMaxIntraLineTokens) {
        return false;
    }

    const QVector<TokenEdit> leftEdits = diffTokens(tokB, tokL);
    const QVector<TokenEdit> rightEdits = diffTokens(tokB, tokR);
    if (leftEdits.isEmpty() || rightEdits.isEmpty()) {
        return false;
    }

    // Safety guard: refuse auto-merge if EITHER side modifies quotes/escapes or comment delimiters
    const auto editUnsafe = [&](const QVector<TokenEdit>& edits, const QVector<QByteArray>& sideToks) {
        Q_UNUSED(sideToks);
        for (const TokenEdit& e : edits) {
            if (touchesQuoteOrEscape(tokB, e.baseStart, e.baseEnd)
                || touchesQuoteOrEscape(e.replacement, 0, e.replacement.size())
                || touchesCommentDelimiter(tokB, e.baseStart, e.baseEnd)
                || touchesCommentDelimiter(e.replacement, 0, e.replacement.size())) {
                return true;
            }
        }
        return false;
    };
    if (editUnsafe(leftEdits, tokL) || editUnsafe(rightEdits, tokR)) {
        return false;
    }

    // Strict separation invariant across every (leftEdit, rightEdit) pair
    struct MergedOp {
        int baseStart = 0;
        int baseEnd = 0;
        QVector<QByteArray> replacement;
    };
    QVector<MergedOp> ops;
    int li = 0;
    int ri = 0;
    while (li < leftEdits.size() || ri < rightEdits.size()) {
        const TokenEdit* le = li < leftEdits.size() ? &leftEdits.at(li) : nullptr;
        const TokenEdit* re = ri < rightEdits.size() ? &rightEdits.at(ri) : nullptr;
        if (le && re) {
            if (le->baseStart == re->baseStart && le->baseEnd == re->baseEnd
                && le->replacement == re->replacement) {
                ops.append(MergedOp{ le->baseStart, le->baseEnd, le->replacement });
                ++li;
                ++ri;
                continue;
            }
            if (le->baseEnd < re->baseStart
                && hasSubstantiveAnchorBetween(tokB, le->baseEnd, re->baseStart)) {
                ops.append(MergedOp{ le->baseStart, le->baseEnd, le->replacement });
                ++li;
                continue;
            }
            if (re->baseEnd < le->baseStart
                && hasSubstantiveAnchorBetween(tokB, re->baseEnd, le->baseStart)) {
                ops.append(MergedOp{ re->baseStart, re->baseEnd, re->replacement });
                ++ri;
                continue;
            }
            // Overlap, adjacent touch, same-point insertion, or whitespace-only separation -> conflict
            return false;
        }
        if (le) {
            ops.append(MergedOp{ le->baseStart, le->baseEnd, le->replacement });
            ++li;
        } else {
            ops.append(MergedOp{ re->baseStart, re->baseEnd, re->replacement });
            ++ri;
        }
    }

    QByteArray out;
    int posB = 0;
    for (const MergedOp& op : std::as_const(ops)) {
        for (; posB < op.baseStart; ++posB) out.append(tokB.at(posB));
        for (const QByteArray& t : op.replacement) out.append(t);
        posB = op.baseEnd;
    }
    for (; posB < tokB.size(); ++posB) out.append(tokB.at(posB));
    out.append(outEol);
    *mergedOut = std::move(out);
    return true;
}

ResolvedSubHunk makeSubHunk(SectionSource source,
                            const QVector<QByteArray>& baseLines, int b0, int bCount,
                            const QVector<QByteArray>& leftLines, int l0, int lCount,
                            const QVector<QByteArray>& rightLines, int r0, int rCount,
                            const QByteArray& mergedBytes,
                            const QString& note = QString())
{
    ResolvedSubHunk sub;
    sub.source = source;
    sub.baseOffset = b0;
    sub.baseCount = bCount;
    sub.leftOffset = l0;
    sub.leftCount = lCount;
    sub.rightOffset = r0;
    sub.rightCount = rCount;
    sub.mergedBytes = mergedBytes;
    if (source != SectionSource::Common) {
        sub.baseBytes = joinSlice(baseLines, b0, bCount);
        sub.leftBytes = joinSlice(leftLines, l0, lCount);
        sub.rightBytes = joinSlice(rightLines, r0, rCount);
    }
    sub.resolutionNote = note;
    return sub;
}

void resolveLeafSlice(const QVector<QByteArray>& baseLines, int b0, int bCount,
                      const QVector<QByteArray>& leftLines, int l0, int lCount,
                      const QVector<QByteArray>& rightLines, int r0, int rCount,
                      const QByteArray& lineEnding,
                      const TextMergeOptions& options,
                      textlexer::Language language,
                      QVector<ResolvedSubHunk>* out)
{
    if (bCount == 0 && lCount == 0 && rCount == 0) return;

    // Fast exact / options-equivalent 3-way resolution
    if (slicesEquivalent(leftLines, l0, lCount, rightLines, r0, rCount, options, language)) {
        const bool sameAsBase = slicesEquivalent(leftLines, l0, lCount, baseLines, b0, bCount, options, language);
        out->append(makeSubHunk(sameAsBase ? SectionSource::Common : SectionSource::BothSame,
                                baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                                joinSlice(leftLines, l0, lCount)));
        return;
    }
    if (slicesEquivalent(leftLines, l0, lCount, baseLines, b0, bCount, options, language)) {
        out->append(makeSubHunk(SectionSource::Right,
                                baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                                joinSlice(rightLines, r0, rCount)));
        return;
    }
    if (slicesEquivalent(rightLines, r0, rCount, baseLines, b0, bCount, options, language)) {
        out->append(makeSubHunk(SectionSource::Left,
                                baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                                joinSlice(leftLines, l0, lCount)));
        return;
    }

    // L3 (optional, default false): prefer substantive change over whitespace-only reformat
    if (options.preferSubstantiveOverWhitespace) {
        const QByteArray bWs = stripAllWhitespace(joinSlice(baseLines, b0, bCount));
        const QByteArray lWs = stripAllWhitespace(joinSlice(leftLines, l0, lCount));
        const QByteArray rWs = stripAllWhitespace(joinSlice(rightLines, r0, rCount));
        if (lWs == bWs && rWs != bWs) {
            out->append(makeSubHunk(SectionSource::AutoMerged,
                                    baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                                    joinSlice(rightLines, r0, rCount),
                                    text("保留实质改动（右侧）")));
            return;
        }
        if (rWs == bWs && lWs != bWs) {
            out->append(makeSubHunk(SectionSource::AutoMerged,
                                    baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                                    joinSlice(leftLines, l0, lCount),
                                    text("保留实质改动（左侧）")));
            return;
        }
    }

    // L2: strict non-overlapping token-level intra-line 3-way merge
    if (options.enableIntraLineMerge && bCount > 0 && bCount == lCount && bCount == rCount
        && bCount <= kMaxMultiLineIntraBatch) {
        for (int k = 0; k < bCount; ++k) {
            const QByteArray& bl = baseLines.at(b0 + k);
            const QByteArray& ll = leftLines.at(l0 + k);
            const QByteArray& rl = rightLines.at(r0 + k);
            if (linesEquivalent(ll, rl, options, language)) {
                const bool sameAsBase = linesEquivalent(ll, bl, options, language);
                out->append(makeSubHunk(sameAsBase ? SectionSource::Common : SectionSource::BothSame,
                                        baseLines, b0 + k, 1, leftLines, l0 + k, 1, rightLines, r0 + k, 1, ll));
                continue;
            }
            if (linesEquivalent(ll, bl, options, language)) {
                out->append(makeSubHunk(SectionSource::Right,
                                        baseLines, b0 + k, 1, leftLines, l0 + k, 1, rightLines, r0 + k, 1, rl));
                continue;
            }
            if (linesEquivalent(rl, bl, options, language)) {
                out->append(makeSubHunk(SectionSource::Left,
                                        baseLines, b0 + k, 1, leftLines, l0 + k, 1, rightLines, r0 + k, 1, ll));
                continue;
            }
            QByteArray mergedLine;
            if (tryIntraLineMerge(bl, ll, rl, lineEnding, &mergedLine)) {
                out->append(makeSubHunk(SectionSource::AutoMerged,
                                        baseLines, b0 + k, 1, leftLines, l0 + k, 1, rightLines, r0 + k, 1,
                                        mergedLine, text("行内非重叠词级自动合并")));
            } else {
                out->append(makeSubHunk(SectionSource::Conflict,
                                        baseLines, b0 + k, 1, leftLines, l0 + k, 1, rightLines, r0 + k, 1,
                                        QByteArray()));
            }
        }
        return;
    }

    // Unresolvable -> keep conservative conflict
    out->append(makeSubHunk(SectionSource::Conflict,
                            baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                            QByteArray()));
}

void resolveClusterRecursive(const QVector<QByteArray>& baseLines, int b0, int bCount,
                             const QVector<QByteArray>& leftLines, int l0, int lCount,
                             const QVector<QByteArray>& rightLines, int r0, int rCount,
                             const QByteArray& lineEnding,
                             const TextMergeOptions& options,
                             textlexer::Language language,
                             QVector<ResolvedSubHunk>* out)
{
    if (bCount == 0 && lCount == 0 && rCount == 0) return;

    if (!options.refineConflictHunks) {
        resolveLeafSlice(baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                         lineEnding, options, language, out);
        return;
    }

    // L1a: Trim 3-way identical prefix
    int commonPrefix = 0;
    while (commonPrefix < bCount && commonPrefix < lCount && commonPrefix < rCount
           && linesEquivalent(baseLines.at(b0 + commonPrefix), leftLines.at(l0 + commonPrefix), options, language)
           && linesEquivalent(baseLines.at(b0 + commonPrefix), rightLines.at(r0 + commonPrefix), options, language)) {
        ++commonPrefix;
    }
    if (commonPrefix > 0) {
        out->append(makeSubHunk(SectionSource::Common,
                                baseLines, b0, commonPrefix,
                                leftLines, l0, commonPrefix,
                                rightLines, r0, commonPrefix,
                                joinSlice(baseLines, b0, commonPrefix)));
        b0 += commonPrefix; bCount -= commonPrefix;
        l0 += commonPrefix; lCount -= commonPrefix;
        r0 += commonPrefix; rCount -= commonPrefix;
    }

    // L1b: Trim 3-way identical suffix (deferred to emit after middle)
    int commonSuffix = 0;
    while (commonSuffix < bCount && commonSuffix < lCount && commonSuffix < rCount
           && linesEquivalent(baseLines.at(b0 + bCount - 1 - commonSuffix),
                              leftLines.at(l0 + lCount - 1 - commonSuffix), options, language)
           && linesEquivalent(baseLines.at(b0 + bCount - 1 - commonSuffix),
                              rightLines.at(r0 + rCount - 1 - commonSuffix), options, language)) {
        ++commonSuffix;
    }
    const int sufB0 = b0 + bCount - commonSuffix;
    const int sufL0 = l0 + lCount - commonSuffix;
    const int sufR0 = r0 + rCount - commonSuffix;
    bCount -= commonSuffix;
    lCount -= commonSuffix;
    rCount -= commonSuffix;

    // L1c: zdiff3 both-same prefix & suffix trimming (when both sides inserted/changed identical leading/trailing lines)
    int bothPre = 0;
    while (bothPre < lCount && bothPre < rCount
           && linesEquivalent(leftLines.at(l0 + bothPre), rightLines.at(r0 + bothPre), options, language)) {
        ++bothPre;
    }
    if (bothPre > 0 && (bothPre < lCount || bothPre < rCount)) {
        out->append(makeSubHunk(SectionSource::BothSame,
                                baseLines, b0, 0,
                                leftLines, l0, bothPre,
                                rightLines, r0, bothPre,
                                joinSlice(leftLines, l0, bothPre)));
        l0 += bothPre; lCount -= bothPre;
        r0 += bothPre; rCount -= bothPre;
    }

    int bothSuf = 0;
    while (bothSuf < lCount && bothSuf < rCount
           && linesEquivalent(leftLines.at(l0 + lCount - 1 - bothSuf),
                              rightLines.at(r0 + rCount - 1 - bothSuf), options, language)) {
        ++bothSuf;
    }
    const int bothSufL0 = l0 + lCount - bothSuf;
    const int bothSufR0 = r0 + rCount - bothSuf;
    if (bothSuf > 0 && (bothSuf < lCount || bothSuf < rCount)) {
        lCount -= bothSuf;
        rCount -= bothSuf;
    } else {
        bothSuf = 0;
    }

    // L1d: Split remaining cluster at internal 3-way unchanged anchor lines
    bool didSplit = false;
    if (bCount >= 2 && lCount >= 1 && rCount >= 1 && bCount <= 512 && lCount <= 512 && rCount <= 512) {
        QVector<QByteArray> bNorm, lNorm, rNorm;
        bNorm.reserve(bCount); lNorm.reserve(lCount); rNorm.reserve(rCount);
        textlexer::LexState bLex = textlexer::LexState::Normal;
        textlexer::LexState lLex = textlexer::LexState::Normal;
        textlexer::LexState rLex = textlexer::LexState::Normal;
        for (int i = 0; i < bCount; ++i) bNorm.append(normalizeLineForCompare(baseLines.at(b0 + i), options, language, &bLex));
        for (int i = 0; i < lCount; ++i) lNorm.append(normalizeLineForCompare(leftLines.at(l0 + i), options, language, &lLex));
        for (int i = 0; i < rCount; ++i) rNorm.append(normalizeLineForCompare(rightLines.at(r0 + i), options, language, &rLex));

        bool canceled = false;
        QVector<linediff::MatchPair> mL, mR;
        linediff::myersMatches(bNorm, 0, bCount, lNorm, 0, lCount, 2048, {}, &canceled, &mL);
        linediff::myersMatches(bNorm, 0, bCount, rNorm, 0, rCount, 2048, {}, &canceled, &mR);

        QHash<int, int> baseToLeft;
        for (const auto& p : std::as_const(mL)) baseToLeft.insert(p.a, p.b);
        struct Anchor3 { int b; int l; int r; };
        QVector<Anchor3> anchors;
        for (const auto& p : std::as_const(mR)) {
            const auto it = baseToLeft.constFind(p.a);
            if (it == baseToLeft.constEnd()) continue;
            if (stripAllWhitespace(baseLines.at(b0 + p.a)).isEmpty()) continue;
            if (!anchors.isEmpty() && (it.value() <= anchors.last().l || p.b <= anchors.last().r)) continue;
            anchors.append(Anchor3{ p.a, it.value(), p.b });
        }
        if (!anchors.isEmpty()) {
            didSplit = true;
            int cb = 0, cl = 0, cr = 0;
            for (const Anchor3& an : std::as_const(anchors)) {
                resolveLeafSlice(baseLines, b0 + cb, an.b - cb,
                                 leftLines, l0 + cl, an.l - cl,
                                 rightLines, r0 + cr, an.r - cr,
                                 lineEnding, options, language, out);
                out->append(makeSubHunk(SectionSource::Common,
                                        baseLines, b0 + an.b, 1,
                                        leftLines, l0 + an.l, 1,
                                        rightLines, r0 + an.r, 1,
                                        baseLines.at(b0 + an.b)));
                cb = an.b + 1;
                cl = an.l + 1;
                cr = an.r + 1;
            }
            resolveLeafSlice(baseLines, b0 + cb, bCount - cb,
                             leftLines, l0 + cl, lCount - cl,
                             rightLines, r0 + cr, rCount - cr,
                             lineEnding, options, language, out);
        }
    }

    if (!didSplit) {
        resolveLeafSlice(baseLines, b0, bCount, leftLines, l0, lCount, rightLines, r0, rCount,
                         lineEnding, options, language, out);
    }

    if (bothSuf > 0) {
        out->append(makeSubHunk(SectionSource::BothSame,
                                baseLines, b0 + bCount, 0,
                                leftLines, bothSufL0, bothSuf,
                                rightLines, bothSufR0, bothSuf,
                                joinSlice(leftLines, bothSufL0, bothSuf)));
    }
    if (commonSuffix > 0) {
        out->append(makeSubHunk(SectionSource::Common,
                                baseLines, sufB0, commonSuffix,
                                leftLines, sufL0, commonSuffix,
                                rightLines, sufR0, commonSuffix,
                                joinSlice(baseLines, sufB0, commonSuffix)));
    }
}

} // namespace

QVector<ResolvedSubHunk> resolveConflictCluster(const QVector<QByteArray>& baseLines,
                                                const QVector<QByteArray>& leftLines,
                                                const QVector<QByteArray>& rightLines,
                                                const QByteArray& lineEnding,
                                                const TextMergeOptions& options,
                                                textlexer::Language language)
{
    QVector<ResolvedSubHunk> raw;
    resolveClusterRecursive(baseLines, 0, baseLines.size(),
                            leftLines, 0, leftLines.size(),
                            rightLines, 0, rightLines.size(),
                            lineEnding, options, language, &raw);

    // Coalesce consecutive Conflict sub-hunks so users don't get adjacent fragmented conflict markers
    QVector<ResolvedSubHunk> compact;
    compact.reserve(raw.size());
    for (ResolvedSubHunk& sub : raw) {
        if (!compact.isEmpty()
            && compact.last().source == SectionSource::Conflict
            && sub.source == SectionSource::Conflict) {
            ResolvedSubHunk& prev = compact.last();
            prev.baseCount += sub.baseCount;
            prev.leftCount += sub.leftCount;
            prev.rightCount += sub.rightCount;
            prev.baseBytes.append(sub.baseBytes);
            prev.leftBytes.append(sub.leftBytes);
            prev.rightBytes.append(sub.rightBytes);
        } else {
            compact.append(std::move(sub));
        }
    }
    return compact;
}

} // namespace detail
} // namespace textmerge
