#include "workflowux.h"
#include "apptheme.h"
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

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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
    const QString labelText = text("浏览") + accessibleName;
    browse->setToolTip(labelText);
    browse->setAccessibleName(labelText);
    browse->setAccessibleDescription(text("使用文件选择器选择") + accessibleName + text("。"));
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

ShellStatus::ShellStatus(const QString& initialText, QWidget* parent, bool centerProgress)
    : QWidget(parent),
      messageLabel_(new ElidedStatusLabel(initialText, this)),
      progressBar_(new QProgressBar(this))
{
    auto* contents = new QHBoxLayout(this);
    contents->setContentsMargins(0, 0, 0, 0);
    contents->setSpacing(4);
    messageLabel_->setProperty("bfcElidedLabel", true);
    messageLabel_->setWordWrap(false);
    messageLabel_->setMinimumWidth(80);
    messageLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    contents->addWidget(messageLabel_, 1);
    contents->addStretch(centerProgress ? 1 : 0);
    contents->addWidget(progressBar_);
    contents->addStretch(centerProgress ? 1 : 0);
    progressBar_->setMaximumWidth(220);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    progressBar_->setVisible(false);
    QTimer* hideTimer = new QTimer(this);
    hideTimer->setSingleShot(true);
    hideTimer->setInterval(180);
    QObject::connect(hideTimer, &QTimer::timeout, progressBar_, [bar = progressBar_]() {
        if (!bar) return;
        if (bar->value() <= bar->minimum() || bar->value() >= bar->maximum()) {
            bar->setVisible(false);
        }
    });
    QObject::connect(progressBar_, &QProgressBar::valueChanged, this, [bar = progressBar_, hideTimer](int value) {
        if (!bar) return;
        if (value > bar->minimum() && value < bar->maximum()) {
            hideTimer->stop();
            bar->setVisible(true);
        } else {
            hideTimer->start();
        }
    });
    setStatusBar(this);
}

void ShellStatus::addIndicator(QWidget* indicator, bool beforeMessage)
{
    auto* contents = static_cast<QHBoxLayout*>(layout());
    contents->insertWidget(beforeMessage ? 0 : contents->count() - 3, indicator);
}

void ShellStatus::addProgressAction(QWidget* action)
{
    auto* contents = static_cast<QHBoxLayout*>(layout());
    contents->insertWidget(contents->indexOf(progressBar_) + 1, action);
}

QLabel* ShellStatus::addMetric(const QString& title, const QString& initialValue)
{
    auto* contents = static_cast<QHBoxLayout*>(layout());
    auto* titleLabel = new QLabel(title, this);
    titleLabel->setProperty("compareMetricTitle", true);
    titleLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    contents->addWidget(titleLabel);
    auto* value = new ElidedStatusLabel(initialValue, this);
    value->setProperty("compareMetricValue", true);
    value->setProperty("bfcElidedLabel", true);
    value->setMinimumWidth(0);
    value->setMaximumWidth(220);
    value->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    contents->addWidget(value);
    return value;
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
        slot(ShellHome, QStringLiteral("home"), text("主页"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellSessions, QStringLiteral("sessions"), text("会话"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellAll, QStringLiteral("all"), text("全部"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellDifferences, QStringLiteral("differences"), text("差异"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellSame, QStringLiteral("same"), text("相同"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellPreviousDifference, QStringLiteral("previousDifference"), text("上一处"),
             QStringLiteral("F7"), QStringLiteral("CompareShell"), false),
        slot(ShellNextDifference, QStringLiteral("nextDifference"), text("下一处"),
             QStringLiteral("F8"), QStringLiteral("CompareShell"), false),
        slot(ShellSwap, QStringLiteral("swap"), text("交换"), QString(),
             QStringLiteral("CompareShell"), false),
        slot(ShellReload, QStringLiteral("reload"), text("重新比较"), QString("F5"),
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
        object->setProperty("compareShellActionId", static_cast<int>(slot.id));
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
    const QStringList preferredPrimary = {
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
        for (const QString& fb : {QStringLiteral("Microsoft YaHei UI"),
                                  QStringLiteral("Microsoft YaHei"),
                                  QStringLiteral("Segoe UI")}) {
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
                              QAbstractButton* next)
{
    installShortcut(owner, QStringLiteral("recompare"), Qt::Key_F5, start);
    installShortcut(owner, QStringLiteral("cancelTask"), Qt::Key_Escape, cancel);
    installShortcut(owner, QStringLiteral("prevDiff"), Qt::Key_F7, previous);
    installShortcut(owner, QStringLiteral("nextDiff"), Qt::Key_F8, next);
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
    button->setShortcut(custom.isEmpty() ? fallback : QKeySequence(custom));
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

void applyMonoFontToWidgets(const QList<QWidget*>& targets)
{
    const QFont mono = apptheme::monoFont();
    for (QWidget* w : targets) {
        if (!w) continue;
        w->setFont(mono);
        if (auto* plain = qobject_cast<QPlainTextEdit*>(w)) {
            plain->document()->setDefaultFont(mono);
            if (plain->viewport()) plain->viewport()->update();
        } else if (auto* view = qobject_cast<QAbstractItemView*>(w)) {
            view->updateGeometry();
            if (view->viewport()) view->viewport()->update();
        } else {
            w->update();
        }
    }
}

void refreshPagePreferences(QWidget* page)
{
    if (!page) return;
    refreshCustomShortcuts(page);
    const QFont mono = apptheme::monoFont();
    const QList<QPlainTextEdit*> editors = page->findChildren<QPlainTextEdit*>();
    for (QPlainTextEdit* ed : editors) {
        if (!ed) continue;
        ed->setFont(mono);
        ed->document()->setDefaultFont(mono);
        if (ed->viewport()) ed->viewport()->update();
    }
    const QList<QAbstractItemView*> views = page->findChildren<QAbstractItemView*>();
    for (QAbstractItemView* iv : views) {
        if (!iv) continue;
        if (iv->viewport()) iv->viewport()->update();
    }
    const QList<QWidget*> overviews = page->findChildren<QWidget*>(QStringLiteral("pairedDifferenceOverview"));
    for (QWidget* ov : overviews) {
        if (ov) ov->update();
    }
    const QList<QWidget*> allWidgets = page->findChildren<QWidget*>();
    for (QWidget* w : allWidgets) {
        if (w && w->property("bfcThemeAware").toBool()) {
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
    edit->setAccessibleDescription(text("输入路径，或使用旁边的浏览按钮选择。"));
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
    combo->setAccessibleDescription(text("输入路径，或使用路径历史和旁边的浏览按钮。"));
    if (combo->lineEdit()) {
        combo->lineEdit()->setAccessibleName(accessibleName);
        combo->lineEdit()->setAccessibleDescription(combo->accessibleDescription());
    }
    configureBrowseButton(browse, accessibleName);
}

void configureExport(QAbstractButton* button, const QString& scope)
{
    const QString description = text("导出范围：") + scope;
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

namespace {

void attachMenuShortcuts(QWidget* host, QMenu* menu)
{
    if (!host || !menu) {
        return;
    }
    for (QAction* action : menu->actions()) {
        if (!action) {
            continue;
        }
        if (QMenu* sub = action->menu()) {
            attachMenuShortcuts(host, sub);
            continue;
        }
        bool owned = false;
        for (QObject* p = action->parent(); p; p = p->parent()) {
            if (p == host) {
                owned = true;
                break;
            }
        }
        if (owned && !action->shortcut().isEmpty()) {
            action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
            if (!host->actions().contains(action)) {
                host->addAction(action);
            }
        }
    }
}

} // namespace

QMenuBar* createSessionMenuBar(QWidget* parent,
                               const SessionShellCommands& commands,
                               const AppMenus& appMenus)
{
    QMenuBar* menuBar = new QMenuBar(parent);
    menuBar->setObjectName(QStringLiteral("sessionMenuBar"));

    const auto addMenu = [menuBar](const QString& title,
                                   const QString& objectName,
                                   const QList<SessionMenuCommand>& menuCommands) {
        QMenu* menu = menuBar->addMenu(title);
        menu->setObjectName(objectName);
        for (const SessionMenuCommand& command : menuCommands) {
            if (command.action) {
                menu->addAction(command.action);
                continue;
            }
            if (!command.button) {
                continue;
            }
            QAction* action = menu->addAction(command.text);
            action->setObjectName(command.button->objectName()
                                  + QStringLiteral("MenuAction"));
            action->setCheckable(command.button->isCheckable());
            const QString description = !command.button->toolTip().isEmpty()
                ? command.button->toolTip()
                : command.button->accessibleDescription();
            action->setToolTip(description);
            action->setStatusTip(description);
            action->setWhatsThis(description);
            QObject::connect(action, &QAction::triggered,
                             command.button, [button = command.button]() {
                if (button->isEnabled()) {
                    button->click();
                }
            });
            QObject::connect(menu, &QMenu::aboutToShow,
                             action, [action, button = command.button]() {
                action->setEnabled(button->isEnabled());
                if (action->isCheckable()) {
                    action->setChecked(button->isChecked());
                }
                const QString description = !button->toolTip().isEmpty()
                    ? button->toolTip()
                    : button->accessibleDescription();
                action->setToolTip(description);
                action->setStatusTip(description);
                action->setWhatsThis(description);
            });
        }
        menu->menuAction()->setEnabled(!menu->isEmpty());
        return menu;
    };

    QMenu* session = addMenu(text("会话"), QStringLiteral("sessionMenu"), commands.session);
    if (!appMenus.session.isEmpty()) {
        QAction* first = session->actions().value(0);
        session->insertActions(first, appMenus.session);
        if (first) session->insertSeparator(first);
        session->menuAction()->setEnabled(true);
    }
    addMenu(text("文件"), QStringLiteral("fileMenu"), commands.file);
    addMenu(text("编辑"), QStringLiteral("editMenu"), commands.edit);
    addMenu(text("搜索"), QStringLiteral("searchMenu"), commands.search);
    addMenu(text("视图"), QStringLiteral("viewMenu"), commands.view);
    QMenu* tools = addMenu(text("工具"), QStringLiteral("toolsMenu"), commands.tools);
    if (appMenus.settings) {
        tools->addAction(appMenus.settings);
        tools->menuAction()->setEnabled(true);
    }
    QMenu* help = addMenu(text("帮助"), QStringLiteral("helpMenu"), {});
    help->addActions(appMenus.help);
    help->menuAction()->setEnabled(!help->isEmpty());
    return menuBar;
}

class SessionTabBar final : public QTabBar {
public:
    explicit SessionTabBar(QWidget* parent = nullptr)
        : QTabBar(parent)
    {
        setElideMode(Qt::ElideRight);
        setUsesScrollButtons(true);
    }

    QSize sizeHint() const override
    {
        if (count() == 0) {
            return QSize(0, 32);
        }
        return QTabBar::sizeHint();
    }

    QSize minimumSizeHint() const override
    {
        if (count() == 0) {
            return QSize(0, 32);
        }
        return QTabBar::minimumSizeHint();
    }

protected:
    void tabInserted(int index) override
    {
        QTabBar::tabInserted(index);
        updateGeometry();
    }

    void tabRemoved(int index) override
    {
        QTabBar::tabRemoved(index);
        updateGeometry();
    }

    QSize tabSizeHint(int index) const override
    {
        QSize sz = QTabBar::tabSizeHint(index);
        if (index >= 0 && index < count()) {
            QFont boldFont = font();
            boldFont.setWeight(QFont::DemiBold);
            const int iconW = tabIcon(index).isNull() ? 0 : (iconSize().width() + 6);
            const int rightWidgetW = tabButton(index, QTabBar::RightSide) ? 26 : 0;
            const int boldW = QFontMetrics(boldFont).horizontalAdvance(tabText(index));
            const int needed = qBound(112, boldW + 30 + iconW + rightWidgetW, 340);
            sz.setWidth(qBound(112, qMax(sz.width() + 12, needed), 340));
        }
        return sz;
    }

    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QStylePainter painter(this);
        for (int i = 0; i < count(); ++i) {
            QStyleOptionTab opt;
            initStyleOption(&opt, i);
            const QString fullText = opt.text;
            const QIcon icon = opt.icon;
            opt.text.clear();
            opt.icon = QIcon();
            painter.drawControl(QStyle::CE_TabBarTabShape, opt);

            const bool selected = (i == currentIndex());
            QFont textFont = font();
            if (selected) {
                textFont.setWeight(QFont::DemiBold);
            }
            painter.setFont(textFont);

            const QRect r = opt.rect;
            int left = r.left() + 14;
            int right = r.right() - 10;
            if (QWidget* rb = tabButton(i, QTabBar::RightSide)) {
                right = qMin(right, rb->geometry().left() - 4);
            }
            if (!icon.isNull()) {
                const QSize isz = iconSize().isValid() ? iconSize() : QSize(14, 14);
                const QRect iconRect(left, r.center().y() - isz.height() / 2 + 1, isz.width(), isz.height());
                icon.paint(&painter, iconRect, Qt::AlignCenter,
                           isEnabled() ? QIcon::Normal : QIcon::Disabled);
                left += isz.width() + 6;
            }
            if (right > left) {
                const QRect textRect(left, r.top(), right - left, r.height());
                const QString elided = QFontMetrics(textFont).elidedText(
                    fullText, Qt::ElideRight, textRect.width());
                const bool isDark = apptheme::isDark();
                const apptheme::Tokens tk = apptheme::tokens(isDark);
                const bool hovered = (opt.state & QStyle::State_MouseOver) != 0;
                const QColor textColor = selected
                    ? tk.textPrimary
                    : (hovered ? tk.textPrimary : tk.textSecondary);
                painter.setPen(textColor);
                painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, elided);
            }
        }
    }
};

QTabBar* createTitle(QWidget* parent, const QString& title)
{
    QTabBar* tabs = new SessionTabBar(parent);
    tabs->setObjectName(QStringLiteral("sessionTabs"));
    tabs->setDocumentMode(true);
    tabs->setDrawBase(false);
    tabs->setExpanding(false);
    tabs->setTabsClosable(false);
    tabs->addTab(title);
    tabs->setTabToolTip(0, text("当前会话标签"));
    tabs->setAccessibleName(text("当前会话"));
    return tabs;
}

void installSessionShell(QVBoxLayout* layout,
                         QWidget* parent,
                         const QString& title,
                         const SessionShellCommands& commands,
                         const AppMenus& appMenus)
{
    if (!layout || !parent) {
        return;
    }
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(4);
    parent->setProperty("compareShellPage", true);
    layout->setMenuBar(createSessionMenuBar(parent, commands, appMenus));
    if (appMenus.session.isEmpty()) layout->insertWidget(0, createTitle(parent, title));
    embedShell(parent);
}

void embedShell(QWidget* page)
{
    if (!page) {
        return;
    }
    page->setProperty("compareShellPage", true);
    page->setAttribute(Qt::WA_StyledBackground, true);
    const QList<QPair<QString, QString> > sections = {
        {QStringLiteral("sessionHeader"), QStringLiteral("header")},
        {QStringLiteral("sessionCommandRow"), QStringLiteral("command")},
        {QStringLiteral("sessionPathBar"), QStringLiteral("path")},
        {QStringLiteral("sessionContent"), QStringLiteral("content")},
        {QStringLiteral("sessionStatusBar"), QStringLiteral("status")}
    };
    for (const QPair<QString, QString>& section : sections) {
        if (QWidget* widget = page->findChild<QWidget*>(section.first)) {
            widget->setProperty("compareShellSection", section.second);
            widget->setProperty("compareShellContainer", section.second);
        }
    }

    // Keep the pane header contract in one place while leaving each view's
    // existing layout, fixed heights and content widgets untouched.  The
    // properties are consumed by the shared application stylesheet and by
    // responsive UI tests; no QAction or child widget is reparented here.
    if (QWidget* pathBar = page->findChild<QWidget*>(
            QStringLiteral("sessionPathBar"))) {
        pathBar->setProperty("compareShellContainer", QStringLiteral("paneHeader"));
        const QList<QWidget*> pathChildren = pathBar->findChildren<QWidget*>();
        for (QWidget* child : pathChildren) {
            if (child->property("sessionPathLabel").toBool()) {
                child->setProperty("compareShellRole", QStringLiteral("pathLabel"));
            } else if (child->property("sessionPathEdit").toBool()) {
                child->setProperty("compareShellRole", QStringLiteral("pathField"));
            } else if (child->property("sessionPathBrowse").toBool()) {
                child->setProperty("compareShellRole", QStringLiteral("pathBrowse"));
            } else if (child->objectName() == QLatin1String("paneInfoLabel")) {
                child->setProperty("compareShellRole", QStringLiteral("fileInfo"));
            }
        }
    }

    const QList<QAbstractButton*> buttons = page->findChildren<QAbstractButton*>();
    for (QAbstractButton* button : buttons) {
        if (button->property("compareShellAction").isValid()) {
            continue;
        }
        const QString objectName = button->objectName().toLower();
        QString actionName;
        if (objectName.contains(QStringLiteral("previous"))) {
            actionName = QStringLiteral("previousDifference");
        } else if (objectName.contains(QStringLiteral("next"))) {
            actionName = QStringLiteral("nextDifference");
        } else if (objectName.contains(QStringLiteral("swap"))) {
            actionName = QStringLiteral("swap");
        } else if (objectName.contains(QStringLiteral("reload"))) {
            actionName = QStringLiteral("reload");
        } else if (objectName.contains(QStringLiteral("diffs"))
                   || objectName.contains(QStringLiteral("differences"))) {
            actionName = QStringLiteral("differences");
        } else if (objectName.contains(QStringLiteral("same"))) {
            actionName = QStringLiteral("same");
        } else if (objectName.endsWith(QStringLiteral("allbutton"))) {
            actionName = QStringLiteral("all");
        }
        if (!actionName.isEmpty()) {
            button->setProperty("compareShellAction", actionName);
            button->setProperty("compareShellActionOwner", QStringLiteral("CompareShell"));
            button->setProperty("compareShellActionPageSpecific", false);
        }
    }
    if (QMenuBar* menuBar = page->findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
        for (QAction* top : menuBar->actions()) {
            attachMenuShortcuts(page, top->menu());
        }
    }
    if (QLayout* layout = page->layout()) {
        layout->setProperty("compareShellLayout", true);
    }
}

void setStatusBar(QWidget* statusBar)
{
    if (!statusBar) {
        return;
    }
    statusBar->setObjectName(QStringLiteral("sessionStatusBar"));
    statusBar->setProperty("sessionSection", QStringLiteral("statusBar"));
    statusBar->setProperty("compareShellSection", QStringLiteral("status"));
    statusBar->setProperty("compareShellContainer", QStringLiteral("status"));
    const int preferredHeight = qMax(26, statusBar->fontMetrics().height() + 8);
    statusBar->setMinimumHeight(preferredHeight);
    statusBar->setMaximumHeight(preferredHeight);
}

void setRetryState(QAbstractButton* button,
                   const QString& normalText,
                   bool retry)
{
    const QString buttonText = retry ? text("重试") : normalText;
    button->setProperty("workflowCommandText", buttonText);
    button->setText(buttonText);
    button->setToolTip(retry ? text("修正输入或规则后按 F5 重试。") : QString());
    button->setAccessibleDescription(button->toolTip());
}

void setDisclosureButton(QToolButton* button,
                         bool expanded,
                         const QString& label)
{
    if (!button) {
        return;
    }
    button->setArrowType(Qt::NoArrow);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setIcon(apptheme::icon(expanded ? apptheme::IconId::ChevronDown
                                            : apptheme::IconId::Rules));
    button->setIconSize(QSize(12, 12));
    button->setProperty("sectionToggle", true);
    button->setProperty("bfcThemeAware", true);
    if (!label.isEmpty()) {
        button->setText(label);
    }
}

void setTabSequence(const QList<QWidget*>& widgets)
{
    for (int index = 1; index < widgets.size(); ++index) {
        QWidget* prev = widgets.at(index - 1);
        QWidget* curr = widgets.at(index);
        if (prev && curr && prev->window() == curr->window()) {
            QWidget::setTabOrder(prev, curr);
        }
    }
}

bool isNeutralDropTarget(const QWidget* container, const QWidget* hit)
{
    for (const QWidget* cur = hit; cur; cur = cur->parentWidget()) {
        if (qobject_cast<const QStatusBar*>(cur)
            || qobject_cast<const QToolBar*>(cur)
            || qobject_cast<const QMenuBar*>(cur)
            || qobject_cast<const QTabBar*>(cur)) {
            return true;
        }
        const QString shellSection = cur->property("compareShellSection").toString();
        if (shellSection == QLatin1String("status")
            || shellSection == QLatin1String("command")) {
            return true;
        }
        const QString sessionSection = cur->property("sessionSection").toString();
        if (sessionSection == QLatin1String("statusBar")
            || sessionSection == QLatin1String("commandBar")
            || sessionSection == QLatin1String("advancedArea")) {
            return true;
        }
        const QString name = cur->objectName();
        if (name == QLatin1String("sessionStatusBar")
            || name == QLatin1String("mainTitleBar")
            || name == QLatin1String("textStatusBar")
            || name == QLatin1String("textStatus")
            || name == QLatin1String("workspaceMessageBar")
            || name == QLatin1String("sessionCommandRow")
            || name == QLatin1String("sessionAdvancedRow")
            || name == QLatin1String("legendFrame")
            || name == QLatin1String("textDifferenceOverview")
            || name == QLatin1String("binaryDifferenceOverview")
            || name == QLatin1String("pairedDifferenceOverview")
            || name == QLatin1String("textCenterGutter")) {
            return true;
        }
        if (cur == container) {
            break;
        }
    }
    return false;
}

std::optional<bool> resolveDropSide(const QWidget* container,
                                    const QPoint& globalPos,
                                    const QList<const QWidget*>& leftWidgets,
                                    const QList<const QWidget*>& rightWidgets)
{
    if (!container || container->width() <= 0) {
        return std::nullopt;
    }
    const QPoint local = container->mapFromGlobal(globalPos);
    if (!container->rect().contains(local)) {
        return std::nullopt;
    }
    if (const QWidget* hit = container->childAt(local)) {
        for (const QWidget* widget : leftWidgets) {
            if (widget && (widget == hit || widget->isAncestorOf(hit))) {
                return false;
            }
        }
        for (const QWidget* widget : rightWidgets) {
            if (widget && (widget == hit || widget->isAncestorOf(hit))) {
                return true;
            }
        }
        if (isNeutralDropTarget(container, hit)) {
            return std::nullopt;
        }
    }
    return local.x() >= (container->width() / 2);
}

} // namespace workflowux
