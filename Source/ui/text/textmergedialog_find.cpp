#include "textmergedialog.h"
#include "textfindbar.h"
#include "textmergedialog_internal.h"
#include "textmergewidgets.h"

#include <QApplication>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

using namespace textmergedialog_detail;

namespace {

bool buildMergeFindRegex(const QString& needle,
                         bool caseSensitive,
                         bool wholeWord,
                         bool useRegex,
                         QRegularExpression* outRegex,
                         QString* outError)
{
    QString pattern = useRegex ? needle : QRegularExpression::escape(needle);
    if (wholeWord) {
        pattern = QStringLiteral("\\b(?:") + pattern + QStringLiteral(")\\b");
    }
    QRegularExpression::PatternOptions opts = QRegularExpression::UseUnicodePropertiesOption;
    if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
    QRegularExpression re(pattern, opts);
    if (!re.isValid()) {
        if (outError) *outError = re.errorString();
        return false;
    }
    *outRegex = re;
    return true;
}

QString expandRegexReplacement(const QString& tmpl, const QRegularExpressionMatch& match)
{
    QString out;
    out.reserve(tmpl.size() + 16);
    for (int i = 0; i < tmpl.size(); ++i) {
        if (tmpl.at(i) == QLatin1Char('\\') && i + 1 < tmpl.size()) {
            const QChar next = tmpl.at(i + 1);
            if (next == QLatin1Char('\\')) {
                out.append(QLatin1Char('\\'));
                ++i;
                continue;
            }
            if (next.isDigit()) {
                const int grp = next.digitValue();
                if (grp >= 0 && grp <= match.lastCapturedIndex()) {
                    out.append(match.captured(grp));
                    ++i;
                    continue;
                }
            }
        }
        out.append(tmpl.at(i));
    }
    return out;
}

} // namespace

void TextMergeDialog::clearSearchHighlights()
{
    for (MergeCodeEdit* ed : {basePreview_, leftPreview_, rightPreview_, outputEdit_}) {
        if (ed) ed->clearSearchHighlight();
    }
    lastFindPane_ = nullptr;
    lastFindStart_ = -1;
    lastFindEnd_ = -1;
}

void TextMergeDialog::openFindBar(bool withReplace)
{
    if (!findBar_) return;
    QWidget* fw = QApplication::focusWidget();
    MergeCodeEdit* focused = nullptr;
    for (MergeCodeEdit* ed : {outputEdit_, leftPreview_, basePreview_, rightPreview_}) {
        if (ed && (fw == ed || ed->isAncestorOf(fw))) {
            focused = ed;
            break;
        }
    }
    if (focused) {
        const QString sel = focused->textCursor().selectedText();
        if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) {
            findBar_->setNeedle(sel);
        }
    }
    findBar_->open(withReplace);
    updateFindSummary();
}

void TextMergeDialog::updateFindSummary()
{
    if (!findBar_ || !findBar_->isVisible()) return;
    lastFindPane_ = nullptr;
    lastFindStart_ = -1;
    lastFindEnd_ = -1;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                             findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    const int scope = findBar_->scopeId();
    QVector<MergeCodeEdit*> targets;
    if (scope == 0) targets = {outputEdit_, leftPreview_, basePreview_, rightPreview_};
    else if (scope == 1) targets = {outputEdit_};
    else if (scope == 2) targets = {leftPreview_};
    else if (scope == 3) targets = {basePreview_};
    else targets = {rightPreview_};

    constexpr int kMaxSummaryHits = 10000;
    int total = 0;
    bool capped = false;
    for (MergeCodeEdit* ed : targets) {
        if (!ed || capped) continue;
        if (ed->document()->characterCount() > 2 * 1024 * 1024) {
            findBar_->setStatusText(text("按 Enter 查找"));
            return;
        }
        auto it = re.globalMatch(ed->toPlainText());
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() == 0) continue;
            if (++total > kMaxSummaryHits) {
                capped = true;
                break;
            }
        }
    }
    if (capped) {
        findBar_->setStatusText(text("共 10000+ 处匹配"));
    } else {
        findBar_->setStatusText(total > 0 ? text("共 %1 处匹配").arg(total) : text("未找到匹配项"));
    }
}

void TextMergeDialog::runFind(bool backwards)
{
    if (!findBar_) return;
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        findBar_->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                             findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }

    struct PaneEntry { MergeCodeEdit* edit; QString label; };
    const int scope = findBar_->scopeId();
    QVector<PaneEntry> panes;
    if (scope == 0) {
        panes = {{outputEdit_, text("输出")}, {leftPreview_, text("左侧")},
                 {basePreview_, text("基准")}, {rightPreview_, text("右侧")}};
    } else if (scope == 1) {
        panes = {{outputEdit_, text("输出")}};
    } else if (scope == 2) {
        panes = {{leftPreview_, text("左侧")}};
    } else if (scope == 3) {
        panes = {{basePreview_, text("基准")}};
    } else {
        panes = {{rightPreview_, text("右侧")}};
    }

    struct MatchHit { int paneIdx; int start; int len; };
    QVector<MatchHit> hits;
    for (int p = 0; p < panes.size(); ++p) {
        if (!panes.at(p).edit) continue;
        auto it = re.globalMatch(panes.at(p).edit->toPlainText());
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() == 0) continue;
            hits.append({p, static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength())});
            if (hits.size() >= 10000) break;
        }
        if (hits.size() >= 10000) break;
    }
    if (hits.isEmpty()) {
        clearSearchHighlights();
        findBar_->setStatusText(text("未找到匹配项"));
        return;
    }

    int curPane = -1;
    int curPos = 0;
    if (lastFindPane_) {
        for (int p = 0; p < panes.size(); ++p) {
            if (panes.at(p).edit == lastFindPane_) {
                curPane = p;
                curPos = backwards ? lastFindStart_ : lastFindEnd_;
                break;
            }
        }
    }
    if (curPane < 0) {
        QWidget* fw = QApplication::focusWidget();
        for (int p = 0; p < panes.size(); ++p) {
            if (panes.at(p).edit && (fw == panes.at(p).edit || panes.at(p).edit->isAncestorOf(fw))) {
                curPane = p;
                curPos = backwards ? panes.at(p).edit->textCursor().selectionStart()
                                   : panes.at(p).edit->textCursor().selectionEnd();
                break;
            }
        }
    }

    int chosen = -1;
    if (curPane < 0) {
        chosen = backwards ? (hits.size() - 1) : 0;
    } else if (!backwards) {
        for (int i = 0; i < hits.size(); ++i) {
            if (hits.at(i).paneIdx > curPane
                || (hits.at(i).paneIdx == curPane && hits.at(i).start >= curPos)) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = 0;
    } else {
        for (int i = hits.size() - 1; i >= 0; --i) {
            if (hits.at(i).paneIdx < curPane
                || (hits.at(i).paneIdx == curPane && hits.at(i).start + hits.at(i).len <= curPos)) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = hits.size() - 1;
    }

    for (MergeCodeEdit* ed : {basePreview_, leftPreview_, rightPreview_, outputEdit_}) {
        if (ed) ed->clearSearchHighlight();
    }
    const MatchHit& hit = hits.at(chosen);
    MergeCodeEdit* target = panes.at(hit.paneIdx).edit;
    QTextCursor c(target->document());
    c.setPosition(hit.start);
    c.setPosition(hit.start + hit.len, QTextCursor::KeepAnchor);
    target->setTextCursor(c);
    target->centerCursor();
    target->setSearchHighlight(hit.start, hit.start + hit.len);
    lastFindPane_ = target;
    lastFindStart_ = hit.start;
    lastFindEnd_ = hit.start + hit.len;
    const int lineNum = target->document()->findBlock(hit.start).blockNumber() + 1;
    findBar_->setStatusText(text("%1 / %2 · %3第 %4 行")
                                .arg(chosen + 1).arg(hits.size())
                                .arg(panes.at(hit.paneIdx).label).arg(lineNum));
}

void TextMergeDialog::runReplace(bool replaceAll)
{
    if (!findBar_ || !outputEdit_ || busy()) return;
    const int scope = findBar_->scopeId();
    if (scope >= 2) {
        findBar_->setStatusText(text("源窗格为只读，请切至“合并结果”或“全部窗格”后替换"));
        return;
    }
    const QString needle = findBar_->needle();
    if (needle.isEmpty()) {
        findBar_->setStatusText(text("请输入查找内容"));
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, findBar_->caseSensitive(), findBar_->wholeWord(),
                             findBar_->useRegex(), &re, &err)) {
        findBar_->setStatusText(text("正则无效：") + err);
        return;
    }
    const QString replacement = findBar_->replacement();
    const bool useRegex = findBar_->useRegex();
    const QString docText = outputEdit_->toPlainText();

    if (replaceAll) {
        QVector<QRegularExpressionMatch> matches;
        auto it = re.globalMatch(docText);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() > 0) matches.append(m);
        }
        if (matches.isEmpty()) {
            findBar_->setStatusText(text("合并结果中未找到匹配项"));
            return;
        }
        QTextCursor edit(outputEdit_->document());
        edit.beginEditBlock();
        for (int i = matches.size() - 1; i >= 0; --i) {
            const auto& m = matches.at(i);
            const QString rep = useRegex ? expandRegexReplacement(replacement, m) : replacement;
            edit.setPosition(static_cast<int>(m.capturedStart()));
            edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
            edit.insertText(rep);
        }
        edit.endEditBlock();
        outputEdit_->setTextCursor(edit);
        findBar_->setStatusText(text("已在合并结果中替换 %1 处").arg(matches.size()));
        return;
    }

    QTextCursor cur = outputEdit_->textCursor();
    QRegularExpressionMatch m = re.match(docText, cur.selectionStart());
    if (!m.hasMatch()) m = re.match(docText, 0);
    if (!m.hasMatch() || m.capturedLength() == 0) {
        findBar_->setStatusText(text("合并结果中未找到匹配项"));
        return;
    }
    const QString rep = useRegex ? expandRegexReplacement(replacement, m) : replacement;
    QTextCursor edit(outputEdit_->document());
    edit.beginEditBlock();
    edit.setPosition(static_cast<int>(m.capturedStart()));
    edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
    edit.insertText(rep);
    edit.endEditBlock();
    outputEdit_->setTextCursor(edit);
    outputEdit_->centerCursor();
    findBar_->setStatusText(text("已在合并结果中替换 1 处"));
}
