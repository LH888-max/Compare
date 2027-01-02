#include "textmergevisualcontroller.h"
#include "textmergestatecontroller.h"

#include "diffoverviewwidget.h"
#include "printbus.h"
#include "textcomparer.h"
#include "textfindbar.h"
#include "textmergewidgets.h"
#include "textminimapwidget.h"
#include "textsyntax.h"
#include "i18n.h"

#include <QApplication>
#include <QCheckBox>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTableView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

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


} // namespace

void TextMergeVisualController::clearSearchHighlights()
{
    for (MergeCodeEdit* ed : {panes_.basePreview, panes_.leftPreview, panes_.rightPreview, panes_.outputEdit}) {
        if (ed) ed->clearSearchHighlight();
    }
    resetFindAnchor();
}

void TextMergeVisualController::resetFindAnchor()
{
    lastFindPane_ = nullptr;
    lastFindStart_ = -1;
    lastFindEnd_ = -1;
}

void TextMergeVisualController::openFindBar(bool withReplace)
{
    if (!panes_.findBar) return;
    QWidget* fw = QApplication::focusWidget();
    MergeCodeEdit* focused = nullptr;
    for (MergeCodeEdit* ed : {panes_.outputEdit, panes_.leftPreview, panes_.basePreview, panes_.rightPreview}) {
        if (ed && (fw == ed || ed->isAncestorOf(fw))) {
            focused = ed;
            break;
        }
    }
    if (focused) {
        const QString sel = focused->textCursor().selectedText();
        if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) {
            panes_.findBar->setNeedle(sel);
        }
    }
    panes_.findBar->open(withReplace);
    updateFindSummary();
}

void TextMergeVisualController::updateFindSummary()
{
    if (!panes_.findBar || !panes_.findBar->isVisible()) return;
    resetFindAnchor();
    const QString needle = panes_.findBar->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        panes_.findBar->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, panes_.findBar->caseSensitive(), panes_.findBar->wholeWord(),
                             panes_.findBar->useRegex(), &re, &err)) {
        panes_.findBar->setStatusText(i18n::tr("正则无效：") + err);
        return;
    }
    const int scope = panes_.findBar->scopeId();
    QVector<MergeCodeEdit*> targets;
    if (scope == 0) targets = {panes_.outputEdit, panes_.leftPreview, panes_.basePreview, panes_.rightPreview};
    else if (scope == 1) targets = {panes_.outputEdit};
    else if (scope == 2) targets = {panes_.leftPreview};
    else if (scope == 3) targets = {panes_.basePreview};
    else targets = {panes_.rightPreview};

    constexpr int kMaxSummaryHits = 10000;
    int total = 0;
    bool capped = false;
    for (MergeCodeEdit* ed : targets) {
        if (!ed || capped) continue;
        if (ed->document()->characterCount() > 2 * 1024 * 1024) {
            panes_.findBar->setStatusText(i18n::tr("按 Enter 查找"));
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
    panes_.findBar->setStatusText(
        capped ? i18n::tr("共 10000+ 处匹配")
               : (total > 0 ? i18n::tr("共 %1 处匹配").arg(total) : i18n::tr("未找到匹配项")));
}

void TextMergeVisualController::runFind(bool backwards)
{
    if (!panes_.findBar) return;
    const QString needle = panes_.findBar->needle();
    if (needle.isEmpty()) {
        clearSearchHighlights();
        panes_.findBar->clearStatus();
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, panes_.findBar->caseSensitive(), panes_.findBar->wholeWord(),
                             panes_.findBar->useRegex(), &re, &err)) {
        panes_.findBar->setStatusText(i18n::tr("正则无效：") + err);
        return;
    }

    struct PaneEntry { MergeCodeEdit* edit; QString label; };
    const int scope = panes_.findBar->scopeId();
    QVector<PaneEntry> panes;
    if (scope == 0) {
        panes = {{panes_.outputEdit, i18n::tr("输出")}, {panes_.leftPreview, i18n::tr("左侧")},
                 {panes_.basePreview, i18n::tr("基准")}, {panes_.rightPreview, i18n::tr("右侧")}};
    } else if (scope == 1) {
        panes = {{panes_.outputEdit, i18n::tr("输出")}};
    } else if (scope == 2) {
        panes = {{panes_.leftPreview, i18n::tr("左侧")}};
    } else if (scope == 3) {
        panes = {{panes_.basePreview, i18n::tr("基准")}};
    } else {
        panes = {{panes_.rightPreview, i18n::tr("右侧")}};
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
        panes_.findBar->setStatusText(i18n::tr("未找到匹配项"));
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

    for (MergeCodeEdit* ed : {panes_.basePreview, panes_.leftPreview, panes_.rightPreview, panes_.outputEdit}) {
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
    panes_.findBar->setStatusText(i18n::tr("%1 / %2 · %3第 %4 行")
                                      .arg(chosen + 1).arg(hits.size())
                                      .arg(panes.at(hit.paneIdx).label).arg(lineNum));
}

void TextMergeVisualController::runReplace(bool replaceAll, bool isBusy)
{
    if (!panes_.findBar || !panes_.outputEdit || isBusy) return;
    if (panes_.outputEdit->isReadOnly()) {
        panes_.findBar->setStatusText(i18n::tr("合并结果区已设为只读锁定，无法写入。请先解除输出只读锁。"));
        return;
    }
    if (panes_.findBar->scopeId() >= 2) {
        panes_.findBar->setStatusText(i18n::tr("源窗格为只读，请切至“合并结果”或“全部窗格”后替换"));
        return;
    }
    const QString needle = panes_.findBar->needle();
    if (needle.isEmpty()) {
        panes_.findBar->setStatusText(i18n::tr("请输入查找内容"));
        return;
    }
    QRegularExpression re;
    QString err;
    if (!buildMergeFindRegex(needle, panes_.findBar->caseSensitive(), panes_.findBar->wholeWord(),
                             panes_.findBar->useRegex(), &re, &err)) {
        panes_.findBar->setStatusText(i18n::tr("正则无效：") + err);
        return;
    }
    const QString replacement = panes_.findBar->replacement();
    const bool useRegex = panes_.findBar->useRegex();
    const QString docText = panes_.outputEdit->toPlainText();

    if (replaceAll) {
        QVector<QRegularExpressionMatch> matches;
        auto it = re.globalMatch(docText);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            if (m.capturedLength() > 0) matches.append(m);
        }
        if (matches.isEmpty()) {
            panes_.findBar->setStatusText(i18n::tr("合并结果中未找到匹配项"));
            return;
        }
        QTextCursor edit(panes_.outputEdit->document());
        edit.beginEditBlock();
        for (int i = matches.size() - 1; i >= 0; --i) {
            const auto& m = matches.at(i);
            const QString rep = useRegex ? TextFindBar::expandRegexReplacement(replacement, m) : replacement;
            edit.setPosition(static_cast<int>(m.capturedStart()));
            edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
            edit.insertText(rep);
        }
        edit.endEditBlock();
        panes_.outputEdit->setTextCursor(edit);
        panes_.findBar->setStatusText(i18n::tr("已在合并结果中替换 %1 处").arg(matches.size()));
        return;
    }

    QTextCursor cur = panes_.outputEdit->textCursor();
    auto findNextNonEmpty = [&](int startPos) -> QRegularExpressionMatch {
        int pos = startPos;
        while (pos <= docText.size()) {
            QRegularExpressionMatch cand = re.match(docText, pos);
            if (!cand.hasMatch()) return {};
            if (cand.capturedLength() > 0) return cand;
            pos = static_cast<int>(cand.capturedStart()) + 1;
        }
        return {};
    };
    QRegularExpressionMatch m = findNextNonEmpty(cur.selectionStart());
    if (!m.hasMatch()) m = findNextNonEmpty(0);
    if (!m.hasMatch()) {
        panes_.findBar->setStatusText(i18n::tr("合并结果中未找到匹配项"));
        return;
    }
    const QString rep = useRegex ? TextFindBar::expandRegexReplacement(replacement, m) : replacement;
    QTextCursor edit(panes_.outputEdit->document());
    edit.beginEditBlock();
    edit.setPosition(static_cast<int>(m.capturedStart()));
    edit.setPosition(static_cast<int>(m.capturedEnd()), QTextCursor::KeepAnchor);
    edit.insertText(rep);
    edit.endEditBlock();
    panes_.outputEdit->setTextCursor(edit);
    panes_.outputEdit->centerCursor();
    panes_.findBar->setStatusText(i18n::tr("已在合并结果中替换 1 处"));
}

void TextMergeVisualController::refreshOnPaletteChange()
{
    if (baseSyntax_) baseSyntax_->scheduleThemeRehighlight();
    if (leftSyntax_) leftSyntax_->scheduleThemeRehighlight();
    if (rightSyntax_) rightSyntax_->scheduleThemeRehighlight();
    if (outputSyntax_) outputSyntax_->scheduleThemeRehighlight();
    for (MergeCodeEdit* ed : {panes_.basePreview, panes_.leftPreview, panes_.rightPreview, panes_.outputEdit}) {
        if (ed) {
            ed->refreshViewportHighlights();
            if (ed->gutterWidget()) ed->gutterWidget()->update();
        }
    }
}

bool TextMergeVisualController::canPrint() const
{
    return panes_.outputEdit && !panes_.outputEdit->document()->isEmpty();
}

bool TextMergeVisualController::exportPdfReport(const TextMergeStateController& state,
                                                const QString& path,
                                                QString* error) const
{
    if (!canPrint()) {
        if (error) *error = i18n::tr("当前没有可导出的三方合并结果。");
        return false;
    }
    QVector<QStringList> rows;
    const QStringList lines = panes_.outputEdit->toPlainText().split(QLatin1Char('\n'));
    const int limit = qMin(lines.size(), 1500);
    for (int i = 0; i < limit; ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("基准文件"), panes_.baseEdit->text()},
         {i18n::tr("左侧文件"), panes_.leftEdit->text()},
         {i18n::tr("右侧文件"), panes_.rightEdit->text()},
         {i18n::tr("冲突数"), QString::number(state.conflicts().size())}},
        {i18n::tr("行号"), i18n::tr("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void TextMergeVisualController::printPreview(QWidget* parent) const
{
    if (!canPrint()) {
        QMessageBox::information(parent, i18n::tr("打印预览"), i18n::tr("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = panes_.outputEdit->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("基准文件"), panes_.baseEdit->text()},
         {i18n::tr("左侧文件"), panes_.leftEdit->text()},
         {i18n::tr("右侧文件"), panes_.rightEdit->text()}},
        {i18n::tr("行号"), i18n::tr("合并输出内容")},
        rows);
    printbus::preview(parent, job);
}

void TextMergeVisualController::promptExportPdf(QWidget* parent) const
{
    if (!canPrint()) {
        QMessageBox::information(parent, i18n::tr("导出 PDF"), i18n::tr("请先执行三方文本合并。"));
        return;
    }
    QVector<QStringList> rows;
    const QStringList lines = panes_.outputEdit->toPlainText().split(QLatin1Char('\n'));
    for (int i = 0; i < qMin(lines.size(), 1500); ++i) {
        rows.append(QStringList{QString::number(i + 1), lines.at(i)});
    }
    printbus::PrintJob job;
    job.title = i18n::tr("三方文本合并报告");
    job.html = printbus::buildTableHtml(
        job.title,
        {{i18n::tr("基准文件"), panes_.baseEdit->text()},
         {i18n::tr("左侧文件"), panes_.leftEdit->text()},
         {i18n::tr("右侧文件"), panes_.rightEdit->text()}},
        {i18n::tr("行号"), i18n::tr("合并输出内容")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_TextMerge_Report.pdf");
    printbus::promptExportPdf(parent, job);
}
