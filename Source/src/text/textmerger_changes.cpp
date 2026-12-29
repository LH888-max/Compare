#include "textmerger_internal.h"
#include "linediff.h"
#include "textcomparer_internal.h"
#include "i18n.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <limits>

namespace textmerge {
namespace detail {

namespace {

QByteArray stripLineEnding(const QByteArray& data)
{
    int length = data.size();
    while (length > 0 && (data.at(length - 1) == '\n' || data.at(length - 1) == '\r')) {
        --length;
    }
    return data.left(length);
}

struct CompiledMergeRules {
    QVector<QRegularExpression> ignoreRegexes;
    QVector<textcompare::detail::CompiledReplacement> replacements;
};

bool buildCompiledMergeRules(const TextMergeOptions& options,
                             CompiledMergeRules* out,
                             QString* error)
{
    if (!options.ignorePatterns.isEmpty()
        && !textcompare::detail::compileIgnorePatterns(options.ignorePatterns, &out->ignoreRegexes, error)) {
        return false;
    }
    if (!options.replacementRules.isEmpty()
        && !textcompare::detail::compileReplacementRules(options.replacementRules, &out->replacements, error)) {
        return false;
    }
    return true;
}

QByteArray normalizeWithRules(const QByteArray& data,
                              const TextMergeOptions& options,
                              const CompiledMergeRules& rules,
                              textlexer::Language language,
                              textlexer::LexState* commentState)
{
    const QByteArray withoutEnding = stripLineEnding(data);
    if (!options.ignoreWhitespace && !options.ignoreCase && !options.ignoreComments
        && rules.ignoreRegexes.isEmpty() && rules.replacements.isEmpty()) {
        return withoutEnding;
    }
    QString value = QString::fromUtf8(withoutEnding);
    if (options.ignoreComments) {
        value = textlexer::stripComments(language, value, commentState);
    }
    for (const auto& rep : rules.replacements) {
        value.replace(rep.pattern, rep.replacement);
    }
    for (const QRegularExpression& rx : rules.ignoreRegexes) {
        value.remove(rx);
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
    CompiledMergeRules rules;
    buildCompiledMergeRules(options, &rules, nullptr);
    textlexer::LexState commentState = textlexer::LexState::Normal;
    for (int i = 0; i < lines.size(); ++i) {
        values.append(normalizeWithRules(lines.at(i), options, rules, language, &commentState));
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
        *error = i18n::tr("合并结果超过配置的内存上限。");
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
                 const QByteArray& lineEnding)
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
                *error = i18n::tr("合并手工对齐锚点行号超出文件范围，请检查后重试。");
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
                *error = i18n::tr("合并手工对齐锚点存在重复或交叉冲突，请检查后重试。");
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

bool validateMergeRules(const TextMergeOptions& options, QString* error)
{
    CompiledMergeRules rules;
    return buildCompiledMergeRules(options, &rules, error);
}

QByteArray normalizeMergeLine(const QByteArray& data,
                              const TextMergeOptions& options,
                              textlexer::Language language,
                              textlexer::LexState* commentState)
{
    CompiledMergeRules rules;
    buildCompiledMergeRules(options, &rules, nullptr);
    return normalizeWithRules(data, options, rules, language, commentState);
}

bool equivalent(const QByteArray& left,
                const QByteArray& right,
                const TextMergeOptions& options,
                textlexer::Language language)
{
    const QVector<QByteArray> leftLines = splitLines(left);
    const QVector<QByteArray> rightLines = splitLines(right);
    if (leftLines.size() != rightLines.size()) return false;
    CompiledMergeRules rules;
    buildCompiledMergeRules(options, &rules, nullptr);
    textlexer::LexState stateA = textlexer::LexState::Normal;
    textlexer::LexState stateB = textlexer::LexState::Normal;
    for (int i = 0; i < leftLines.size(); ++i) {
        if (normalizeWithRules(leftLines.at(i), options, rules, language, &stateA)
            != normalizeWithRules(rightLines.at(i), options, rules, language, &stateB)) {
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

} // namespace textmerge
