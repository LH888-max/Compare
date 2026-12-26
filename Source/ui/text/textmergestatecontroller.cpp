#include "textmergestatecontroller.h"
#include "textsessioncodec.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <atomic>
#include <functional>
#include <QStringList>
#include <QTextBlock>
#include <QTextDocument>

#include <limits>

namespace {

inline QString trUtf8(const char* value)
{
    return QString::fromUtf8(value);
}

template <typename IntervalVec>
void adjustOrderedIntervals(IntervalVec& items, int pos, int removed, int added, int maxPos)
{
    const int editStart = pos;
    const int editEnd = pos + removed;
    const int delta = added - removed;

    if (removed == 0 && added > 0) {
        int owner = -1;
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i).startPos == pos && items.at(i).endPos == pos) {
                owner = i;
                break;
            }
        }
        if (owner < 0) {
            for (int i = 0; i < items.size(); ++i) {
                if (items.at(i).startPos <= pos && pos < items.at(i).endPos) {
                    owner = i;
                    break;
                }
            }
        }
        if (owner < 0 && !items.isEmpty() && items.last().endPos == pos) {
            owner = items.size() - 1;
        }
        for (int i = 0; i < items.size(); ++i) {
            auto& it = items[i];
            if (i == owner) {
                it.endPos = qBound(it.startPos, it.endPos + added, maxPos);
            } else if (i > owner && it.startPos >= pos) {
                it.startPos = qBound(0, it.startPos + added, maxPos);
                it.endPos = qBound(it.startPos, it.endPos + added, maxPos);
            }
        }
        return;
    }

    bool addedAssigned = false;
    for (int i = 0; i < items.size(); ++i) {
        auto& it = items[i];
        const int s = it.startPos;
        const int e = it.endPos;
        if (e <= editStart) {
            continue;
        }
        if (s >= editEnd) {
            it.startPos = qBound(0, s + delta, maxPos);
            it.endPos = qBound(it.startPos, e + delta, maxPos);
            continue;
        }
        if (s <= editStart && editEnd <= e) {
            it.endPos = qBound(s, e + delta, maxPos);
            addedAssigned = true;
            continue;
        }
        int newS = (s <= editStart) ? s : (s < editEnd ? editStart : s + delta);
        int newE = (e <= editStart) ? e : (e < editEnd ? editStart : e + delta);
        if (!addedAssigned && s <= editStart && e > editStart) {
            newE = qMax(newS, newE + added);
            addedAssigned = true;
        } else if (addedAssigned && newS == editStart && newE == editStart) {
            newS = editStart + added;
            newE = newS;
        }
        it.startPos = qBound(0, newS, maxPos);
        it.endPos = qBound(it.startPos, newE, maxPos);
    }
}

} // namespace

bool TextMergeStateController::hasConflictMarker(const QByteArray& data)
{
    const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (line.startsWith(QStringLiteral("<<<<<<< "))
            || line.startsWith(QStringLiteral("||||||| "))
            || line == QStringLiteral("=======")
            || line.startsWith(QStringLiteral(">>>>>>> "))) {
            return true;
        }
    }
    return false;
}

QString TextMergeStateController::normalizeNewlinesToLf(const QByteArray& utf8)
{
    QString s = QString::fromUtf8(utf8);
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return s;
}

bool TextMergeStateController::rangeContainsConflictMarkers(QTextDocument* doc, int startPos, int endPos)
{
    if (!doc || startPos < 0 || endPos <= startPos || endPos > doc->characterCount()) {
        return false;
    }
    QTextCursor cur(doc);
    cur.setPosition(startPos);
    cur.setPosition(endPos, QTextCursor::KeepAnchor);
    const QString snippet = cur.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    const QStringList lines = snippet.split(QLatin1Char('\n'));
    bool hasStart = false;
    bool hasMid = false;
    bool hasEnd = false;
    for (const QString& ln : lines) {
        if (ln.startsWith(QStringLiteral("<<<<<<< "))) hasStart = true;
        else if (ln == QStringLiteral("=======")) hasMid = true;
        else if (ln.startsWith(QStringLiteral(">>>>>>> "))) hasEnd = true;
    }
    return hasStart && hasMid && hasEnd;
}

QVector<QPair<int, int>> TextMergeStateController::scanConflictMarkerRanges(QTextDocument* doc)
{
    QVector<QPair<int, int>> ranges;
    if (!doc) return ranges;
    int startPos = -1;
    bool sawEq = false;
    for (QTextBlock b = doc->firstBlock(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (startPos < 0) {
            if (t.startsWith(QStringLiteral("<<<<<<< "))) {
                startPos = b.position();
                sawEq = false;
            }
        } else {
            if (t == QStringLiteral("=======")) {
                sawEq = true;
            } else if (sawEq && t.startsWith(QStringLiteral(">>>>>>> "))) {
                int endPos = b.position() + b.length();
                if (endPos > doc->characterCount() - 1) {
                    endPos = doc->characterCount() - 1;
                }
                if (endPos > startPos) {
                    ranges.append(qMakePair(startPos, endPos));
                }
                startPos = -1;
                sawEq = false;
            }
        }
    }
    return ranges;
}

bool TextMergeStateController::parseConflictMarkerBlock(const QString& blockText,
                                                        QString* leftBody,
                                                        QString* baseBody,
                                                        QString* rightBody,
                                                        bool* hasBaseMarker)
{
    const QStringList lines = blockText.split(QLatin1Char('\n'));
    enum State { Before, InLeft, InBase, InRight, Done } state = Before;
    QStringList leftLines;
    QStringList baseLines;
    QStringList rightLines;
    bool sawBase = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString& ln = lines.at(i);
        if (state == Before) {
            if (ln.startsWith(QStringLiteral("<<<<<<< "))) state = InLeft;
        } else if (state == InLeft) {
            if (ln.startsWith(QStringLiteral("||||||| "))) {
                sawBase = true;
                state = InBase;
            } else if (ln == QStringLiteral("=======")) {
                state = InRight;
            } else {
                leftLines.append(ln);
            }
        } else if (state == InBase) {
            if (ln == QStringLiteral("=======")) state = InRight;
            else baseLines.append(ln);
        } else if (state == InRight) {
            if (ln.startsWith(QStringLiteral(">>>>>>> "))) {
                state = Done;
                break;
            }
            rightLines.append(ln);
        }
    }
    if (state != Done) return false;
    const auto joinSection = [](const QStringList& list) -> QString {
        if (list.isEmpty()) return QString();
        return list.join(QLatin1Char('\n')) + QLatin1Char('\n');
    };
    if (leftBody) *leftBody = joinSection(leftLines);
    if (baseBody) *baseBody = joinSection(baseLines);
    if (rightBody) *rightBody = joinSection(rightLines);
    if (hasBaseMarker) *hasBaseMarker = sawBase;
    return true;
}

int TextMergeStateController::effectiveDocumentLineCount(const QTextDocument* doc)
{
    if (!doc) return 0;
    const int count = doc->blockCount();
    if (count <= 0) return 0;
    if (count == 1) return doc->firstBlock().text().isEmpty() ? 0 : 1;
    return doc->lastBlock().text().isEmpty() ? (count - 1) : count;
}

bool TextMergeStateController::textMatchesNormalized(const QString& curText, const QString& expectedNorm)
{
    if (curText == expectedNorm) return true;
    if (!expectedNorm.isEmpty() && !expectedNorm.endsWith(QLatin1Char('\n'))
        && curText == expectedNorm + QLatin1Char('\n')) {
        return true;
    }
    return false;
}

QString TextMergeStateController::choiceDisplayName(MergeConflictChoice choice)
{
    switch (choice) {
    case MergeConflictChoice::UseLeft: return trUtf8("左侧");
    case MergeConflictChoice::UseBase: return trUtf8("基准");
    case MergeConflictChoice::UseRight: return trUtf8("右侧");
    case MergeConflictChoice::UseBoth: return trUtf8("先左后右");
    case MergeConflictChoice::UseBothRightFirst: return trUtf8("先右后左");
    }
    return QString();
}

QByteArray TextMergeStateController::buildChoiceReplacement(const QByteArray& baseTxt,
                                                            const QByteArray& leftTxt,
                                                            const QByteArray& rightTxt,
                                                            MergeConflictChoice choice) const
{
    if (choice == MergeConflictChoice::UseBase) return baseTxt;
    if (choice == MergeConflictChoice::UseLeft) return leftTxt;
    if (choice == MergeConflictChoice::UseRight) return rightTxt;
    const QByteArray& first = (choice == MergeConflictChoice::UseBothRightFirst) ? rightTxt : leftTxt;
    const QByteArray& second = (choice == MergeConflictChoice::UseBothRightFirst) ? leftTxt : rightTxt;
    QByteArray out = first;
    if (!out.isEmpty() && !second.isEmpty()
        && !out.endsWith('\n') && !out.endsWith('\r')) {
        out += detectedLineEnding_;
    }
    out += second;
    return out;
}

void TextMergeStateController::clearAll()
{
    anchors_.clear();
    anchorUndo_.clear();
    conflicts_.clear();
    trackedConflicts_.clear();
    activeConflictIndices_.clear();
    currentConflict_ = -1;
    conflictNavigationValid_ = false;
    sections_.clear();
    trackedSections_.clear();
    originalMergedText_.clear();
    choicesModified_ = false;
    mergeSummary_ = textmerge::TextMergeSummary();
    hasSourceConflictHighlight_ = false;
}

void TextMergeStateController::setMergeMetadata(textcodec::Encoding encoding,
                                                bool bom,
                                                const QByteArray& lineEnding,
                                                const QVector<textmerge::TextMergeSection>& sections,
                                                const textmerge::TextMergeSummary& summary)
{
    detectedEncoding_ = encoding;
    detectedBom_ = bom;
    detectedLineEnding_ = lineEnding.isEmpty() ? QByteArray("\n") : lineEnding;
    sections_ = sections;
    mergeSummary_ = summary;
}

void TextMergeStateController::applyMergeCompleted(
    const QByteArray& mergedText,
    const QVector<textmerge::TextMergeConflict>& conflicts,
    QTextDocument* doc)
{
    originalMergedText_ = mergedText.isNull() ? QByteArray("") : mergedText;
    choicesModified_ = false;
    conflicts_ = conflicts;
    trackedConflicts_.clear();
    trackedSections_.clear();
    activeConflictIndices_.clear();
    hasSourceConflictHighlight_ = false;

    const int maxPos = doc ? qMax(0, doc->characterCount() - 1) : 0;
    int scanByte = 0;
    int scanChar = 0;
    const auto advanceToByte = [&](int targetByte) -> int {
        const int clamped = qBound(0, targetByte, originalMergedText_.size());
        if (clamped < scanByte) {
            scanByte = 0;
            scanChar = 0;
        }
        if (clamped > scanByte) {
            scanChar += normalizeNewlinesToLf(
                originalMergedText_.mid(scanByte, clamped - scanByte)).size();
            scanByte = clamped;
        }
        return qMin(scanChar, maxPos);
    };

    trackedConflicts_.reserve(conflicts.size());
    for (int i = 0; i < conflicts.size(); ++i) {
        const textmerge::TextMergeConflict& conflict = conflicts.at(i);
        const int charStart = advanceToByte(static_cast<int>(qMin<quint64>(
            conflict.outputOffset, static_cast<quint64>(originalMergedText_.size()))));
        const int charEnd = advanceToByte(static_cast<int>(qMin<quint64>(
            conflict.outputOffset + conflict.outputLength,
            static_cast<quint64>(originalMergedText_.size()))));
        MergeTrackedConflict tc;
        tc.data = conflict;
        tc.startPos = charStart;
        tc.endPos = charEnd;
        tc.active = rangeContainsConflictMarkers(doc, charStart, charEnd);
        if (tc.active) activeConflictIndices_.append(i);
        trackedConflicts_.append(tc);
    }

    scanByte = 0;
    scanChar = 0;
    trackedSections_.reserve(sections_.size());
    for (const auto& sec : sections_) {
        const int charStart = advanceToByte(static_cast<int>(qMin<quint64>(
            sec.outputOffset, static_cast<quint64>(originalMergedText_.size()))));
        const int charEnd = advanceToByte(static_cast<int>(qMin<quint64>(
            sec.outputOffset + sec.outputLength,
            static_cast<quint64>(originalMergedText_.size()))));
        MergeTrackedSection ts;
        ts.data = sec;
        ts.startPos = charStart;
        ts.endPos = charEnd;
        trackedSections_.append(ts);
    }

    conflictNavigationValid_ = !activeConflictIndices_.isEmpty();
    currentConflict_ = activeConflictIndices_.isEmpty() ? -1 : 0;
}

void TextMergeStateController::onOutputContentsChange(QTextDocument* doc,
                                                      int position,
                                                      int charsRemoved,
                                                      int charsAdded)
{
    if (updatingOutput_ || !doc) return;
    const int maxPos = qMax(0, doc->characterCount() - 1);
    if (!trackedSections_.isEmpty()) {
        adjustOrderedIntervals(trackedSections_, position, charsRemoved, charsAdded, maxPos);
    }
    if (!trackedConflicts_.isEmpty()) {
        adjustOrderedIntervals(trackedConflicts_, position, charsRemoved, charsAdded, maxPos);
    }
}

void TextMergeStateController::syncConflictsAfterEdit(QTextDocument* doc)
{
    if (!doc) return;
    const int maxPos = qMax(0, doc->characterCount() - 1);
    QVector<QPair<int, int>> ownedRanges;
    activeConflictIndices_.clear();

    for (int i = 0; i < trackedConflicts_.size(); ++i) {
        MergeTrackedConflict& tc = trackedConflicts_[i];
        const int s = qBound(0, tc.startPos, maxPos);
        const int e = qBound(s, tc.endPos, maxPos);
        if (tc.active && s < e && rangeContainsConflictMarkers(doc, s, e)) {
            tc.startPos = s;
            tc.endPos = e;
            ownedRanges.append(qMakePair(s, e));
            activeConflictIndices_.append(i);
        } else {
            tc.active = false;
        }
    }

    const QVector<QPair<int, int>> docMarkers = scanConflictMarkerRanges(doc);
    if (docMarkers.size() > ownedRanges.size()) {
        const auto normForCompare = [](const QByteArray& raw) -> QString {
            QString s = normalizeNewlinesToLf(raw);
            if (!s.isEmpty() && !s.endsWith(QLatin1Char('\n'))) s.append(QLatin1Char('\n'));
            return s;
        };
        for (const auto& range : docMarkers) {
            bool alreadyOwned = false;
            for (const auto& owned : ownedRanges) {
                if (qAbs(owned.first - range.first) <= 1 && qAbs(owned.second - range.second) <= 1) {
                    alreadyOwned = true;
                    break;
                }
            }
            if (alreadyOwned) continue;
            QTextCursor c(doc);
            c.setPosition(range.first);
            c.setPosition(range.second, QTextCursor::KeepAnchor);
            const QString blockText = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
            QString parsedLeft, parsedBase, parsedRight;
            bool hasBaseMarker = false;
            if (!parseConflictMarkerBlock(blockText, &parsedLeft, &parsedBase, &parsedRight, &hasBaseMarker)) {
                continue;
            }
            int bestMatch = -1;
            int bestDist = (std::numeric_limits<int>::max)();
            for (int i = 0; i < trackedConflicts_.size(); ++i) {
                if (trackedConflicts_.at(i).active) continue;
                const auto& data = trackedConflicts_.at(i).data;
                if (parsedLeft != normForCompare(data.leftText)
                    || parsedRight != normForCompare(data.rightText)) {
                    continue;
                }
                if (hasBaseMarker && parsedBase != normForCompare(data.baseText)) {
                    continue;
                }
                const int dist = qAbs(trackedConflicts_.at(i).startPos - range.first);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestMatch = i;
                }
            }
            if (bestMatch >= 0) {
                MergeTrackedConflict& tc = trackedConflicts_[bestMatch];
                tc.startPos = range.first;
                tc.endPos = range.second;
                tc.active = true;
                ownedRanges.append(range);
            }
        }
        activeConflictIndices_.clear();
        for (int i = 0; i < trackedConflicts_.size(); ++i) {
            if (trackedConflicts_.at(i).active) activeConflictIndices_.append(i);
        }
    }

    conflictNavigationValid_ = !activeConflictIndices_.isEmpty();
    if (activeConflictIndices_.isEmpty()) {
        currentConflict_ = -1;
        hasSourceConflictHighlight_ = false;
    } else if (currentConflict_ < 0 || currentConflict_ >= activeConflictIndices_.size()) {
        currentConflict_ = activeConflictIndices_.size() - 1;
    }
}

void TextMergeStateController::syncSectionsAfterEdit(QTextDocument* doc)
{
    if (!doc) return;
    const int maxPos = qMax(0, doc->characterCount() - 1);
    for (MergeTrackedSection& ts : trackedSections_) {
        if (ts.data.conflictIndex >= 0 && ts.data.conflictIndex < trackedConflicts_.size()) {
            const MergeTrackedConflict& tc = trackedConflicts_.at(ts.data.conflictIndex);
            if (tc.active) {
                ts.startPos = qBound(0, tc.startPos, maxPos);
                ts.endPos = qBound(ts.startPos, tc.endPos, maxPos);
                ts.hasManualChoice = false;
            }
        }
    }
}

MergeApplyResult TextMergeStateController::applyConflictChoice(QTextDocument* doc,
                                                               bool hasBase,
                                                               MergeConflictChoice choice)
{
    MergeApplyResult result;
    if (!doc || !conflictNavigationValid_ || currentConflict_ < 0
        || currentConflict_ >= activeConflictIndices_.size()) {
        return result;
    }
    const int idx = activeConflictIndices_.at(currentConflict_);
    for (int s = 0; s < trackedSections_.size(); ++s) {
        if (trackedSections_.at(s).data.conflictIndex == idx) {
            MergeTrackedConflict& tc = trackedConflicts_[idx];
            if (tc.startPos >= tc.endPos
                || !rangeContainsConflictMarkers(doc, tc.startPos, tc.endPos)) {
                syncConflictsAfterEdit(doc);
                syncSectionsAfterEdit(doc);
                return result;
            }
            trackedSections_[s].startPos = tc.startPos;
            trackedSections_[s].endPos = tc.endPos;
            return applySectionChoice(doc, hasBase, s, choice);
        }
    }

    MergeTrackedConflict& tc = trackedConflicts_[idx];
    const int startPos = tc.startPos;
    const int endPos = tc.endPos;
    if (startPos >= endPos || !rangeContainsConflictMarkers(doc, startPos, endPos)) {
        syncConflictsAfterEdit(doc);
        syncSectionsAfterEdit(doc);
        return result;
    }

    const QByteArray replacement = buildChoiceReplacement(
        tc.data.baseText, tc.data.leftText, tc.data.rightText, choice);
    const QString replacementText = normalizeNewlinesToLf(replacement);

    QTextCursor edit(doc);
    edit.beginEditBlock();
    edit.setPosition(startPos);
    edit.setPosition(endPos, QTextCursor::KeepAnchor);
    edit.insertText(replacementText);
    edit.endEditBlock();

    choicesModified_ = true;
    syncConflictsAfterEdit(doc);
    syncSectionsAfterEdit(doc);
    result.applied = true;
    result.wasActiveConflict = true;
    result.updatedCursor = edit;
    result.allResolved = activeConflictIndices_.isEmpty();
    if (result.allResolved) {
        result.statusMessage = trUtf8("所有冲突均已处理（Ctrl+Z 可撤销）；可检查结果并保存。");
    } else {
        result.needsReselect = true;
        result.statusMessage = trUtf8("已采用当前选择，剩余 %1 个冲突（Ctrl+Z 可撤销）。")
                                   .arg(activeConflictIndices_.size());
    }
    return result;
}

MergeApplyResult TextMergeStateController::applySectionChoice(QTextDocument* doc,
                                                              bool hasBase,
                                                              int sectionIndex,
                                                              MergeConflictChoice choice)
{
    MergeApplyResult result;
    if (!doc || sectionIndex < 0 || sectionIndex >= trackedSections_.size()) return result;
    if (choice == MergeConflictChoice::UseBase && !hasBase) return result;

    MergeTrackedSection& ts = trackedSections_[sectionIndex];
    if (ts.data.source == textmerge::SectionSource::Common) return result;

    const int maxPos = qMax(0, doc->characterCount() - 1);
    const int startPos = qBound(0, ts.startPos, maxPos);
    const int endPos = qBound(startPos, ts.endPos, maxPos);
    if (startPos > endPos) return result;

    const bool wasActiveConflict = ts.data.conflictIndex >= 0
        && ts.data.conflictIndex < trackedConflicts_.size()
        && trackedConflicts_.at(ts.data.conflictIndex).active;

    const QByteArray replacement = buildChoiceReplacement(
        ts.data.baseText, ts.data.leftText, ts.data.rightText, choice);
    QString replacementText = normalizeNewlinesToLf(replacement);

    if (endPos < maxPos && endPos > startPos && !replacementText.isEmpty()
        && !replacementText.endsWith(QLatin1Char('\n'))) {
        QTextCursor chk(doc);
        chk.setPosition(endPos - 1);
        chk.setPosition(endPos, QTextCursor::KeepAnchor);
        if (chk.selectedText() == QString(QChar::ParagraphSeparator)) {
            replacementText.append(QLatin1Char('\n'));
        }
    }

    ts.lastChoice = choice;
    ts.hasManualChoice = true;
    QTextCursor edit(doc);
    edit.beginEditBlock();
    edit.setPosition(startPos);
    edit.setPosition(endPos, QTextCursor::KeepAnchor);
    edit.insertText(replacementText);
    edit.endEditBlock();

    choicesModified_ = true;
    syncConflictsAfterEdit(doc);
    syncSectionsAfterEdit(doc);

    result.applied = true;
    result.wasActiveConflict = wasActiveConflict;
    result.updatedCursor = edit;
    result.allResolved = activeConflictIndices_.isEmpty();
    const QString name = choiceDisplayName(choice);
    if (result.allResolved) {
        result.statusMessage =
            trUtf8("已采纳%1内容（Ctrl+Z 可撤销）；当前无待解冲突，可检查结果并保存。").arg(name);
    } else if (wasActiveConflict) {
        result.needsReselect = true;
        result.statusMessage =
            trUtf8("已采纳%1内容，剩余 %2 个冲突（Ctrl+Z 可撤销）。")
                .arg(name).arg(activeConflictIndices_.size());
    } else {
        result.statusMessage =
            trUtf8("已切换此区块为%1内容（Ctrl+Z 可撤销），仍有 %2 个冲突待处理。")
                .arg(name).arg(activeConflictIndices_.size());
    }
    return result;
}

MergeApplyResult TextMergeStateController::adoptSnippet(QTextDocument* doc,
                                                        const QTextCursor& outputCursor,
                                                        const QString& snippet,
                                                        bool rightSide)
{
    MergeApplyResult result;
    if (!doc || snippet.isEmpty()) return result;
    const QString sideLabel = rightSide ? trUtf8("右侧") : trUtf8("左侧");
    if (conflictNavigationValid_ && currentConflict_ >= 0
        && currentConflict_ < activeConflictIndices_.size()
        && !outputCursor.hasSelection()) {
        const int idx = activeConflictIndices_.at(currentConflict_);
        const MergeTrackedConflict& tc = trackedConflicts_.at(idx);
        const int startPos = tc.startPos;
        const int endPos = tc.endPos;
        if (startPos < endPos && rangeContainsConflictMarkers(doc, startPos, endPos)) {
            QTextCursor edit(doc);
            edit.beginEditBlock();
            edit.setPosition(startPos);
            edit.setPosition(endPos, QTextCursor::KeepAnchor);
            edit.insertText(snippet);
            edit.endEditBlock();
            choicesModified_ = true;
            syncConflictsAfterEdit(doc);
            syncSectionsAfterEdit(doc);
            result.applied = true;
            result.wasActiveConflict = true;
            result.updatedCursor = edit;
            result.allResolved = activeConflictIndices_.isEmpty();
            result.statusMessage = result.allResolved
                ? trUtf8("已采用%1选区解决全部冲突（Ctrl+Z 可撤销）；可检查结果并保存。").arg(sideLabel)
                : trUtf8("已采用%1选区，剩余 %2 个冲突（Ctrl+Z 可撤销）。")
                      .arg(sideLabel).arg(activeConflictIndices_.size());
            return result;
        }
    }
    QTextCursor outCursor = outputCursor;
    outCursor.beginEditBlock();
    outCursor.insertText(snippet);
    outCursor.endEditBlock();
    result.applied = true;
    result.updatedCursor = outCursor;
    result.statusMessage = trUtf8("已将%1选区插入合并结果光标处。").arg(sideLabel);
    return result;
}

bool TextMergeStateController::addAnchor(bool twoWay,
                                         bool rightSide,
                                         quint64 firstMaxLines,
                                         quint64 secondMaxLines,
                                         quint64 baseLine,
                                         quint64 sideLine,
                                         QString* statusOut,
                                         QString* errorOut)
{
    if (baseLine == 0 || sideLine == 0
        || (firstMaxLines > 0 && baseLine > firstMaxLines)
        || (secondMaxLines > 0 && sideLine > secondMaxLines)) {
        if (errorOut) *errorOut = trUtf8("手工对齐行号超出当前预览范围。");
        return false;
    }
    for (const textmerge::MergeAnchor& existing : anchors_) {
        if (!twoWay && existing.rightSide != rightSide) continue;
        if (existing.baseLine == baseLine || existing.sideLine == sideLine) {
            if (errorOut) *errorOut = trUtf8("该行已存在手工对齐锚点，请先撤销或清空后重设。");
            return false;
        }
        if ((existing.baseLine < baseLine && existing.sideLine > sideLine)
            || (existing.baseLine > baseLine && existing.sideLine < sideLine)) {
            if (errorOut) *errorOut = trUtf8("新的手工对齐锚点与已有锚点交叉冲突，已拒绝。");
            return false;
        }
    }
    anchorUndo_.append(anchors_);
    textmerge::MergeAnchor anchor;
    anchor.rightSide = twoWay ? true : rightSide;
    anchor.baseLine = baseLine;
    anchor.sideLine = sideLine;
    anchors_.append(anchor);
    if (statusOut) {
        if (twoWay) {
            *statusOut = trUtf8("已锚定左侧第 %1 行 ↔ 右侧第 %2 行（当前共 %3 处手工对齐），点击“开始合并”重算。")
                             .arg(baseLine).arg(sideLine).arg(anchors_.size());
        } else {
            const QString sideLabel = rightSide ? trUtf8("右侧") : trUtf8("左侧");
            *statusOut = trUtf8("已锚定%1第 %2 行 ↔ 基准第 %3 行（当前共 %4 处手工对齐），点击“开始合并”重算。")
                             .arg(sideLabel).arg(sideLine).arg(baseLine).arg(anchors_.size());
        }
    }
    return true;
}

bool TextMergeStateController::undoAnchor(QString* statusOut)
{
    if (anchorUndo_.isEmpty()) return false;
    anchors_ = anchorUndo_.takeLast();
    if (statusOut) {
        *statusOut = trUtf8("已撤销上一步手工对齐，剩余 %1 处锚点。").arg(anchors_.size());
    }
    return true;
}

void TextMergeStateController::clearAnchors()
{
    if (!anchors_.isEmpty()) {
        anchorUndo_.append(anchors_);
        anchors_.clear();
    }
}

bool TextMergeStateController::setOutputPath(const QString& path)
{
    outputPath_ = path.trimmed();
    outputSnapshot_ = atomicwriter::FileSnapshot();
    if (!outputPath_.isEmpty()) {
        if (QFileInfo::exists(outputPath_)) {
            atomicwriter::captureSnapshot(outputPath_, &outputSnapshot_);
        }
        return true;
    }
    return false;
}

bool TextMergeStateController::commitSavedText(const QString& path,
                                               const QString& textToSave,
                                               const QByteArray& utf8Check,
                                               QString* errorOut)
{
    const QString parentDir = QFileInfo(path).absolutePath();
    if (!parentDir.isEmpty()) {
        QDir().mkpath(parentDir);
    }
    const QByteArray encoded = textcodec::encodeText(
        textToSave, detectedEncoding_, detectedBom_, detectedLineEnding_);
    const QString absTarget = QFileInfo(path).absoluteFilePath();
    const atomicwriter::FileSnapshot* expectedSnap =
        (outputSnapshot_.valid && outputSnapshot_.path.compare(absTarget, Qt::CaseInsensitive) == 0)
            ? &outputSnapshot_
            : nullptr;
    atomicwriter::FileSnapshot refreshedSnap;
    if (!textmerge::saveMergedText(path, encoded, errorOut, expectedSnap, &refreshedSnap)) {
        return false;
    }
    outputSnapshot_ = refreshedSnap;
    originalMergedText_ = utf8Check;
    choicesModified_ = false;
    return true;
}

bool TextMergeStateController::hasUnsavedChanges(const QTextDocument* doc) const
{
    return (doc && doc->isModified()) || choicesModified_;
}

bool TextMergeStateController::consumeDirtyChange(const QTextDocument* doc, bool* outDirty)
{
    const bool dirty = hasUnsavedChanges(doc);
    if (dirty == lastDirty_) return false;
    lastDirty_ = dirty;
    if (outDirty) *outDirty = dirty;
    return true;
}

QString TextMergeStateController::buildSummaryText() const
{
    if (originalMergedText_.isNull()) {
        return QString();
    }
    const int autoTotal = mergeSummary_.autoLeftCount + mergeSummary_.autoRightCount
        + mergeSummary_.autoBothSameCount + mergeSummary_.autoMergedCount;
    const int totalConflicts = conflicts_.size();
    const int remaining = activeConflictIndices_.size();
    const int resolved = qMax(0, totalConflicts - remaining);
    const QString smartPart = mergeSummary_.autoMergedCount > 0
        ? trUtf8(" · 智能合并 %1").arg(mergeSummary_.autoMergedCount)
        : QString();

    if (totalConflicts > 0) {
        return trUtf8("自动合并 %1（左 %2 · 右 %3%4%5） · 冲突 %6 / %7（待解 %8）")
            .arg(autoTotal)
            .arg(mergeSummary_.autoLeftCount)
            .arg(mergeSummary_.autoRightCount)
            .arg(mergeSummary_.autoBothSameCount > 0
                     ? trUtf8(" · 同改 %1").arg(mergeSummary_.autoBothSameCount)
                     : QString())
            .arg(smartPart)
            .arg(resolved)
            .arg(totalConflicts)
            .arg(remaining);
    }
    if (autoTotal > 0) {
        return trUtf8("已自动合并 %1 处（左 %2 · 右 %3%4%5） · 零冲突")
            .arg(autoTotal)
            .arg(mergeSummary_.autoLeftCount)
            .arg(mergeSummary_.autoRightCount)
            .arg(mergeSummary_.autoBothSameCount > 0
                     ? trUtf8(" · 同改 %1").arg(mergeSummary_.autoBothSameCount)
                     : QString())
            .arg(smartPart);
    }
    return trUtf8("内容一致 · 零冲突");
}

void TextMergeStateController::setSourceConflictHighlight(const textmerge::TextMergeConflict& conflict)
{
    hasSourceConflictHighlight_ = true;
    highlightedConflict_ = conflict;
}

void TextMergeStateController::clearSourceConflictHighlight()
{
    hasSourceConflictHighlight_ = false;
}

QString TextMergeStateController::decodeSourcePreviewFile(const QString& filePath, bool* ok)
{
    constexpr qint64 kMaxSourcePreviewBytes = static_cast<qint64>(textmerge::kDefaultMaxInputBytes);
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (ok) *ok = false;
        return trUtf8("无法读取预览");
    }
    QByteArray bytes = file.read(kMaxSourcePreviewBytes + 1);
    const bool truncated = bytes.size() > kMaxSourcePreviewBytes;
    if (truncated) bytes.truncate(kMaxSourcePreviewBytes);
    QString content;
    textcodec::Encoding enc = textcodec::Encoding::Utf8;
    bool hasBom = false;
    if (!truncated && textcodec::decodeBytes(bytes, &content, &enc, &hasBom)) {
        // Full multi-encoding decode.
    } else {
        content = textcodec::decodePreview(bytes, truncated);
    }
    bool longLineTrunc = false;
    content = textsessioncodec::truncateLongLinesForPreview(content, &longLineTrunc);
    if (truncated) {
        content += trUtf8("\n\n—— 文件超过 64 MiB，仅预览前 64 MiB ——");
    }
    if (ok) *ok = true;
    return content;
}

MergeConflictChoice TextMergeStateController::resolveGutterClickChoice(int sectionIndex,
                                                                       int column,
                                                                       bool hasBase) const
{
    if (column == 0) return MergeConflictChoice::UseLeft;
    if (column == 1) return MergeConflictChoice::UseBase;
    if (column == 2) return MergeConflictChoice::UseRight;
    const auto& ts = trackedSections_.at(sectionIndex);
    const bool isConflict = ts.data.conflictIndex >= 0
        && ts.data.conflictIndex < trackedConflicts_.size()
        && trackedConflicts_.at(ts.data.conflictIndex).active;
    if (isConflict) return MergeConflictChoice::UseLeft;
    const MergeConflictChoice cur = ts.hasManualChoice ? ts.lastChoice
        : (ts.data.source == textmerge::SectionSource::Right ? MergeConflictChoice::UseRight
           : ((ts.data.source == textmerge::SectionSource::BothSame
               || ts.data.source == textmerge::SectionSource::AutoMerged)
                  ? MergeConflictChoice::UseBoth
                  : MergeConflictChoice::UseLeft));
    if (cur == MergeConflictChoice::UseLeft) return hasBase ? MergeConflictChoice::UseBase : MergeConflictChoice::UseRight;
    if (cur == MergeConflictChoice::UseBase) return MergeConflictChoice::UseRight;
    if (cur == MergeConflictChoice::UseRight) return MergeConflictChoice::UseBoth;
    if (cur == MergeConflictChoice::UseBoth) return MergeConflictChoice::UseBothRightFirst;
    return MergeConflictChoice::UseLeft;
}

QJsonObject TextMergeStateController::buildSessionState(const QString& basePath,
                                                        const QString& leftPath,
                                                        const QString& rightPath,
                                                        bool ignoreWs,
                                                        bool ignoreCase,
                                                        bool ignoreComments) const
{
    return {{QStringLiteral("basePathEdit"), basePath},
            {QStringLiteral("leftPathEdit"), leftPath},
            {QStringLiteral("rightPathEdit"), rightPath},
            {QStringLiteral("mergeIgnoreWhitespace"), ignoreWs},
            {QStringLiteral("mergeIgnoreCase"), ignoreCase},
            {QStringLiteral("mergeIgnoreComments"), ignoreComments}};
}

textmerge::TextMergeResult TextMergeStateController::runMergeWorker(
    const QString& basePath,
    const QString& leftPath,
    const QString& rightPath,
    const textmerge::TextMergeOptions& options,
    const std::atomic_bool& canceled,
    const std::function<void(int, int, const QString&)>& report)
{
    return textmerge::mergeTextFiles(
        basePath, leftPath, rightPath, options,
        [&canceled]() { return canceled.load(std::memory_order_acquire); },
        [&report](const textmerge::TextMergeProgress& progress) {
            const int pct = progress.totalInputBytes == 0 ? 1000
                : static_cast<int>(qMin<quint64>(1000, progress.inputBytesRead * 1000 / progress.totalInputBytes));
            if (report) {
                report(pct, 1000,
                       trUtf8("已读取 %1 / %2 字节，已发现 %3 个冲突。")
                           .arg(QString::number(progress.inputBytesRead))
                           .arg(QString::number(progress.totalInputBytes))
                           .arg(QString::number(progress.conflictsFound)));
            }
        });
}

QString TextMergeStateController::confirmUnsavedMerge(QWidget* parent,
                                                      const QString& title,
                                                      const QString& message,
                                                      int* choiceOut)
{
    QMessageBox prompt(QMessageBox::Question, title, message,
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, parent);
    prompt.button(QMessageBox::Save)->setText(trUtf8("保存"));
    prompt.button(QMessageBox::Discard)->setText(trUtf8("放弃修改"));
    prompt.button(QMessageBox::Cancel)->setText(trUtf8("取消"));
    prompt.setDefaultButton(QMessageBox::Cancel);
    const int choice = prompt.exec();
    if (choiceOut) *choiceOut = choice;
    return QString();
}
