#include "texteditcontroller.h"
#include "textaligncontroller.h"
#include "textfindbar.h"
#include "textpatch.h"
#include "textpreviewedit.h"
#include "i18n.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>

namespace {


bool buildFindMatcher(const QString& needle,
                      bool caseSensitive,
                      bool wholeWord,
                      bool useRegex,
                      QRegularExpression* regexOut,
                      QString* errorOut)
{
    QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
    if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
    if (useRegex) {
        const QString pattern = wholeWord ? QStringLiteral("\\b(?:%1)\\b").arg(needle) : needle;
        QRegularExpression re(pattern, opts);
        if (!re.isValid()) {
            if (errorOut) *errorOut = re.errorString();
            return false;
        }
        *regexOut = re;
        return true;
    }
    const QString escaped = QRegularExpression::escape(needle);
    *regexOut = QRegularExpression(wholeWord ? QStringLiteral("\\b%1\\b").arg(escaped) : escaped, opts);
    return true;
}

struct FindMatchHit {
    bool isRight = false;
    int start = 0;
    int end = 0;
};

bool rangeTouchesPlaceholder(TextPreviewEdit* editor, int start, int end)
{
    QTextDocument* doc = editor->document();
    const int sBlk = doc->findBlock(start).blockNumber();
    const int eBlk = doc->findBlock(end > start ? end - 1 : start).blockNumber();
    for (int b = sBlk; b <= eBlk; ++b) {
        if (editor->sourceLineAt(b) == 0) return true;
    }
    return false;
}

QSet<int> buildDiffBlockSet(const QVector<int>* blocks)
{
    QSet<int> set;
    if (!blocks) return set;
    set.reserve(blocks->size());
    for (int b : *blocks) {
        if (b >= 0) set.insert(b);
    }
    return set;
}

bool rangeIntersectsDiffBlocks(TextPreviewEdit* editor,
                               int start,
                               int end,
                               const QSet<int>& diffSet)
{
    if (!editor || !editor->document() || diffSet.isEmpty()) return false;
    QTextDocument* doc = editor->document();
    const int sBlk = doc->findBlock(start).blockNumber();
    const int eBlk = doc->findBlock(end > start ? end - 1 : start).blockNumber();
    for (int b = sBlk; b <= eBlk; ++b) {
        if (diffSet.contains(b)) return true;
    }
    return false;
}

QVector<FindMatchHit> collectPaneMatches(TextPreviewEdit* editor,
                                         bool isRight,
                                         const QRegularExpression& re,
                                         const QVector<int>* diffBlocks = nullptr,
                                         bool diffOnly = false,
                                         int maxCount = 50000)
{
    QVector<FindMatchHit> hits;
    if (!editor || !editor->document()) return hits;
    const QSet<int> diffSet = diffOnly ? buildDiffBlockSet(diffBlocks) : QSet<int>{};
    if (diffOnly && diffSet.isEmpty()) return hits;
    const QString content = editor->toPlainText();
    if (content.isEmpty()) return hits;
    auto it = re.globalMatch(content);
    while (it.hasNext() && hits.size() < maxCount) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedLength() <= 0) continue;
        const int s = static_cast<int>(m.capturedStart());
        const int e = static_cast<int>(m.capturedEnd());
        if (rangeTouchesPlaceholder(editor, s, e)) continue;
        if (diffOnly && !rangeIntersectsDiffBlocks(editor, s, e, diffSet)) continue;
        hits.append({isRight, s, e});
    }
    return hits;
}

} // namespace

void TextEditController::showFindBar(bool withReplace)
{
    if (!findBar_) return;
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == rightPreview_ || rightPreview_->isAncestorOf(focus))) lastFocusedRight_ = true;
    else if (focus && (focus == leftPreview_ || leftPreview_->isAncestorOf(focus))) lastFocusedRight_ = false;
    TextPreviewEdit* focused = lastFocusedRight_ ? rightPreview_ : leftPreview_;
    const QString sel = focused ? focused->textCursor().selectedText() : QString();
    if (!sel.isEmpty() && !sel.contains(QChar(0x2029)) && sel.size() <= 200) findBar_->setNeedle(sel);
    findBar_->open(withReplace);
    updateFindMatchSummary();
}

void TextEditController::updateFindMatchSummary()
{
    if (!findBar_ || !findBar_->isVisible()) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) { findBar_->clearStatus(); return; }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(), findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(i18n::tr("正则无效：") + err);
        return;
    }
    int total = 0;
    const bool diffOnly = findBar_->diffLinesOnly();
    const auto scope = findBar_->scope();
    if (scope == TextFindBar::Scope::BothPanes) {
        total = collectPaneMatches(leftPreview_, false, re, diffBlocksLeft_, diffOnly).size()
            + collectPaneMatches(rightPreview_, true, re, diffBlocksRight_, diffOnly).size();
    } else if (scope == TextFindBar::Scope::LeftOnly) {
        total = collectPaneMatches(leftPreview_, false, re, diffBlocksLeft_, diffOnly).size();
    } else if (scope == TextFindBar::Scope::RightOnly) {
        total = collectPaneMatches(rightPreview_, true, re, diffBlocksRight_, diffOnly).size();
    } else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        const bool isR = (active == rightPreview_);
        total = collectPaneMatches(active, isR, re, isR ? diffBlocksRight_ : diffBlocksLeft_, diffOnly).size();
    }
    if (total > 0) {
        findBar_->setStatusText(diffOnly ? i18n::tr("差异行共 %1 处匹配").arg(total)
                                         : i18n::tr("共 %1 处匹配").arg(total));
    } else {
        findBar_->setStatusText(diffOnly ? i18n::tr("差异行中未找到匹配项")
                                         : i18n::tr("未找到匹配项"));
    }
}

void TextEditController::runFind(bool backwards)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) { findBar_->clearStatus(); return; }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(), findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(i18n::tr("正则无效：") + err);
        return;
    }
    const bool diffOnly = findBar_->diffLinesOnly();
    const auto scope = findBar_->scope();
    QVector<FindMatchHit> hits;
    if (scope == TextFindBar::Scope::BothPanes) {
        hits = collectPaneMatches(leftPreview_, false, re, diffBlocksLeft_, diffOnly);
        hits += collectPaneMatches(rightPreview_, true, re, diffBlocksRight_, diffOnly);
    } else if (scope == TextFindBar::Scope::LeftOnly) {
        hits = collectPaneMatches(leftPreview_, false, re, diffBlocksLeft_, diffOnly);
    } else if (scope == TextFindBar::Scope::RightOnly) {
        hits = collectPaneMatches(rightPreview_, true, re, diffBlocksRight_, diffOnly);
    } else {
        TextPreviewEdit* active = lastFocusedRight_ ? rightPreview_ : leftPreview_;
        const bool isR = (active == rightPreview_);
        hits = collectPaneMatches(active, isR, re, isR ? diffBlocksRight_ : diffBlocksLeft_, diffOnly);
    }
    if (hits.isEmpty()) {
        findBar_->setStatusText(diffOnly ? i18n::tr("差异行中未找到匹配项") : i18n::tr("未找到匹配项"));
        return;
    }
    const bool curIsRight = scope == TextFindBar::Scope::RightOnly ? true : (scope == TextFindBar::Scope::LeftOnly ? false : lastFocusedRight_);
    const QTextCursor cur = (curIsRight ? rightPreview_ : leftPreview_)->textCursor();
    const int curStart = cur.selectionStart(), curEnd = cur.selectionEnd();
    int chosen = -1;
    if (!backwards) {
        for (int i = 0; i < hits.size(); ++i) {
            const auto& h = hits.at(i);
            if ((scope == TextFindBar::Scope::BothPanes && ((h.isRight && !curIsRight) || (h.isRight == curIsRight && h.start >= curEnd)))
                || (scope != TextFindBar::Scope::BothPanes && h.start >= curEnd)) { chosen = i; break; }
        }
        if (chosen < 0) chosen = 0;
    } else {
        for (int i = hits.size() - 1; i >= 0; --i) {
            const auto& h = hits.at(i);
            if ((scope == TextFindBar::Scope::BothPanes && ((!h.isRight && curIsRight) || (h.isRight == curIsRight && h.end <= curStart)))
                || (scope != TextFindBar::Scope::BothPanes && h.end <= curStart)) { chosen = i; break; }
        }
        if (chosen < 0) chosen = hits.size() - 1;
    }
    const auto& hit = hits.at(chosen);
    TextPreviewEdit* target = hit.isRight ? rightPreview_ : leftPreview_;
    lastFocusedRight_ = hit.isRight;
    QTextCursor sel(target->document());
    sel.setPosition(hit.start);
    sel.setPosition(hit.end, QTextCursor::KeepAnchor);
    target->setTextCursor(sel);
    target->centerCursor();
    const int blk = target->document()->findBlock(hit.start).blockNumber();
    const quint64 fileLine = target->sourceLineAt(blk);
    findBar_->setStatusText(i18n::tr("%1 / %2 · %3第 %4 行")
                                .arg(chosen + 1).arg(hits.size())
                                .arg(hit.isRight ? i18n::tr("右 ") : i18n::tr("左 "))
                                .arg(fileLine > 0 ? fileLine : static_cast<quint64>(blk + 1)));
}

int TextEditController::runReplace(bool replaceAll, bool* outNeedsOpenEditor)
{
    if (outNeedsOpenEditor) *outNeedsOpenEditor = false;
    if (!findBar_) return 0;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) { findBar_->setStatusText(i18n::tr("请输入查找内容")); return 0; }
    if (!inlineEditing_) {
        if (outNeedsOpenEditor) *outNeedsOpenEditor = true;
        return 0;
    }
    QRegularExpression re;
    QString err;
    if (!buildFindMatcher(needle, findBar_->caseSensitive(), findBar_->wholeWord(), findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(i18n::tr("正则无效：") + err);
        return 0;
    }
    const QString replacement = findBar_->replacement();
    const bool useRegex = findBar_->useRegex();
    const bool diffOnly = findBar_->diffLinesOnly();
    const auto scope = findBar_->scope();
    QVector<TextPreviewEdit*> targets;
    if (scope == TextFindBar::Scope::LeftOnly) targets.append(leftPreview_);
    else if (scope == TextFindBar::Scope::RightOnly) targets.append(rightPreview_);
    else if (scope == TextFindBar::Scope::BothPanes && replaceAll) { targets.append(leftPreview_); targets.append(rightPreview_); }
    else targets.append(lastFocusedRight_ ? rightPreview_ : leftPreview_);
    QVector<TextPreviewEdit*> writableTargets;
    writableTargets.reserve(targets.size());
    for (TextPreviewEdit* t : targets) {
        if (t && !t->isReadOnly()) writableTargets.append(t);
    }
    if (writableTargets.isEmpty()) {
        findBar_->setStatusText(i18n::tr("目标侧已设为只读锁定，无法替换。"));
        return 0;
    }
    targets = std::move(writableTargets);
    int replaced = 0;
    if (!replaceAll) {
        TextPreviewEdit* target = targets.first();
        const bool isR = (target == rightPreview_);
        const QSet<int> diffSet = diffOnly ? buildDiffBlockSet(isR ? diffBlocksRight_ : diffBlocksLeft_) : QSet<int>{};
        QTextCursor cur = target->textCursor();
        const bool diffAllowed = !diffOnly || rangeIntersectsDiffBlocks(target, cur.selectionStart(), cur.selectionEnd(), diffSet);
        if (cur.hasSelection() && diffAllowed && !rangeTouchesPlaceholder(target, cur.selectionStart(), cur.selectionEnd())) {
            const QString sel = cur.selectedText();
            const QRegularExpressionMatch m = re.match(sel);
            if (m.hasMatch() && m.capturedLength() == sel.size()) {
                cur.beginEditBlock();
                cur.insertText(useRegex ? TextFindBar::expandRegexReplacement(replacement, m) : replacement);
                cur.endEditBlock();
                target->setTextCursor(cur);
                replaced = 1;
            }
        }
        runFind(false);
    } else {
        for (TextPreviewEdit* target : targets) {
            const bool isR = (target == rightPreview_);
            const auto hits = collectPaneMatches(target, isR, re, isR ? diffBlocksRight_ : diffBlocksLeft_, diffOnly);
            if (hits.isEmpty()) continue;
            QTextCursor editCur(target->document());
            editCur.beginEditBlock();
            for (int i = hits.size() - 1; i >= 0; --i) {
                const auto& h = hits.at(i);
                editCur.setPosition(h.start);
                editCur.setPosition(h.end, QTextCursor::KeepAnchor);
                const QString rep = useRegex ? TextFindBar::expandRegexReplacement(replacement, re.match(editCur.selectedText())) : replacement;
                editCur.insertText(rep);
                ++replaced;
            }
            editCur.endEditBlock();
        }
    }
    if (replaced > 0) {
        findBar_->setStatusText(diffOnly ? i18n::tr("已在差异行中替换 %1 处").arg(replaced)
                                         : i18n::tr("已替换 %1 处").arg(replaced));
    } else if (replaceAll) {
        findBar_->setStatusText(diffOnly ? i18n::tr("差异行中未找到匹配项") : i18n::tr("未找到匹配项"));
    }
    return replaced;
}

bool TextEditController::currentTextPairForPatch(const QString& leftPath,
                                                 const QString& rightPath,
                                                 QString* leftTextOut,
                                                 QString* rightTextOut,
                                                 QString* error) const
{
    if (!leftTextOut || !rightTextOut) return false;
    if (inlineEditing_ && alignController_) {
        *leftTextOut = alignController_->realText(false);
        *rightTextOut = alignController_->realText(true);
        return true;
    }
    if (!leftPath.isEmpty() || !rightPath.isEmpty()) {
        textedit::TextDocumentSnapshot lSnap, rSnap;
        QString ioErr;
        if (!leftPath.isEmpty() && !textedit::loadTextDocument(leftPath, 32ull * 1024ull * 1024ull, &lSnap, &ioErr)) {
            if (error) *error = i18n::tr("无法读取左侧文件：") + ioErr;
            return false;
        }
        if (!rightPath.isEmpty() && !textedit::loadTextDocument(rightPath, 32ull * 1024ull * 1024ull, &rSnap, &ioErr)) {
            if (error) *error = i18n::tr("无法读取右侧文件：") + ioErr;
            return false;
        }
        *leftTextOut = lSnap.text;
        *rightTextOut = rSnap.text;
        return true;
    }
    *leftTextOut = leftPreview_->toPlainText();
    *rightTextOut = rightPreview_->toPlainText();
    return true;
}

bool TextEditController::exportUnifiedPatchTo(const QString& patchPath,
                                              const QString& leftPath,
                                              const QString& rightPath,
                                              int contextLines,
                                              QString* error) const
{
    QString leftText, rightText;
    if (!currentTextPairForPatch(leftPath, rightPath, &leftText, &rightText, error)) return false;
    textpatch::PatchOptions opts;
    opts.contextLines = contextLines;
    opts.leftLabel = leftPath.isEmpty() ? QStringLiteral("a/left.txt") : (QStringLiteral("a/") + QFileInfo(leftPath).fileName());
    opts.rightLabel = rightPath.isEmpty() ? QStringLiteral("b/right.txt") : (QStringLiteral("b/") + QFileInfo(rightPath).fileName());
    const QString patch = textpatch::buildUnifiedPatchFromText(leftText, rightText, opts);
    if (patch.isEmpty()) {
        if (error) *error = i18n::tr("左右文本完全一致，没有可导出的差异补丁。");
        return false;
    }
    return textpatch::saveUnifiedPatch(patchPath, patch, error);
}

bool TextEditController::applyUnifiedPatchFromText(const QString& patchText,
                                                   const QString& targetPath,
                                                   bool targetRightSide,
                                                   bool reverse,
                                                   QString* statusOut,
                                                   QString* error)
{
    const auto parsed = textpatch::parseUnifiedPatch(patchText);
    if (!parsed.ok || parsed.files.isEmpty()) {
        if (error) *error = parsed.error;
        return false;
    }
    if (targetPath.isEmpty()) {
        if (error) *error = i18n::tr("目标侧尚未指定文件路径。");
        return false;
    }
    const auto res = textpatch::applyPatchToFile(targetPath, parsed.files.first(), reverse, false);
    if (!res.ok) {
        if (error) *error = res.error;
        return false;
    }
    if (statusOut) {
        *statusOut = i18n::tr("已应用补丁到%1（%2 个区段）。")
                         .arg(targetRightSide ? i18n::tr("右侧文件") : i18n::tr("左侧文件"))
                         .arg(res.appliedHunks);
    }
    return true;
}
