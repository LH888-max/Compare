#include "workflowux.h"
#include "apptheme.h"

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
#include <QToolBar>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWidget>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}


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

namespace workflowux {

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

    QMenu* session = addMenu(text("会话(S)"), QStringLiteral("sessionMenu"), commands.session);
    if (!appMenus.session.isEmpty()) {
        QAction* first = session->actions().value(0);
        session->insertActions(first, appMenus.session);
        if (first) session->insertSeparator(first);
        session->menuAction()->setEnabled(true);
    }
    addMenu(text("文件(F)"), QStringLiteral("fileMenu"), commands.file);
    addMenu(text("编辑(E)"), QStringLiteral("editMenu"), commands.edit);
    addMenu(text("搜索(R)"), QStringLiteral("searchMenu"), commands.search);
    addMenu(text("视图(V)"), QStringLiteral("viewMenu"), commands.view);
    QMenu* tools = addMenu(text("工具(T)"), QStringLiteral("toolsMenu"), commands.tools);
    if (appMenus.settings) {
        tools->addAction(appMenus.settings);
        tools->menuAction()->setEnabled(true);
    }
    QMenu* help = addMenu(text("帮助(H)"), QStringLiteral("helpMenu"), {});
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

protected:
    QSize tabSizeHint(int index) const override
    {
        QSize sz = QTabBar::tabSizeHint(index);
        if (index >= 0 && index < count()) {
            QFont boldFont = font();
            boldFont.setWeight(QFont::DemiBold);
            const int iconW = tabIcon(index).isNull() ? 0 : (iconSize().width() + 6);
            const int rightWidgetW = tabButton(index, QTabBar::RightSide) ? 26 : 0;
            const int boldW = QFontMetrics(boldFont).horizontalAdvance(tabText(index));
            const int needed = qBound(112, boldW + 30 + iconW + rightWidgetW, 260);
            sz.setWidth(qBound(112, qMax(sz.width() + 12, needed), 260));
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
                const QRect textRect(left, r.top() + (selected ? 1 : 2), right - left, r.height() - 3);
                const QString elided = QFontMetrics(textFont).elidedText(
                    fullText, Qt::ElideRight, textRect.width());
                const bool isDark = palette().color(QPalette::Window).lightnessF() < 0.5;
                const apptheme::Tokens tk = apptheme::tokens(isDark);
                const bool hovered = (opt.state & QStyle::State_MouseOver) != 0;
                const QColor textColor = selected
                    ? tk.accent
                    : (hovered ? tk.textPrimary : tk.textMuted);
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
    tabs->setMaximumHeight(24);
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
    const int preferredHeight = qBound(26, statusBar->fontMetrics().height() + 8, 28);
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

void setTabSequence(const QList<QWidget*>& widgets)
{
    for (int index = 1; index < widgets.size(); ++index) {
        if (widgets.at(index - 1) && widgets.at(index)) {
            QWidget::setTabOrder(widgets.at(index - 1), widgets.at(index));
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
