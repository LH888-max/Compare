#include "splitsessionview.h"

#include "apptheme.h"
#include "iworkflowpage.h"
#include "i18n.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

SplitSessionView::SplitSessionView(QStackedWidget* primaryStack, QWidget* parent)
    : QSplitter(Qt::Horizontal, parent),
      primaryStack_(primaryStack)
{
    setObjectName(QStringLiteral("sessionSplitView"));
    setChildrenCollapsible(false);
    setHandleWidth(5);
    setProperty("bfcThemeAware", true);

    if (primaryStack_) {
        primaryStack_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        primaryStack_->setMinimumWidth(360);
        addWidget(primaryStack_);
        setStretchFactor(0, 1);
    }

    secondaryHost_ = new QFrame(this);
    secondaryHost_->setObjectName(QStringLiteral("splitSecondaryHost"));
    secondaryHost_->setFrameShape(QFrame::NoFrame);
    secondaryHost_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    secondaryHost_->setMinimumWidth(360);
    auto* hostLayout = new QVBoxLayout(secondaryHost_);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(0);

    auto* headerBar = new QFrame(secondaryHost_);
    secondaryHeader_ = headerBar;
    headerBar->setObjectName(QStringLiteral("splitSecondaryHeader"));
    headerBar->setProperty("splitHeader", true);
    headerBar->setMinimumHeight(28);
    auto* hRow = new QHBoxLayout(headerBar);
    hRow->setContentsMargins(10, 2, 6, 2);
    hRow->setSpacing(6);

    auto* badge = new QLabel(i18n::tr("分屏"), headerBar);
    secondaryBadge_ = badge;
    badge->setProperty("homeBadge", true);
    hRow->addWidget(badge);

    secondaryTitleLabel_ = new QLabel(headerBar);
    secondaryTitleLabel_->setObjectName(QStringLiteral("splitSecondaryTitle"));
    secondaryTitleLabel_->setProperty("paneHeader", true);
    secondaryTitleLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    hRow->addWidget(secondaryTitleLabel_, 1);

    promoteBtn_ = new QToolButton(headerBar);
    promoteBtn_->setObjectName(QStringLiteral("splitPromoteButton"));
    promoteBtn_->setText(i18n::tr("切为主视图"));
    promoteBtn_->setProperty("compactAction", true);
    promoteBtn_->setAutoRaise(true);
    promoteBtn_->setToolTip(i18n::tr("将右侧分屏会话切换为左侧主视图"));
    connect(promoteBtn_, &QToolButton::clicked, this, [this]() {
        if (!secondarySessionId_.isEmpty()) {
            emit promoteSecondaryRequested(secondarySessionId_);
        }
    });
    hRow->addWidget(promoteBtn_);

    closeSplitBtn_ = new QToolButton(headerBar);
    closeSplitBtn_->setObjectName(QStringLiteral("splitCloseButton"));
    closeSplitBtn_->setProperty("splitClose", true);
    closeSplitBtn_->setAutoRaise(true);
    closeSplitBtn_->setToolTip(i18n::tr("取消分屏（保留会话标签）"));
    closeSplitBtn_->setAccessibleName(i18n::tr("取消分屏"));
    closeSplitBtn_->setFixedSize(24, 24);
    connect(closeSplitBtn_, &QToolButton::clicked, this, &SplitSessionView::closeSplitRequested);
    hRow->addWidget(closeSplitBtn_);

    hostLayout->addWidget(headerBar);

    secondaryBody_ = new QWidget(secondaryHost_);
    secondaryBody_->setObjectName(QStringLiteral("splitSecondaryBody"));
    secondaryBodyLayout_ = new QVBoxLayout(secondaryBody_);
    secondaryBodyLayout_->setContentsMargins(0, 0, 0, 0);
    secondaryBodyLayout_->setSpacing(0);
    hostLayout->addWidget(secondaryBody_, 1);

    secondaryHost_->hide();
    addWidget(secondaryHost_);
    setStretchFactor(1, 1);

    if (qApp) {
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
            updateActiveSideFromFocus(now);
        });
    }
    applyTheme();
}

void SplitSessionView::updateActiveSideFromFocus(QWidget* focusWidget)
{
    const bool inSecondary = isSplitActive() && secondaryHost_ && focusWidget
        && (focusWidget == secondaryHost_ || secondaryHost_->isAncestorOf(focusWidget));
    if (secondaryFocused_ == inSecondary) return;
    secondaryFocused_ = inSecondary;
    if (secondaryHeader_) {
        secondaryHeader_->setProperty("splitActive", inSecondary);
        if (QStyle* st = secondaryHeader_->style()) {
            st->unpolish(secondaryHeader_);
            st->polish(secondaryHeader_);
        }
        secondaryHeader_->update();
    }
    if (secondaryBadge_) {
        secondaryBadge_->setText(inSecondary ? i18n::tr("当前激活 · 分屏") : i18n::tr("分屏"));
    }
}

bool SplitSessionView::isSplitActive() const
{
    return !secondarySessionId_.isEmpty() && secondaryPage_ != nullptr && !secondaryHost_->isHidden();
}

QString SplitSessionView::secondarySessionId() const
{
    return secondarySessionId_;
}

QWidget* SplitSessionView::secondaryPage() const
{
    return secondaryPage_.data();
}

void SplitSessionView::setSecondarySession(const QString& sessionId,
                                           const QString& title,
                                           QWidget* page)
{
    if (!page || sessionId.isEmpty()) {
        clearSecondary(primaryStack_.data());
        return;
    }
    if (secondaryPage_.data() != page) {
        clearSecondary(primaryStack_.data());
    }
    if (primaryStack_ && primaryStack_->indexOf(page) >= 0) {
        primaryStack_->removeWidget(page);
    }
    secondarySessionId_ = sessionId;
    secondaryPage_ = page;
    secondaryTitleLabel_->setText(title);
    secondaryTitleLabel_->setToolTip(title);
    page->setParent(secondaryBody_);
    secondaryBodyLayout_->addWidget(page);
    if (page->property("bfcPrefsDirty").toBool()) {
        page->setProperty("bfcPrefsDirty", false);
        if (auto* wf = dynamic_cast<IWorkflowPage*>(page)) {
            wf->applyPreferences();
        }
        for (QWidget* w : page->findChildren<QWidget*>()) {
            if (w->property("bfcThemeAware").toBool()) w->update();
            else if (auto* iv = qobject_cast<QAbstractItemView*>(w)) if (iv->viewport()) iv->viewport()->update();
        }
    }
    page->show();
    secondaryHost_->show();
    const int total = qMax(720, width());
    const int half = total / 2;
    setSizes({half, total - half});
}

void SplitSessionView::updateSecondaryTitle(const QString& title)
{
    if (secondaryTitleLabel_) {
        secondaryTitleLabel_->setText(title);
        secondaryTitleLabel_->setToolTip(title);
    }
}

QWidget* SplitSessionView::clearSecondary(QStackedWidget* returnTarget)
{
    QWidget* detached = secondaryPage_.data();
    secondarySessionId_.clear();
    secondaryPage_.clear();
    if (detached) {
        secondaryBodyLayout_->removeWidget(detached);
        detached->hide();
        if (returnTarget && returnTarget->indexOf(detached) < 0) {
            returnTarget->addWidget(detached);
        }
    }
    if (secondaryHost_) {
        secondaryHost_->hide();
    }
    return detached;
}

void SplitSessionView::changeEvent(QEvent* event)
{
    QSplitter::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) {
        applyTheme();
    }
}

void SplitSessionView::applyTheme()
{
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    if (closeSplitBtn_) {
        closeSplitBtn_->setIcon(apptheme::icon(apptheme::IconId::Close, tk.textSecondary));
        closeSplitBtn_->setIconSize(QSize(12, 12));
    }
    update();
}
