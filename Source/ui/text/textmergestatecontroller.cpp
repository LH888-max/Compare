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
