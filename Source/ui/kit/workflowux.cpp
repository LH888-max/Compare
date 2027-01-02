#include "workflowux.h"
#include "apptheme.h"
#include "i18n.h"
#include "pathhistory.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QShortcut>
#include <QSizePolicy>
#include <QStatusBar>
#include <QStyleOptionTab>
#include <QStylePainter>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>

namespace {


void installShortcut(QWidget* owner, const QString& shortcutId, int fallbackKey, QAbstractButton* button)
{
    if (!owner || !button) {
        return;
    }
    const QString custom = apptheme::customShortcut(shortcutId);
    const QKeySequence seq = custom.isEmpty() ? QKeySequence(fallbackKey) : QKeySequence(custom);
    QShortcut* shortcut = new QShortcut(seq, owner);
    shortcut->setProperty("customShortcutId", shortcutId);
    shortcut->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(shortcut, &QShortcut::activated, button, [button]() {
        if (button->isEnabled()) {
            button->click();
        }
    });
}

class LinkedFontZoomFilter : public QObject {
public:
    LinkedFontZoomFilter(QObject* parent, const QList<QWidget*>& targets)
        : QObject(parent)
    {
        for (QWidget* target : targets) {
            if (!target) continue;
            target->setProperty("bfcZoomTarget", true);
            targets_.append(QPointer<QWidget>(target));
            target->installEventFilter(this);
            if (auto* area = qobject_cast<QAbstractScrollArea*>(target)) {
                if (area->viewport()) {
                    area->viewport()->installEventFilter(this);
                }
            }
        }
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        Q_UNUSED(watched);
        if (!event) return false;
        if (event->type() == QEvent::Wheel) {
            auto* we = static_cast<QWheelEvent*>(event);
            if ((we->modifiers() & Qt::ControlModifier) && we->angleDelta().y() != 0) {
                wheelRemainder_ += we->angleDelta().y();
                const int steps = wheelRemainder_ / 120;
                if (steps != 0) {
                    wheelRemainder_ -= steps * 120;
                    applyZoom(steps > 0 ? 1 : -1);
                } else if (qAbs(wheelRemainder_) >= 60) {
                    const int dir = wheelRemainder_ > 0 ? 1 : -1;
                    wheelRemainder_ = 0;
                    applyZoom(dir);
                }
                we->accept();
                return true;
            }
        } else if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if ((ke->modifiers() & Qt::ControlModifier) && !(ke->modifiers() & Qt::AltModifier)) {
                if (ke->key() == Qt::Key_Plus || ke->key() == Qt::Key_Equal) {
                    applyZoom(1);
                    ke->accept();
                    return true;
                }
                if (ke->key() == Qt::Key_Minus) {
                    applyZoom(-1);
                    ke->accept();
                    return true;
                }
                if (ke->key() == Qt::Key_0) {
                    applyZoom(0);
                    ke->accept();
                    return true;
                }
            }
        }
        return false;
    }

private:
    void applyZoom(int delta)
    {
        int nextSize = apptheme::monoFontSize();
        if (delta != 0) {
            for (const QPointer<QWidget>& ptr : targets_) {
                if (ptr) {
                    const int cur = ptr->font().pointSize() > 0 ? ptr->font().pointSize() : apptheme::monoFontSize();
                    nextSize = qBound(8, cur + delta, 24);
                    break;
                }
            }
        }
        for (const QPointer<QWidget>& ptr : targets_) {
            if (!ptr) continue;
            QFont f = ptr->font();
            f.setPointSize(nextSize);
            ptr->setFont(f);
            if (auto* plain = qobject_cast<QPlainTextEdit*>(ptr.data())) {
                plain->document()->setDefaultFont(f);
                if (plain->viewport()) plain->viewport()->update();
            } else if (auto* view = qobject_cast<QAbstractItemView*>(ptr.data())) {
                view->updateGeometry();
                if (view->viewport()) view->viewport()->update();
            }
        }
    }

    QList<QPointer<QWidget>> targets_;
    int wheelRemainder_ = 0;
};

void configureBrowseButton(QAbstractButton* browse, const QString& accessibleName)
{
    browse->setProperty("sessionPathBrowse", true);
    browse->setIcon(apptheme::icon(apptheme::IconId::Folder));
    browse->setIconSize(QSize(14, 14));
    browse->setText(QString());
    if (browse->maximumWidth() > 26 || browse->maximumHeight() > 24) {
        browse->setFixedSize(26, 24);
    }
    const QString labelText = i18n::tr("浏览") + accessibleName;
    browse->setToolTip(labelText);
    browse->setAccessibleName(labelText);
    browse->setAccessibleDescription(i18n::tr("使用文件选择器选择") + accessibleName + i18n::tr("。"));
}

class ElidedStatusLabel final : public QLabel {
public:
    using QLabel::QLabel;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const QRect r = contentsRect();
        const QString elided = fontMetrics().elidedText(text(), Qt::ElideRight, qMax(0, r.width()));
        p.setPen(palette().color(foregroundRole()));
        p.setFont(font());
        p.drawText(r, alignment() | Qt::TextSingleLine, elided);
    }
};

} // namespace

namespace workflowux {

ShellStatus::ShellStatus(const QString& initialText, QWidget* parent)
    : QWidget(parent),
      messageLabel_(new ElidedStatusLabel(initialText, this)),
      progressBar_(new QProgressBar(this)),
      hideTimer_(new QTimer(this))
{
    auto* contents = new QHBoxLayout(this);
    contents->setContentsMargins(0, 0, 8, 0);
    contents->setSpacing(4);
    messageLabel_->setProperty("bfcElidedLabel", true);
    messageLabel_->setWordWrap(false);
    messageLabel_->setMinimumWidth(80);
    messageLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    messageLabel_->installEventFilter(this);
    progressBar_->installEventFilter(this);
    contents->addWidget(messageLabel_, 1);
    contents->addWidget(progressBar_);
    progressBar_->setFixedHeight(14);
    progressBar_->setMaximumWidth(220);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    progressBar_->setVisible(false);
    hideTimer_->setSingleShot(true);
    hideTimer_->setInterval(180);
    QObject::connect(hideTimer_, &QTimer::timeout, progressBar_, [bar = progressBar_]() {
        if (!bar) return;
        const bool indeterminate = (bar->minimum() == 0 && bar->maximum() == 0);
        if (!indeterminate && (bar->value() <= bar->minimum() || bar->value() >= bar->maximum())) {
            bar->setVisible(false);
        }
    });
    QObject::connect(progressBar_, &QProgressBar::valueChanged, this, [this](int) {
        syncProgressVisibility();
    });
    setStatusBar(this);
}

void ShellStatus::setProgressIndeterminate(bool busy)
{
    if (!progressBar_) return;
    if (busy) {
        progressBar_->setRange(0, 0);
        syncProgressVisibility();
    } else {
        if (hideTimer_) hideTimer_->stop();
        progressBar_->setRange(0, 1000);
        progressBar_->setValue(0);
        progressBar_->setVisible(false);
    }
}

void ShellStatus::syncProgressVisibility()
{
    syncQueued_ = false;
    if (!progressBar_ || !hideTimer_) return;
    const bool indeterminate = (progressBar_->minimum() == 0 && progressBar_->maximum() == 0);
    const bool activeDeterminate = (progressBar_->maximum() > progressBar_->minimum())
        && (progressBar_->value() > progressBar_->minimum()
            && progressBar_->value() < progressBar_->maximum());
    if (indeterminate || activeDeterminate) {
        hideTimer_->stop();
        progressBar_->setVisible(true);
    } else if (progressBar_->isVisible() && !hideTimer_->isActive()) {
        hideTimer_->start();
    }
}

bool ShellStatus::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == messageLabel_ || watched == progressBar_) && event) {
        const QEvent::Type t = event->type();
        if (t == QEvent::LayoutRequest || t == QEvent::UpdateRequest || t == QEvent::Paint
            || t == QEvent::Show || t == QEvent::StyleChange) {
            if (!syncQueued_) {
                syncQueued_ = true;
                QTimer::singleShot(0, this, [this]() { syncProgressVisibility(); });
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ShellStatus::addIndicator(QWidget* indicator, bool beforeMessage)
{
    auto* contents = static_cast<QHBoxLayout*>(layout());
    const int idx = beforeMessage ? 0 : qMax(0, contents->indexOf(progressBar_));
    contents->insertWidget(idx, indicator);
}

QLabel* ShellStatus::addMetric(const QString& title, const QString& initialValue)
{
    auto* contents = static_cast<QHBoxLayout*>(layout());
    auto* titleLabel = new QLabel(title, this);
    titleLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    const int insertPos = qMax(0, contents->indexOf(progressBar_));
    contents->insertWidget(insertPos, titleLabel);
    auto* value = new ElidedStatusLabel(initialValue, this);
    value->setProperty("bfcElidedLabel", true);
    value->setProperty("bfcMetricTitleLabel", QVariant::fromValue<QObject*>(titleLabel));
    value->setMinimumWidth(0);
    value->setMaximumWidth(220);
    value->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    contents->insertWidget(insertPos + 1, value);
    return value;
}

void ShellStatus::setMetricVisible(QLabel* valueLabel, bool visible)
{
    if (!valueLabel) {
        return;
    }
    valueLabel->setVisible(visible);
    if (auto* titleLabel = qobject_cast<QWidget*>(
            valueLabel->property("bfcMetricTitleLabel").value<QObject*>())) {
        titleLabel->setVisible(visible);
    }
}

CompareShellHeader::CompareShellHeader(QWidget* commands, QWidget* paths, QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("sessionHeader"));
    auto* headerLayout = new QVBoxLayout(this);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(0);
    const auto addSection = [this, headerLayout](QWidget* content, const QString& name) {
        auto* section = new QWidget(this);
        section->setObjectName(name);
        auto* sectionLayout = new QVBoxLayout(section);
        sectionLayout->setContentsMargins(0, 0, 0, 0);
        sectionLayout->setSpacing(0);
        sectionLayout->addWidget(content);
        headerLayout->addWidget(section);
    };
    addSection(commands, QStringLiteral("sessionCommandRow"));
    addSection(paths, QStringLiteral("sessionPathBar"));
}

void CompareShellHeader::addExtension(QWidget* extension)
{
    layout()->addWidget(extension);
}

ShellAction::ShellAction()
    : id(ShellHome),
      pageSpecific(false)
{
}

CompareShell::CompareShell(CompareShellHeader* header, QWidget* content,
                           ShellStatus* status, QWidget* parent, QWidget* details)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("compareSessionShell"));
    setProperty("compareShellPage", true);
    setAttribute(Qt::WA_StyledBackground, true);
    auto* contents = new QVBoxLayout(this);
    contents->setContentsMargins(0, 0, 0, 0);
    contents->setSpacing(0);
    contents->setProperty("compareShellLayout", true);
    contents->addWidget(header);
    contents->addWidget(content, 1);
    if (details) {
        contents->addWidget(details);
    }
    contents->addWidget(status);
}

QList<ShellAction> shellSlots()
{
    const auto slot = [](ShellActionId id,
                         const QString& name,
                         const QString& displayText,
                         const QString& shortcut,
                         const QString& owner,
                         bool pageSpecific) {
        ShellAction value;
        value.id = id;
        value.stableName = name;
        value.displayText = displayText;
        value.shortcut = shortcut;
        value.owner = owner;
        value.pageSpecific = pageSpecific;
        return value;
    };
    return {
        slot(ShellHome, QStringLiteral("home"), i18n::tr("主页"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellSessions, QStringLiteral("sessions"), i18n::tr("会话"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellAll, QStringLiteral("all"), i18n::tr("全部"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellDifferences, QStringLiteral("differences"), i18n::tr("差异"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellSame, QStringLiteral("same"), i18n::tr("相同"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellPreviousDifference, QStringLiteral("previousDifference"), i18n::tr("上一处"),
             QStringLiteral("F7"), QStringLiteral("CompareShell"), false),
        slot(ShellNextDifference, QStringLiteral("nextDifference"), i18n::tr("下一处"),
             QStringLiteral("F8"), QStringLiteral("CompareShell"), false),
        slot(ShellSwap, QStringLiteral("swap"), i18n::tr("交换"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellReload, QStringLiteral("reload"), i18n::tr("重新比较"), QString("F5"),
             QStringLiteral("CompareShell"), false)
    };
}

namespace {

void setActionObject(QObject* object,
                                       ShellActionId id,
                                       bool pageSpecific)
{
    if (!object) {
        return;
    }
    for (const ShellAction& slot : shellSlots()) {
        if (slot.id != id) {
            continue;
        }
        object->setProperty("compareShellAction", slot.stableName);
        object->setProperty("compareShellActionOwner", slot.owner);
        object->setProperty("compareShellActionPageSpecific",
                            pageSpecific || slot.pageSpecific);
        object->setProperty("compareShellActionShortcut", slot.shortcut);
        return;
    }
}

} // namespace

void setShellAction(QAction* action,
                                 ShellActionId id,
                                 bool pageSpecific)
{
    setActionObject(action, id, pageSpecific);
}

void setShellAction(QAbstractButton* button,
                                 ShellActionId id,
                                 bool pageSpecific)
{
    setActionObject(button, id, pageSpecific);
}

void configureApplicationFont(QApplication& app)
{
#ifdef Q_OS_WIN
    const bool english = i18n::isEnglish();
    const QStringList preferredPrimary = english
        ? QStringList{
            QStringLiteral("Segoe UI Variable Text"),
            QStringLiteral("Segoe UI Variable"),
            QStringLiteral("Segoe UI")
        }
        : QStringList{
            QStringLiteral("Segoe UI Variable Text"),
            QStringLiteral("Segoe UI"),
            QStringLiteral("Microsoft YaHei UI"),
            QStringLiteral("Microsoft YaHei")
        };
    QString primaryFamily;
    for (const QString& family : preferredPrimary) {
        if (QFontDatabase::hasFamily(family)) {
            primaryFamily = family;
            break;
        }
    }
    if (!primaryFamily.isEmpty()) {
        QFont font = app.font();
        QStringList families{primaryFamily};
        const QStringList fallbacks = english
            ? QStringList{QStringLiteral("Segoe UI"),
                          QStringLiteral("Microsoft YaHei UI"),
                          QStringLiteral("Microsoft YaHei")}
            : QStringList{QStringLiteral("Microsoft YaHei UI"),
                          QStringLiteral("Microsoft YaHei"),
                          QStringLiteral("Segoe UI")};
        for (const QString& fb : fallbacks) {
            if (!families.contains(fb) && QFontDatabase::hasFamily(fb)) {
                families.append(fb);
            }
        }
        font.setFamilies(families);
        font.setPointSize(9);
        app.setFont(font);
    }
#else
    Q_UNUSED(app);
#endif
}

void installStandardShortcuts(QWidget* owner,
                              QAbstractButton* start,
                              QAbstractButton* cancel,
                              QAbstractButton* previous,
                              QAbstractButton* next,
                              std::function<bool()> onEscapeBeforeCancel)
{
    installShortcut(owner, QStringLiteral("recompare"), Qt::Key_F5, start);
    if (start) appendShortcutTooltip(start, QKeySequence(apptheme::customShortcut(QStringLiteral("recompare")).isEmpty() ? QStringLiteral("F5") : apptheme::customShortcut(QStringLiteral("recompare"))));
    if (owner && (cancel || onEscapeBeforeCancel)) {
        const QString custom = apptheme::customShortcut(QStringLiteral("cancelTask"));
        const QKeySequence seq = custom.isEmpty() ? QKeySequence(Qt::Key_Escape) : QKeySequence(custom);
        if (cancel) appendShortcutTooltip(cancel, seq);
        auto* shortcut = new QShortcut(seq, owner);
        shortcut->setProperty("customShortcutId", QStringLiteral("cancelTask"));
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        QPointer<QAbstractButton> safeCancel(cancel);
        QObject::connect(shortcut, &QShortcut::activated, owner,
                         [safeCancel, onEscapeBeforeCancel = std::move(onEscapeBeforeCancel)]() {
            if (onEscapeBeforeCancel && onEscapeBeforeCancel()) {
                return;
            }
            if (safeCancel && safeCancel->isEnabled()) {
                safeCancel->click();
            }
        });
    }
    installShortcut(owner, QStringLiteral("prevDiff"), Qt::Key_F7, previous);
    if (previous) appendShortcutTooltip(previous, QKeySequence(apptheme::customShortcut(QStringLiteral("prevDiff")).isEmpty() ? QStringLiteral("F7") : apptheme::customShortcut(QStringLiteral("prevDiff"))));
    installShortcut(owner, QStringLiteral("nextDiff"), Qt::Key_F8, next);
    if (next) appendShortcutTooltip(next, QKeySequence(apptheme::customShortcut(QStringLiteral("nextDiff")).isEmpty() ? QStringLiteral("F8") : apptheme::customShortcut(QStringLiteral("nextDiff"))));
}

void bindCustomShortcut(QAction* action, const QString& shortcutId, const QKeySequence& fallback)
{
    if (!action || shortcutId.isEmpty()) return;
    action->setProperty("customShortcutId", shortcutId);
    const QString custom = apptheme::customShortcut(shortcutId);
    action->setShortcut(custom.isEmpty() ? fallback : QKeySequence(custom));
}

void bindCustomShortcut(QShortcut* shortcut, const QString& shortcutId, const QKeySequence& fallback)
{
    if (!shortcut || shortcutId.isEmpty()) return;
    shortcut->setProperty("customShortcutId", shortcutId);
    const QString custom = apptheme::customShortcut(shortcutId);
    shortcut->setKey(custom.isEmpty() ? fallback : QKeySequence(custom));
}

void bindCustomShortcut(QAbstractButton* button, const QString& shortcutId, const QKeySequence& fallback)
{
    if (!button || shortcutId.isEmpty()) return;
    button->setProperty("customShortcutId", shortcutId);
    const QString custom = apptheme::customShortcut(shortcutId);
    const QKeySequence seq = custom.isEmpty() ? fallback : QKeySequence(custom);
    button->setShortcut(seq);
    appendShortcutTooltip(button, seq);
}

void refreshCustomShortcuts(QWidget* root)
{
    if (!root) return;
    const QList<QShortcut*> shortcuts = root->findChildren<QShortcut*>();
    for (QShortcut* sc : shortcuts) {
        const QString id = sc->property("customShortcutId").toString();
        if (!id.isEmpty()) {
            const QString seq = apptheme::customShortcut(id);
            if (!seq.isEmpty()) {
                sc->setKey(QKeySequence(seq));
            }
        }
    }
    const QList<QAction*> actions = root->findChildren<QAction*>();
    for (QAction* act : actions) {
        const QString id = act->property("customShortcutId").toString();
        if (!id.isEmpty()) {
            const QString seq = apptheme::customShortcut(id);
            if (!seq.isEmpty()) {
                act->setShortcut(QKeySequence(seq));
            }
        }
    }
    const QList<QAbstractButton*> buttons = root->findChildren<QAbstractButton*>();
    for (QAbstractButton* btn : buttons) {
        const QString id = btn->property("customShortcutId").toString();
        if (!id.isEmpty()) {
            const QString seq = apptheme::customShortcut(id);
            if (!seq.isEmpty()) {
                btn->setShortcut(QKeySequence(seq));
            }
        }
    }
}

void refreshPagePreferences(QWidget* page)
{
    if (!page) return;
    refreshCustomShortcuts(page);
    const QFont mono = apptheme::monoFont();
    const QList<QWidget*> allWidgets = page->findChildren<QWidget*>();
    for (QWidget* w : allWidgets) {
        if (!w) continue;
        if (auto* ed = qobject_cast<QPlainTextEdit*>(w)) {
            if (ed->font() != mono) {
                ed->setFont(mono);
                ed->document()->setDefaultFont(mono);
            }
            if (ed->viewport()) ed->viewport()->update();
        } else if (auto* iv = qobject_cast<QAbstractItemView*>(w)) {
            if (iv->viewport()) iv->viewport()->update();
        } else if (w->property("bfcThemeAware").toBool()
                   || w->objectName() == QLatin1String("pairedDifferenceOverview")) {
            w->update();
        }
    }
    page->update();
}

void installLinkedFontZoom(QWidget* owner, const QList<QWidget*>& targets)
{
    if (!owner || targets.isEmpty()) {
        return;
    }
    new LinkedFontZoomFilter(owner, targets);
}

void configurePathField(QLabel* label,
                        QLineEdit* edit,
                        QAbstractButton* browse,
                        const QString& accessibleName)
{
    label->setBuddy(edit);
    label->setProperty("sessionPathLabel", true);
    edit->setProperty("sessionPathEdit", true);
    edit->setAccessibleName(accessibleName);
    edit->setAccessibleDescription(i18n::tr("输入路径，或使用旁边的浏览按钮选择。"));
    installPathInputNormalizer(edit);
    pathhistory::install(edit);
    configureBrowseButton(browse, accessibleName);
}

void configurePathField(QLabel* label,
                        QComboBox* combo,
                        QAbstractButton* browse,
                        const QString& accessibleName)
{
    label->setBuddy(combo);
    label->setProperty("sessionPathLabel", true);
    combo->setProperty("sessionPathEdit", true);
    combo->setAccessibleName(accessibleName);
    combo->setAccessibleDescription(i18n::tr("输入路径，或使用路径历史和旁边的浏览按钮。"));
    if (combo->lineEdit()) {
        combo->lineEdit()->setAccessibleName(accessibleName);
        combo->lineEdit()->setAccessibleDescription(combo->accessibleDescription());
        installPathInputNormalizer(combo->lineEdit());
    }
    configureBrowseButton(browse, accessibleName);
}

void configureExport(QAbstractButton* button, const QString& scope)
{
    const QString description = i18n::tr("导出范围：") + scope;
    button->setToolTip(description);
    button->setAccessibleDescription(description);
    if (QWidget* owner = button->window()) {
        const QString actionName = button->objectName() + QStringLiteral("MenuAction");
        for (QAction* action : owner->findChildren<QAction*>(actionName)) {
            action->setToolTip(description);
            action->setStatusTip(description);
            action->setWhatsThis(description);
        }
    }
}


} // namespace workflowux
