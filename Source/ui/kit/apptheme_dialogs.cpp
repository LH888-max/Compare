#include "apptheme.h"
#include "apptheme_internal.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCalendarWidget>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QInputDialog>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QTextCharFormat>
#include <QToolButton>
#include <QWidget>

namespace apptheme {

namespace {

void polishButton(QPushButton* btn)
{
    if (!btn) return;
    if (QStyle* s = btn->style()) {
        s->unpolish(btn);
        s->polish(btn);
    }
    btn->update();
}

void markPrimaryButton(QPushButton* btn)
{
    if (!btn || btn->property("primaryAction").toBool() || btn->property("dangerAction").toBool()) {
        return;
    }
    btn->setProperty("primaryAction", true);
    polishButton(btn);
}

void localizeStandardButtonText(QAbstractButton* btn)
{
    if (!btn || i18n::isEnglish()) return;
    QString clean = btn->text();
    clean.remove(QLatin1Char('&'));
    clean = clean.trimmed();
    if (clean == QLatin1String("Yes")) btn->setText(QString::fromUtf8("是"));
    else if (clean == QLatin1String("No")) btn->setText(QString::fromUtf8("否"));
    else if (clean == QLatin1String("OK")) btn->setText(QString::fromUtf8("确定"));
    else if (clean == QLatin1String("Cancel")) btn->setText(QString::fromUtf8("取消"));
    else if (clean == QLatin1String("Close")) btn->setText(QString::fromUtf8("关闭"));
    else if (clean == QLatin1String("Apply")) btn->setText(QString::fromUtf8("应用"));
    else if (clean == QLatin1String("Save")) btn->setText(QString::fromUtf8("保存"));
    else if (clean == QLatin1String("Discard")) btn->setText(QString::fromUtf8("放弃"));
    else if (clean == QLatin1String("Retry")) btn->setText(QString::fromUtf8("重试"));
    else if (clean == QLatin1String("Abort")) btn->setText(QString::fromUtf8("中止"));
    else if (clean == QLatin1String("Ignore")) btn->setText(QString::fromUtf8("忽略"));
    else if (clean == QLatin1String("Yes to All")) btn->setText(QString::fromUtf8("全部是"));
    else if (clean == QLatin1String("No to All")) btn->setText(QString::fromUtf8("全部否"));
    else if (clean == QLatin1String("Reset")) btn->setText(QString::fromUtf8("重置"));
    else if (clean == QLatin1String("Restore Defaults")) btn->setText(QString::fromUtf8("恢复默认"));
}

QStyle::StandardPixmap messageBoxStandardIcon(QMessageBox::Icon kind)
{
    switch (kind) {
    case QMessageBox::Information: return QStyle::SP_MessageBoxInformation;
    case QMessageBox::Warning: return QStyle::SP_MessageBoxWarning;
    case QMessageBox::Critical: return QStyle::SP_MessageBoxCritical;
    case QMessageBox::Question: return QStyle::SP_MessageBoxQuestion;
    case QMessageBox::NoIcon: break;
    }
    return QStyle::SP_CustomBase;
}

void refreshAlertIconLabel(QMessageBox* msgBox)
{
    if (!msgBox || msgBox->icon() == QMessageBox::NoIcon) return;
    const QStyle::StandardPixmap sp = messageBoxStandardIcon(msgBox->icon());
    if (sp == QStyle::SP_CustomBase) return;
    if (auto* iconLabel = msgBox->findChild<QLabel*>(QStringLiteral("qt_msgboxex_icon_label"))) {
        const QStyle* st = msgBox->style() ? msgBox->style() : QApplication::style();
        const int sz = st ? st->pixelMetric(QStyle::PM_MessageBoxIconSize, nullptr, msgBox) : 44;
        const qreal dpr = msgBox->devicePixelRatioF() > 0.0 ? msgBox->devicePixelRatioF() : 1.0;
        if (st) {
            iconLabel->setPixmap(st->standardIcon(sp, nullptr, msgBox).pixmap(QSize(sz, sz), dpr));
        }
    }
}

void styleAppleMessageBox(QMessageBox* msgBox, bool /*dark*/)
{
    if (!msgBox) return;
    refreshAlertIconLabel(msgBox);

    if (QLayout* lay = msgBox->layout()) {
        lay->setContentsMargins(20, 18, 20, 16);
        lay->setSpacing(12);
    }
    if (msgBox->minimumWidth() < 340) {
        msgBox->setMinimumWidth(340);
    }

    auto* mainLbl = msgBox->findChild<QLabel*>(QStringLiteral("qt_msgbox_label"));
    auto* infoLbl = msgBox->findChild<QLabel*>(QStringLiteral("qt_msgbox_informativelabel"));
    const bool hasInfo = infoLbl && !msgBox->informativeText().trimmed().isEmpty();
    if (mainLbl) {
        mainLbl->setMaximumWidth(460);
        if (hasInfo && !mainLbl->property("bfcAppleTitleStyled").toBool()) {
            mainLbl->setProperty("bfcAppleTitleStyled", true);
            QFont f = mainLbl->font();
            f.setWeight(QFont::DemiBold);
            if (f.pointSizeF() > 0.0) {
                f.setPointSizeF(f.pointSizeF() + 1.0);
            }
            mainLbl->setFont(f);
        }
    }
    if (infoLbl && hasInfo) {
        infoLbl->setMaximumWidth(460);
        if (infoLbl->property("role").toString() != QLatin1String("mutedHint")) {
            infoLbl->setProperty("role", QStringLiteral("mutedHint"));
            if (QStyle* s = infoLbl->style()) {
                s->unpolish(infoLbl);
                s->polish(infoLbl);
            }
        }
    }

    const QList<QAbstractButton*> btns = msgBox->buttons();
    for (QAbstractButton* b : btns) {
        localizeStandardButtonText(b);
        if (msgBox->buttonRole(b) == QMessageBox::DestructiveRole) {
            if (auto* pb = qobject_cast<QPushButton*>(b)) {
                pb->setProperty("dangerAction", true);
                polishButton(pb);
            }
        }
    }
    QPushButton* primary = msgBox->defaultButton();
    if (!primary) {
        for (QAbstractButton* b : btns) {
            const QMessageBox::ButtonRole role = msgBox->buttonRole(b);
            if (role == QMessageBox::AcceptRole || role == QMessageBox::YesRole) {
                primary = qobject_cast<QPushButton*>(b);
                break;
            }
        }
        if (!primary && btns.size() == 1) {
            primary = qobject_cast<QPushButton*>(btns.first());
        }
    }
    markPrimaryButton(primary);
}

void styleAppleInputDialog(QInputDialog* inputDlg)
{
    if (!inputDlg) return;
    if (QLayout* lay = inputDlg->layout()) {
        lay->setContentsMargins(20, 18, 20, 16);
        lay->setSpacing(10);
        lay->setSizeConstraint(QLayout::SetMinimumSize);
    }
    if (inputDlg->minimumWidth() < 360) {
        inputDlg->setMinimumWidth(360);
    }
    for (QLabel* lbl : inputDlg->findChildren<QLabel*>()) {
        if (!lbl->property("paneHeader").toBool()) {
            lbl->setProperty("paneHeader", true);
            if (QStyle* s = lbl->style()) {
                s->unpolish(lbl);
                s->polish(lbl);
            }
        }
    }
    for (QLineEdit* ed : inputDlg->findChildren<QLineEdit*>()) {
        if (ed->minimumHeight() < 28) ed->setMinimumHeight(28);
        if (ed->minimumWidth() < 320) ed->setMinimumWidth(320);
    }
    for (QComboBox* cb : inputDlg->findChildren<QComboBox*>()) {
        if (cb->minimumHeight() < 28) cb->setMinimumHeight(28);
        if (cb->minimumWidth() < 320) cb->setMinimumWidth(320);
    }
    for (QSpinBox* sp : inputDlg->findChildren<QSpinBox*>()) {
        if (sp->minimumHeight() < 28) sp->setMinimumHeight(28);
    }
    for (QDoubleSpinBox* dsp : inputDlg->findChildren<QDoubleSpinBox*>()) {
        if (dsp->minimumHeight() < 28) dsp->setMinimumHeight(28);
    }
    if (auto* box = inputDlg->findChild<QDialogButtonBox*>()) {
        for (QAbstractButton* b : box->buttons()) {
            localizeStandardButtonText(b);
        }
        markPrimaryButton(box->button(QDialogButtonBox::Ok));
    }
}

void enforceSubmenuGap(QMenu* menu)
{
    if (!menu) return;
    QMenu* parentMenu = qobject_cast<QMenu*>(menu->parentWidget());
    if (!parentMenu || !parentMenu->isVisible()) {
        parentMenu = nullptr;
        QAction* selfAct = menu->menuAction();
        for (QWidget* top : QApplication::topLevelWidgets()) {
            auto* candidate = qobject_cast<QMenu*>(top);
            if (!candidate || candidate == menu || !candidate->isVisible()) continue;
            if (selfAct && candidate->actions().contains(selfAct)) {
                parentMenu = candidate;
                break;
            }
        }
    }
    if (!parentMenu || !parentMenu->isVisible()) return;
    constexpr int kDesiredGap = 6;
    const QRect pr = parentMenu->frameGeometry();
    const QRect mr = menu->frameGeometry();
    if (mr.center().x() >= pr.center().x()) {
        const int targetX = pr.right() + kDesiredGap;
        if (mr.left() < targetX) {
            QScreen* scr = menu->screen() ? menu->screen() : QGuiApplication::primaryScreen();
            const QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
            if (targetX + mr.width() <= avail.right()) {
                menu->move(targetX, menu->y());
            } else {
                menu->move(qMax(avail.left(), pr.left() - mr.width() - kDesiredGap), menu->y());
            }
        }
    } else {
        const int targetRight = pr.left() - kDesiredGap;
        if (mr.right() > targetRight) {
            menu->move(targetRight - mr.width(), menu->y());
        }
    }
}

void localizeStandardMenuActions(QMenu* menu)
{
    if (!menu || i18n::isEnglish()) return;
    static const QPair<QLatin1String, const char*> kMap[] = {
        {QLatin1String("Undo"), "撤销"},
        {QLatin1String("Redo"), "重做"},
        {QLatin1String("Cut"), "剪切"},
        {QLatin1String("Copy"), "复制"},
        {QLatin1String("Paste"), "粘贴"},
        {QLatin1String("Delete"), "删除"},
        {QLatin1String("Select All"), "全选"},
        {QLatin1String("Copy Link Location"), "复制链接"}
    };
    for (QAction* act : menu->actions()) {
        if (!act || act->isSeparator()) continue;
        const QString raw = act->text();
        const qsizetype tab = raw.indexOf(QLatin1Char('\t'));
        QString label = (tab >= 0 ? raw.left(tab) : raw);
        const QString suffix = (tab >= 0 ? raw.mid(tab) : QString());
        label.remove(QLatin1Char('&'));
        label = label.trimmed();
        for (const auto& entry : kMap) {
            if (label == entry.first) {
                act->setText(QString::fromUtf8(entry.second) + suffix);
                break;
            }
        }
    }
}

class AppleCalendarDayDelegate final : public QStyledItemDelegate {
public:
    explicit AppleCalendarDayDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (index.row() >= 1 && option.state.testFlag(QStyle::State_Selected)) {
            const Tokens tk = tokens(isDark());
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->fillRect(option.rect, tk.elevated);
            const QRect pill = option.rect.adjusted(3, 2, -3, -2);
            painter->setPen(Qt::NoPen);
            painter->setBrush(tk.accentFill);
            painter->drawRoundedRect(pill, 6.0, 6.0);
            painter->setFont(option.font);
            painter->setPen(QColor(Qt::white));
            painter->drawText(pill, Qt::AlignCenter, index.data(Qt::DisplayRole).toString());
            painter->restore();
            return;
        }
        QStyledItemDelegate::paint(painter, option, index);
    }
};

void styleCalendarPopups(QWidget* popup, bool dark)
{
    if (!popup) return;
    const QList<QCalendarWidget*> calendars = popup->findChildren<QCalendarWidget*>();
    if (calendars.isEmpty()) return;
    const Tokens tk = tokens(dark);
    QTextCharFormat weekendFmt;
    weekendFmt.setForeground(tk.dangerText);
    QTextCharFormat headerFmt;
    headerFmt.setForeground(tk.textSecondary);
    headerFmt.setBackground(tk.sidebar);
    for (QCalendarWidget* cal : calendars) {
        cal->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
        cal->setWeekdayTextFormat(Qt::Saturday, weekendFmt);
        cal->setWeekdayTextFormat(Qt::Sunday, weekendFmt);
        cal->setHeaderTextFormat(headerFmt);
        if (auto* prevBtn = cal->findChild<QToolButton*>(QStringLiteral("qt_calendar_prevmonth"))) {
            prevBtn->setIcon(iconForName(QStringLiteral("chevronleft"), tk.textPrimary));
            prevBtn->setIconSize(QSize(14, 14));
        }
        if (auto* nextBtn = cal->findChild<QToolButton*>(QStringLiteral("qt_calendar_nextmonth"))) {
            nextBtn->setIcon(iconForName(QStringLiteral("chevronright"), tk.textPrimary));
            nextBtn->setIconSize(QSize(14, 14));
        }
        if (auto* view = cal->findChild<QTableView*>(QStringLiteral("qt_calendar_calendarview"))) {
            if (!view->property("bfcAppleCalDelegate").toBool()) {
                view->setProperty("bfcAppleCalDelegate", true);
                view->setItemDelegate(new AppleCalendarDayDelegate(view));
            }
        }
    }
}

class DialogFrameEventFilter final : public QObject {
public:
    explicit DialogFrameEventFilter(QObject* parent = nullptr)
        : QObject(parent)
    {
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!event || (event->type() != QEvent::Show && event->type() != QEvent::WinIdChange)) {
            return false;
        }
        auto* widget = qobject_cast<QWidget*>(watched);
        if (!widget || !widget->isWindow()) {
            return false;
        }
        const Qt::WindowFlags flags = widget->windowFlags();
        auto* menu = qobject_cast<QMenu*>(widget);
        const bool isPopup = ((flags & Qt::Popup) == Qt::Popup) || menu != nullptr;
        if (isPopup) {
#ifdef Q_OS_WIN
            if (!widget->testAttribute(Qt::WA_TranslucentBackground)
                && widget->objectName() != QLatin1String("cmdPalette")) {
                detail::applyPopupFrame(widget, isDark());
            }
#endif
            if (event->type() == QEvent::Show) {
                if (menu) {
                    localizeStandardMenuActions(menu);
                    enforceSubmenuGap(menu);
                } else {
                    styleCalendarPopups(widget, isDark());
                }
            }
            return false;
        }
        auto* dialog = qobject_cast<QDialog*>(widget);
        if (!dialog || (flags & Qt::FramelessWindowHint)) {
            return false;
        }
        applyWindowFrame(dialog, isDark());
        if (event->type() == QEvent::Show) {
            if (auto* msgBox = qobject_cast<QMessageBox*>(dialog)) {
                styleAppleMessageBox(msgBox, isDark());
            } else if (auto* inputDlg = qobject_cast<QInputDialog*>(dialog)) {
                styleAppleInputDialog(inputDlg);
            }
            for (QPushButton* pb : dialog->findChildren<QPushButton*>()) {
                if (pb->property("primaryAction").toBool() || pb->property("dangerAction").toBool()) {
                    polishButton(pb);
                }
            }
        }
        return false;
    }
};

} // namespace

void installDialogFrameHook(QApplication& app)
{
    if (app.property("bfcDialogFrameHookInstalled").toBool()) {
        return;
    }
    app.setProperty("bfcDialogFrameHookInstalled", true);
    app.installEventFilter(new DialogFrameEventFilter(&app));
}

void refreshTopLevelFrames(bool dark)
{
    const QWidgetList tops = QApplication::topLevelWidgets();
    for (QWidget* w : tops) {
        if (!w || !w->isWindow()) {
            continue;
        }
        const Qt::WindowFlags flags = w->windowFlags();
        if (((flags & Qt::Popup) == Qt::Popup) || qobject_cast<QMenu*>(w)) {
#ifdef Q_OS_WIN
            if (w->isVisible() && !w->testAttribute(Qt::WA_TranslucentBackground)
                && w->objectName() != QLatin1String("cmdPalette")) {
                detail::applyPopupFrame(w, dark);
            }
#endif
            continue;
        }
        if (auto* dlg = qobject_cast<QDialog*>(w)) {
            if (!(flags & Qt::FramelessWindowHint)) {
                applyWindowFrame(dlg, dark);
            }
            if (auto* msgBox = qobject_cast<QMessageBox*>(dlg)) {
                styleAppleMessageBox(msgBox, dark);
            }
        }
    }
}

} // namespace apptheme
