#include "textpatch.h"

#include "atomicdocumentwriter.h"
#include "textalignmap.h"
#include "textcomparer.h"
#include "texteditfile.h"
#include "i18n.h"

#include <QByteArray>
#include <QFileInfo>
#include <QRegularExpression>
#include <QtGlobal>

#include <algorithm>

namespace {

constexpr quint64 kMaxPatchBytes = 32ull * 1024ull * 1024ull;
constexpr int kMaxPatchLines = 200000;
constexpr int kMaxPatchFiles = 2048;
constexpr int kMaxHunksPerFile = 10000;
const QLatin1String kNoNewlineMarker("\\ No newline at end of file");


struct SplitDocument {
    QStringList lines;
    bool trailingNewline = false;
    QString eol = QStringLiteral("\n");
};

SplitDocument splitDocumentLines(const QString& content)
{
    SplitDocument doc;
    if (content.isEmpty()) {
        return doc;
    }
    const int crlfIdx = content.indexOf(QLatin1String("\r\n"));
    const int lfIdx = content.indexOf(QLatin1Char('\n'));
    const int crIdx = content.indexOf(QLatin1Char('\r'));
    if (crlfIdx >= 0) {
        doc.eol = QStringLiteral("\r\n");
    } else if (lfIdx >= 0) {
        doc.eol = QStringLiteral("\n");
    } else if (crIdx >= 0) {
        doc.eol = QStringLiteral("\r");
    }

    int pos = 0;
    const int n = content.size();
    while (pos < n) {
        int lineEnd = pos;
        while (lineEnd < n && content.at(lineEnd) != QLatin1Char('\n')
               && content.at(lineEnd) != QLatin1Char('\r')) {
            ++lineEnd;
        }
        doc.lines.append(content.mid(pos, lineEnd - pos));
        if (lineEnd < n) {
            if (content.at(lineEnd) == QLatin1Char('\r') && lineEnd + 1 < n
                && content.at(lineEnd + 1) == QLatin1Char('\n')) {
                pos = lineEnd + 2;
            } else {
                pos = lineEnd + 1;
            }
            doc.trailingNewline = (pos == n);
        } else {
            doc.trailingNewline = false;
            pos = n;
        }
    }
    return doc;
}

QString joinDocumentLines(const QStringList& lines,
                          const QString& eol,
                          bool trailingNewline)
{
    if (lines.isEmpty()) {
        return QString();
    }
    QString out = lines.join(eol);
    if (trailingNewline) {
        out.append(eol);
    }
    return out;
}

struct DiffOp {
    char tag = ' '; // ' ', '-', '+'
    int oldLine = 0; // 1-based
    int newLine = 0; // 1-based
    QString content;
    bool missingNewline = false;
};

QVector<DiffOp> buildDiffOps(const SplitDocument& left, const SplitDocument& right)
{
    QVector<DiffOp> ops;
    if (left.lines.isEmpty() && right.lines.isEmpty()) {
        return ops;
    }
    if (left.lines.isEmpty()) {
        for (int j = 0; j < right.lines.size(); ++j) {
            ops.append({'+', 0, j + 1, right.lines.at(j),
                        !right.trailingNewline && j + 1 == right.lines.size()});
        }
        return ops;
    }
    if (right.lines.isEmpty()) {
        for (int i = 0; i < left.lines.size(); ++i) {
            ops.append({'-', i + 1, 0, left.lines.at(i),
                        !left.trailingNewline && i + 1 == left.lines.size()});
        }
        return ops;
    }

    textcompare::TextCompareOptions opts;
    opts.alignMode = textcompare::AlignMode::Myers;
    opts.maxDifferences = 1000000;
    opts.stopAfterMaxDifferences = false;

    const QString normLeft = left.lines.join(QLatin1Char('\n'));
    const QString normRight = right.lines.join(QLatin1Char('\n'));
    const textcompare::TextCompareResult cmp = textcompare::compareTextContents(
        normLeft, normRight, opts);

    textcompare::TextAlignMap alignMap;
    const bool built = alignMap.rebuild(static_cast<quint64>(left.lines.size()),
                                        static_cast<quint64>(right.lines.size()),
                                        cmp.differences);

    if (!built) {
        for (int i = 0; i < left.lines.size(); ++i) {
            ops.append({'-', i + 1, 0, left.lines.at(i),
                        !left.trailingNewline && i + 1 == left.lines.size()});
        }
        for (int j = 0; j < right.lines.size(); ++j) {
            ops.append({'+', 0, j + 1, right.lines.at(j),
                        !right.trailingNewline && j + 1 == right.lines.size()});
        }
        return ops;
    }

    const int rows = alignMap.rowCount();
    int r = 0;
    while (r < rows) {
        const textcompare::AlignedRow row = alignMap.rowAt(r);
        const bool isEqualRow = row.diffIndex < 0 && row.leftSourceLine > 0 && row.rightSourceLine > 0;
        const bool isLastLeft = row.leftSourceLine > 0
            && static_cast<int>(row.leftSourceLine) == left.lines.size();
        const bool isLastRight = row.rightSourceLine > 0
            && static_cast<int>(row.rightSourceLine) == right.lines.size();
        const bool eofNewlineMismatch = isEqualRow && isLastLeft && isLastRight
            && (left.trailingNewline != right.trailingNewline);

        if (isEqualRow && !eofNewlineMismatch) {
            const int lIdx = static_cast<int>(row.leftSourceLine);
            const int rIdx = static_cast<int>(row.rightSourceLine);
            ops.append({' ', lIdx, rIdx, left.lines.at(lIdx - 1),
                        !left.trailingNewline && isLastLeft});
            ++r;
            continue;
        }

        // Group contiguous non-equal rows so '-' lines precede '+' lines in standard unified diff order.
        QVector<DiffOp> deletes;
        QVector<DiffOp> inserts;
        while (r < rows) {
            const textcompare::AlignedRow cur = alignMap.rowAt(r);
            const bool curEq = cur.diffIndex < 0 && cur.leftSourceLine > 0 && cur.rightSourceLine > 0;
            const bool curLastL = cur.leftSourceLine > 0
                && static_cast<int>(cur.leftSourceLine) == left.lines.size();
            const bool curLastR = cur.rightSourceLine > 0
                && static_cast<int>(cur.rightSourceLine) == right.lines.size();
            const bool curEofDiff = curEq && curLastL && curLastR
                && (left.trailingNewline != right.trailingNewline);
            if (curEq && !curEofDiff) {
                break;
            }
            if (cur.leftSourceLine > 0) {
                const int lIdx = static_cast<int>(cur.leftSourceLine);
                deletes.append({'-', lIdx, 0, left.lines.at(lIdx - 1),
                                !left.trailingNewline && lIdx == left.lines.size()});
            }
            if (cur.rightSourceLine > 0) {
                const int rIdx = static_cast<int>(cur.rightSourceLine);
                inserts.append({'+', 0, rIdx, right.lines.at(rIdx - 1),
                                !right.trailingNewline && rIdx == right.lines.size()});
            }
            ++r;
        }
        for (const DiffOp& d : deletes) ops.append(d);
        for (const DiffOp& ins : inserts) ops.append(ins);
    }
    return ops;
}

QString formatRange(int start, int count)
{
    if (count == 1) {
        return QString::number(start);
    }
    return QStringLiteral("%1,%2").arg(start).arg(count);
}

QString stripDiffHeaderPath(const QString& rawPath)
{
    QString cleaned = rawPath.trimmed();
    const int tabIdx = cleaned.indexOf(QLatin1Char('\t'));
    if (tabIdx >= 0) {
        cleaned = cleaned.left(tabIdx).trimmed();
    }
    if (cleaned.size() >= 2 && cleaned.startsWith(QLatin1Char('"'))
        && cleaned.endsWith(QLatin1Char('"'))) {
        cleaned = cleaned.mid(1, cleaned.size() - 2);
    }
    if (cleaned.startsWith(QLatin1String("a/")) || cleaned.startsWith(QLatin1String("b/"))) {
        cleaned = cleaned.mid(2);
    }
    return cleaned;
}

struct ParsedHunkData {
    QStringList expectedLines;
    QStringList replacementLines;
    bool expectedMissingNewline = false;
    bool replacementMissingNewline = false;
    bool hasReplacementLines = false;
};

ParsedHunkData extractHunkData(const textpatch::PatchHunk& hunk, bool reverse)
{
    ParsedHunkData data;
    char lastContentTag = '\0';
    for (const QString& raw : hunk.lines) {
        if (raw.startsWith(QLatin1Char('\\'))) {
            if (lastContentTag == ' ') {
                data.expectedMissingNewline = true;
                data.replacementMissingNewline = true;
            } else if ((!reverse && lastContentTag == '-') || (reverse && lastContentTag == '+')) {
                data.expectedMissingNewline = true;
            } else if ((!reverse && lastContentTag == '+') || (reverse && lastContentTag == '-')) {
                data.replacementMissingNewline = true;
            }
            continue;
        }
        if (raw.isEmpty()) {
            data.expectedLines.append(QString());
            data.replacementLines.append(QString());
            data.hasReplacementLines = true;
            lastContentTag = ' ';
            continue;
        }
        const QChar prefix = raw.at(0);
        const QString body = raw.mid(1);
        if (prefix == QLatin1Char(' ')) {
            data.expectedLines.append(body);
            data.replacementLines.append(body);
            data.hasReplacementLines = true;
            lastContentTag = ' ';
        } else if (prefix == QLatin1Char('-')) {
            if (!reverse) {
                data.expectedLines.append(body);
            } else {
                data.replacementLines.append(body);
                data.hasReplacementLines = true;
            }
            lastContentTag = '-';
        } else if (prefix == QLatin1Char('+')) {
            if (!reverse) {
                data.replacementLines.append(body);
                data.hasReplacementLines = true;
            } else {
                data.expectedLines.append(body);
            }
            lastContentTag = '+';
        }
    }
    return data;
}

bool matchesAtIndex(const QStringList& docLines,
                    int startIdx,
                    const QStringList& expectedLines)
{
    if (startIdx < 0 || startIdx + expectedLines.size() > docLines.size()) {
        return false;
    }
    for (int i = 0; i < expectedLines.size(); ++i) {
        if (docLines.at(startIdx + i) != expectedLines.at(i)) {
            return false;
        }
    }
    return true;
}

} // namespace

namespace textpatch {

QString buildUnifiedPatchFromText(const QString& leftText,
                                  const QString& rightText,
                                  const PatchOptions& options)
{
    const SplitDocument left = splitDocumentLines(leftText);
    const SplitDocument right = splitDocumentLines(rightText);
    const QVector<DiffOp> ops = buildDiffOps(left, right);

    QVector<int> changeIndices;
    for (int i = 0; i < ops.size(); ++i) {
        if (ops.at(i).tag != ' ') {
            changeIndices.append(i);
        }
    }
    if (changeIndices.isEmpty()) {
        return QString();
    }

    const int ctx = qBound(0, options.contextLines, 50);
    const QString leftLabel = options.leftLabel.isEmpty()
        ? QStringLiteral("a/left.txt")
        : options.leftLabel;
    const QString rightLabel = options.rightLabel.isEmpty()
        ? QStringLiteral("b/right.txt")
        : options.rightLabel;

    QString out;
    out.append(QStringLiteral("--- %1\n+++ %2\n").arg(leftLabel, rightLabel));

    int idx = 0;
    while (idx < changeIndices.size()) {
        const int firstChange = changeIndices.at(idx);
        int lastChange = firstChange;
        while (idx + 1 < changeIndices.size()
               && changeIndices.at(idx + 1) - lastChange - 1 <= 2 * ctx) {
            ++idx;
            lastChange = changeIndices.at(idx);
        }
        const int startOp = qMax(0, firstChange - ctx);
        const int endOp = qMin(ops.size() - 1, lastChange + ctx);

        int oldStart = 0;
        int oldCount = 0;
        int newStart = 0;
        int newCount = 0;
        int prevOldLine = 0;
        int prevNewLine = 0;
        for (int k = 0; k < startOp; ++k) {
            if (ops.at(k).oldLine > 0) prevOldLine = ops.at(k).oldLine;
            if (ops.at(k).newLine > 0) prevNewLine = ops.at(k).newLine;
        }
        for (int k = startOp; k <= endOp; ++k) {
            const DiffOp& op = ops.at(k);
            if (op.tag == ' ' || op.tag == '-') {
                if (oldStart == 0) oldStart = op.oldLine;
                ++oldCount;
            }
            if (op.tag == ' ' || op.tag == '+') {
                if (newStart == 0) newStart = op.newLine;
                ++newCount;
            }
        }
        if (oldCount == 0) oldStart = prevOldLine;
        if (newCount == 0) newStart = prevNewLine;

        out.append(QStringLiteral("@@ -%1 +%2 @@\n")
                       .arg(formatRange(oldStart, oldCount),
                            formatRange(newStart, newCount)));

        for (int k = startOp; k <= endOp; ++k) {
            const DiffOp& op = ops.at(k);
            out.append(QLatin1Char(op.tag));
            out.append(op.content);
            out.append(QLatin1Char('\n'));
            if (op.missingNewline) {
                out.append(kNoNewlineMarker);
                out.append(QLatin1Char('\n'));
            }
        }
        ++idx;
    }

    return out;
}

bool buildUnifiedPatchFromFiles(const QString& leftPath,
                                const QString& rightPath,
                                const PatchOptions& options,
                                QString* patchOut,
                                QString* error)
{
    if (!patchOut) {
        if (error) *error = i18n::tr("输出参数为空。");
        return false;
    }
    patchOut->clear();

    textedit::TextDocumentSnapshot leftSnap;
    textedit::TextDocumentSnapshot rightSnap;
    QString loadErr;
    if (!leftPath.isEmpty()) {
        if (!textedit::loadTextDocument(leftPath, kMaxPatchBytes, &leftSnap, &loadErr)) {
            if (error) *error = i18n::tr("无法读取左侧文件：") + loadErr;
            return false;
        }
    }
    if (!rightPath.isEmpty()) {
        if (!textedit::loadTextDocument(rightPath, kMaxPatchBytes, &rightSnap, &loadErr)) {
            if (error) *error = i18n::tr("无法读取右侧文件：") + loadErr;
            return false;
        }
    }

    PatchOptions effective = options;
    if (effective.leftLabel.isEmpty()) {
        effective.leftLabel = leftPath.isEmpty()
            ? QStringLiteral("/dev/null")
            : (QStringLiteral("a/") + QFileInfo(leftPath).fileName());
    }
    if (effective.rightLabel.isEmpty()) {
        effective.rightLabel = rightPath.isEmpty()
            ? QStringLiteral("/dev/null")
            : (QStringLiteral("b/") + QFileInfo(rightPath).fileName());
    }

    *patchOut = buildUnifiedPatchFromText(leftSnap.text, rightSnap.text, effective);
    return true;
}

bool saveUnifiedPatch(const QString& patchPath,
                      const QString& patchText,
                      QString* error)
{
    if (patchPath.trimmed().isEmpty()) {
        if (error) *error = i18n::tr("请指定补丁文件保存路径。");
        return false;
    }
    return atomicwriter::writeBytes(patchPath, patchText.toUtf8(), error);
}

ParsedPatch parseUnifiedPatch(const QString& patchText)
{
    ParsedPatch parsed;
    if (patchText.trimmed().isEmpty()) {
        parsed.error = i18n::tr("补丁内容为空。");
        return parsed;
    }
    if (static_cast<quint64>(patchText.size()) * 2ull > kMaxPatchBytes) {
        parsed.error = i18n::tr("补丁文件体积超出处理上限（32 MiB）。");
        return parsed;
    }

    const SplitDocument doc = splitDocumentLines(patchText);
    if (doc.lines.size() > kMaxPatchLines) {
        parsed.error = i18n::tr("补丁文件行数超出处理上限（200,000 行）。");
        return parsed;
    }

    static const QRegularExpression kHunkRx(
        QStringLiteral("^@@\\s+-(\\d+)(?:,(\\d+))?\\s+\\+(\\d+)(?:,(\\d+))?\\s+@@(.*)$"));

    PatchFileEntry currentFile;
    bool hasFile = false;
    int i = 0;
    const int n = doc.lines.size();

    const auto flushFile = [&]() {
        if (hasFile && !currentFile.hunks.isEmpty()) {
            parsed.files.append(currentFile);
        }
        currentFile = PatchFileEntry{};
        hasFile = false;
    };

    while (i < n) {
        const QString& line = doc.lines.at(i);
        if (line.startsWith(QLatin1String("--- ")) && i + 1 < n
            && doc.lines.at(i + 1).startsWith(QLatin1String("+++ "))) {
            flushFile();
            if (parsed.files.size() >= kMaxPatchFiles) {
                parsed.error = i18n::tr("补丁包含的文件数超出处理上限。");
                return parsed;
            }
            currentFile.oldPath = stripDiffHeaderPath(line.mid(4));
            currentFile.newPath = stripDiffHeaderPath(doc.lines.at(i + 1).mid(4));
            hasFile = true;
            i += 2;
            continue;
        }

        const QRegularExpressionMatch m = kHunkRx.match(line);
        if (m.hasMatch()) {
            if (!hasFile) {
                hasFile = true;
                currentFile.oldPath = QStringLiteral("left.txt");
                currentFile.newPath = QStringLiteral("right.txt");
            }
            if (currentFile.hunks.size() >= kMaxHunksPerFile) {
                parsed.error = i18n::tr("单个文件的补丁区段数超出处理上限。");
                return parsed;
            }
            PatchHunk hunk;
            hunk.oldStart = m.captured(1).toInt();
            hunk.oldCount = m.captured(2).isEmpty() ? 1 : m.captured(2).toInt();
            hunk.newStart = m.captured(3).toInt();
            hunk.newCount = m.captured(4).isEmpty() ? 1 : m.captured(4).toInt();
            hunk.header = m.captured(5).trimmed();
            ++i;

            int seenOld = 0;
            int seenNew = 0;
            while (i < n) {
                const QString& hl = doc.lines.at(i);
                if (hl.startsWith(QLatin1String("@@ "))
                    || hl.startsWith(QLatin1String("diff --git "))
                    || (hl.startsWith(QLatin1String("--- ")) && i + 1 < n
                        && doc.lines.at(i + 1).startsWith(QLatin1String("+++ ")))) {
                    break;
                }
                if (hl.startsWith(QLatin1Char('\\'))) {
                    hunk.lines.append(hl);
                    ++i;
                    continue;
                }
                if (seenOld >= hunk.oldCount && seenNew >= hunk.newCount) {
                    break;
                }
                if (hl.isEmpty()) {
                    hunk.lines.append(QStringLiteral(" "));
                    ++seenOld;
                    ++seenNew;
                    ++i;
                } else if (hl.startsWith(QLatin1Char(' '))) {
                    hunk.lines.append(hl);
                    ++seenOld;
                    ++seenNew;
                    ++i;
                } else if (hl.startsWith(QLatin1Char('-'))) {
                    hunk.lines.append(hl);
                    ++seenOld;
                    ++i;
                } else if (hl.startsWith(QLatin1Char('+'))) {
                    hunk.lines.append(hl);
                    ++seenNew;
                    ++i;
                } else {
                    break;
                }
            }
            currentFile.hunks.append(hunk);
            continue;
        }
        ++i;
    }

    flushFile();

    if (parsed.files.isEmpty()) {
        parsed.error = i18n::tr("未检测到有效的统一差异补丁区段（@@ -行,数 +行,数 @@）。");
        return parsed;
    }
    parsed.ok = true;
    return parsed;
}

PatchApplyResult applyPatchToText(const QString& sourceText,
                                  const PatchFileEntry& entry,
                                  bool reverse,
                                  int maxFuzzOffset)
{
    PatchApplyResult result;
    if (entry.hunks.isEmpty()) {
        result.error = i18n::tr("补丁条目不包含任何变更区段。");
        return result;
    }

    const SplitDocument srcDoc = splitDocumentLines(sourceText);
    QStringList working = srcDoc.lines;
    bool trailingNewline = srcDoc.trailingNewline;
    const int fuzz = qBound(0, maxFuzzOffset, 500);
    int cumulativeDelta = 0;

    for (int hIdx = 0; hIdx < entry.hunks.size(); ++hIdx) {
        const PatchHunk& hunk = entry.hunks.at(hIdx);
        const ParsedHunkData data = extractHunkData(hunk, reverse);
        const int rawStart = reverse ? hunk.newStart : hunk.oldStart;
        const int rawCount = reverse ? hunk.newCount : hunk.oldCount;
        int expectedZero = rawStart > 0 ? (rawStart - 1 + cumulativeDelta) : 0;
        if (rawCount == 0 && rawStart > 0) {
            expectedZero = qBound(0, rawStart + cumulativeDelta, working.size());
        } else {
            expectedZero = qBound(0, expectedZero, working.size());
        }

        HunkApplyReport rep;
        rep.hunkIndex = hIdx + 1;
        rep.expectedLine = expectedZero + 1;

        int matchedIdx = -1;
        int usedOffset = 0;
        if (matchesAtIndex(working, expectedZero, data.expectedLines)) {
            matchedIdx = expectedZero;
            usedOffset = 0;
        } else if (fuzz > 0) {
            for (int delta = 1; delta <= fuzz; ++delta) {
                if (matchesAtIndex(working, expectedZero + delta, data.expectedLines)) {
                    matchedIdx = expectedZero + delta;
                    usedOffset = delta;
                    break;
                }
                if (matchesAtIndex(working, expectedZero - delta, data.expectedLines)) {
                    matchedIdx = expectedZero - delta;
                    usedOffset = -delta;
                    break;
                }
            }
        }

        if (matchedIdx < 0) {
            rep.status = HunkApplyStatus::Conflict;
            rep.appliedLine = 0;
            rep.detail = i18n::tr("区段 #%1 上下文不匹配，预期位于第 %2 行。")
                             .arg(rep.hunkIndex)
                             .arg(rep.expectedLine);
            result.reports.append(rep);
            result.hasConflicts = true;
            ++result.conflictHunks;
            continue;
        }

        const bool touchesEnd = (matchedIdx + data.expectedLines.size() == working.size());
        const QStringList head = working.mid(0, matchedIdx);
        const QStringList tail = working.mid(matchedIdx + data.expectedLines.size());
        working = head + data.replacementLines + tail;

        if (touchesEnd) {
            if (working.isEmpty()) {
                trailingNewline = false;
            } else if (data.replacementMissingNewline) {
                trailingNewline = false;
            } else if (data.expectedMissingNewline && !data.replacementMissingNewline) {
                trailingNewline = true;
            } else if (srcDoc.lines.isEmpty() && !data.replacementLines.isEmpty()) {
                trailingNewline = true;
            }
        }

        cumulativeDelta += (data.replacementLines.size() - data.expectedLines.size());

        rep.appliedLine = matchedIdx + 1;
        rep.lineOffset = usedOffset;
        if (usedOffset == 0) {
            rep.status = HunkApplyStatus::ExactMatch;
            rep.detail = i18n::tr("区段 #%1 精确命中第 %2 行。")
                             .arg(rep.hunkIndex)
                             .arg(rep.appliedLine);
        } else {
            rep.status = HunkApplyStatus::FuzzyOffset;
            rep.detail = i18n::tr("区段 #%1 偏移 %2 行后命中第 %3 行。")
                             .arg(rep.hunkIndex)
                             .arg(usedOffset > 0 ? QStringLiteral("+%1").arg(usedOffset)
                                                 : QString::number(usedOffset))
                             .arg(rep.appliedLine);
            ++result.offsetHunks;
        }
        ++result.appliedHunks;
        result.reports.append(rep);
    }

    result.patchedText = joinDocumentLines(working, srcDoc.eol, trailingNewline);
    result.ok = !result.hasConflicts;
    if (result.hasConflicts) {
        result.error = i18n::tr("共有 %1 个补丁区段存在冲突，未写入目标文件。")
                           .arg(result.conflictHunks);
    }
    return result;
}

PatchApplyResult applyPatchToFile(const QString& targetPath,
                                  const PatchFileEntry& entry,
                                  bool reverse,
                                  bool dryRun,
                                  int maxFuzzOffset)
{
    PatchApplyResult result;
    if (targetPath.trimmed().isEmpty()) {
        result.error = i18n::tr("请指定要应用补丁的目标文件。");
        return result;
    }

    textedit::TextDocumentSnapshot snap;
    QString ioError;
    if (!textedit::loadTextDocument(targetPath, kMaxPatchBytes, &snap, &ioError)) {
        result.error = i18n::tr("无法读取目标文件：") + ioError;
        return result;
    }

    result = applyPatchToText(snap.text, entry, reverse, maxFuzzOffset);
    if (dryRun || !result.ok) {
        return result;
    }

    if (!textedit::saveTextDocument(&snap, result.patchedText, &ioError)) {
        result.ok = false;
        result.error = i18n::tr("保存补丁结果失败：") + ioError;
        return result;
    }
    return result;
}

} // namespace textpatch
