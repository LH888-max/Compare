#include "helpdialog.h"

#include "apptheme_tokens.h"

#include <QEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QTextBrowser>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QWheelEvent>

namespace {

constexpr int kMinZoomSteps = -3;
constexpr int kMaxZoomSteps = 8;

} // namespace

int HelpDialog::contentZoomPercent() const
{
    return qRound((10.0 + zoomSteps_) * 10.0);
}

bool HelpDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched && browser_ && watched == browser_->viewport() && event->type() == QEvent::Wheel) {
        auto* wheel = static_cast<QWheelEvent*>(event);
        if (wheel->modifiers() & Qt::ControlModifier) {
            const int delta = wheel->angleDelta().y();
            if (delta > 0) {
                zoomInContent();
            } else if (delta < 0) {
                zoomOutContent();
            }
            wheel->accept();
            return true;
        }
    }
    if (watched && watched == findEdit_ && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Escape) {
            closeFindBar();
            return true;
        }
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            if (key->modifiers() & Qt::ShiftModifier) {
                findPrevious();
            } else {
                findNext();
            }
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void HelpDialog::openFindBar()
{
    if (!findBar_ || !findEdit_) {
        return;
    }
    findBar_->show();
    if (browser_) {
        const QString sel = browser_->textCursor().selectedText().trimmed();
        if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator) && sel.size() <= 80) {
            findEdit_->setText(sel);
        }
    }
    findEdit_->setFocus(Qt::ShortcutFocusReason);
    findEdit_->selectAll();
    rebuildFindMatches(true);
}

void HelpDialog::closeFindBar()
{
    if (!findBar_) {
        return;
    }
    findBar_->hide();
    findMatches_.clear();
    findMatchIndex_ = -1;
    if (findCountLabel_) {
        findCountLabel_->clear();
    }
    if (searchEdit_ && !searchEdit_->text().trimmed().isEmpty()) {
        applySearchHighlight(searchEdit_->text());
    } else if (browser_) {
        browser_->setExtraSelections({});
    }
    if (browser_) {
        browser_->setFocus();
    }
}

void HelpDialog::onFindTextChanged(const QString&)
{
    rebuildFindMatches(true);
}

void HelpDialog::findNext()
{
    if (!findBar_ || !findBar_->isVisible()) {
        openFindBar();
        return;
    }
    stepFindMatch(1);
}

void HelpDialog::findPrevious()
{
    if (!findBar_ || !findBar_->isVisible()) {
        openFindBar();
        return;
    }
    stepFindMatch(-1);
}

void HelpDialog::rebuildFindMatches(bool jumpToFirst)
{
    findMatches_.clear();
    findMatchIndex_ = -1;
    if (!browser_ || !findEdit_) {
        return;
    }
    const QString query = findEdit_->text().trimmed();
    if (query.isEmpty()) {
        if (findCountLabel_) {
            findCountLabel_->clear();
        }
        if (searchEdit_ && !searchEdit_->text().trimmed().isEmpty()) {
            applySearchHighlight(searchEdit_->text());
        } else {
            browser_->setExtraSelections({});
        }
        return;
    }
    QTextDocument* doc = browser_->document();
    QTextCursor cursor(doc);
    constexpr int kMaxFindHighlights = 500;
    while (!cursor.isNull() && !cursor.atEnd() && findMatches_.size() < kMaxFindHighlights) {
        cursor = doc->find(query, cursor);
        if (!cursor.isNull()) {
            findMatches_.append(cursor);
        }
    }
    if (!findMatches_.isEmpty()) {
        findMatchIndex_ = 0;
        if (jumpToFirst) {
            browser_->setTextCursor(findMatches_.at(0));
            browser_->ensureCursorVisible();
        }
    }
    applyFindHighlights();
}

void HelpDialog::applyFindHighlights()
{
    if (!browser_) {
        return;
    }
    if (findCountLabel_) {
        if (!findEdit_ || findEdit_->text().trimmed().isEmpty()) {
            findCountLabel_->clear();
        } else if (findMatches_.isEmpty()) {
            findCountLabel_->setText(QStringLiteral("0 / 0"));
        } else {
            findCountLabel_->setText(
                QStringLiteral("%1 / %2").arg(findMatchIndex_ + 1).arg(findMatches_.size()));
        }
    }
    if (findMatches_.isEmpty()) {
        browser_->setExtraSelections({});
        return;
    }
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    QTextCharFormat normalFmt;
    normalFmt.setBackground(tk.warningBg);
    normalFmt.setForeground(tk.textPrimary);

    QTextCharFormat activeFmt;
    activeFmt.setBackground(tk.accentFill);
    activeFmt.setForeground(Qt::white);

    QList<QTextEdit::ExtraSelection> selections;
    selections.reserve(findMatches_.size());
    for (int i = 0; i < findMatches_.size(); ++i) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = findMatches_.at(i);
        sel.format = (i == findMatchIndex_) ? activeFmt : normalFmt;
        selections.append(sel);
    }
    browser_->setExtraSelections(selections);
}

void HelpDialog::stepFindMatch(int delta)
{
    if (findMatches_.isEmpty()) {
        rebuildFindMatches(true);
        return;
    }
    const int n = findMatches_.size();
    findMatchIndex_ = (findMatchIndex_ + delta + n) % n;
    browser_->setTextCursor(findMatches_.at(findMatchIndex_));
    browser_->ensureCursorVisible();
    applyFindHighlights();
}

void HelpDialog::zoomInContent()
{
    setZoomSteps(zoomSteps_ + 1);
}

void HelpDialog::zoomOutContent()
{
    setZoomSteps(zoomSteps_ - 1);
}

void HelpDialog::resetZoom()
{
    setZoomSteps(0);
}

void HelpDialog::setZoomSteps(int steps)
{
    const int clamped = qBound(kMinZoomSteps, steps, kMaxZoomSteps);
    if (clamped == zoomSteps_) {
        return;
    }
    zoomSteps_ = clamped;
    updateZoomIndicator();
    renderCurrentTopic(QString(), true);
}

void HelpDialog::updateZoomIndicator()
{
    if (!zoomResetButton_) {
        return;
    }
    zoomResetButton_->setText(QStringLiteral("%1%").arg(contentZoomPercent()));
    zoomResetButton_->setVisible(zoomSteps_ != 0);
}

void HelpDialog::applySearchHighlight(const QString& query)
{
    if (!browser_) {
        return;
    }
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        browser_->setExtraSelections({});
        return;
    }
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    QTextCharFormat fmt;
    fmt.setBackground(tk.warningBg);
    fmt.setForeground(tk.textPrimary);

    QList<QTextEdit::ExtraSelection> selections;
    QTextDocument* doc = browser_->document();
    QTextCursor cursor(doc);
    bool scrolled = false;
    while (!cursor.isNull() && !cursor.atEnd()) {
        cursor = doc->find(trimmed, cursor);
        if (!cursor.isNull()) {
            QTextEdit::ExtraSelection sel;
            sel.cursor = cursor;
            sel.format = fmt;
            selections.append(sel);
            if (!scrolled) {
                browser_->setTextCursor(cursor);
                browser_->ensureCursorVisible();
                scrolled = true;
            }
        }
    }
    browser_->setExtraSelections(selections);
}
