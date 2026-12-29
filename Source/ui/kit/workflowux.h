#ifndef WORKFLOWUX_H
#define WORKFLOWUX_H

#include <QList>
#include <QObject>
#include <QPoint>
#include <QString>
#include <functional>
#include <optional>
#include <QWidget>

class QAbstractButton;
class QAction;
class QApplication;
class QComboBox;
class QFontMetrics;
class QHeaderView;
class QKeySequence;
class QLabel;
class QLineEdit;
class QLayout;
class QMenuBar;
class QProgressBar;
class QShortcut;
class QSplitter;
class QTabBar;
class QTimer;
class QToolButton;
class QVBoxLayout;
class QWidget;

namespace workflowux {

struct AppMenus {
    QList<QAction*> session;
    QAction* settings = nullptr;
    QList<QAction*> help;
};

class ShellStatus final : public QWidget {
public:
    ShellStatus(const QString& initialText, QWidget* parent, bool centerProgress = true);
    QLabel* messageLabel() const { return messageLabel_; }
    QProgressBar* progressBar() const { return progressBar_; }
    void addIndicator(QWidget* indicator, bool beforeMessage = false);
    void addProgressAction(QWidget* action);
    QLabel* addMetric(const QString& title, const QString& initialValue);

private:
    QLabel* messageLabel_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
};

class CompareShellHeader final : public QWidget {
public:
    CompareShellHeader(QWidget* commands, QWidget* paths, QWidget* parent = nullptr);
    void addExtension(QWidget* extension);
};

enum ShellActionId {
    ShellHome,
    ShellSessions,
    ShellAll,
    ShellDifferences,
    ShellSame,
    ShellPreviousDifference,
    ShellNextDifference,
    ShellSwap,
    ShellReload
};

class CompareShell final : public QWidget {
public:
    CompareShell(CompareShellHeader* header, QWidget* content,
                 ShellStatus* status, QWidget* parent = nullptr,
                 QWidget* details = nullptr);
};

struct ShellAction {
    ShellAction();

    ShellActionId id;
    QString stableName;
    QString displayText;
    QString shortcut;
    QString owner;
    bool pageSpecific;
};

struct SessionMenuCommand {
    QString text;
    QAbstractButton* button = 0;
    QAction* action = nullptr;
};

struct SessionShellCommands {
    QList<SessionMenuCommand> session;
    QList<SessionMenuCommand> file;
    QList<SessionMenuCommand> edit;
    QList<SessionMenuCommand> search;
    QList<SessionMenuCommand> view;
    QList<SessionMenuCommand> tools;
};

QList<ShellAction> shellSlots();

// Register a public Shell action explicitly for QSS styling and shell ownership.
// embedShell only annotates container/role properties and attaches menu shortcuts.
void setShellAction(QAction* action,
                                 ShellActionId id,
                                 bool pageSpecific = false);
void setShellAction(QAbstractButton* button,
                                 ShellActionId id,
                                 bool pageSpecific = false);

void configureApplicationFont(QApplication& app);
void installStandardShortcuts(QWidget* owner,
                              QAbstractButton* start,
                              QAbstractButton* cancel,
                              QAbstractButton* previous = 0,
                              QAbstractButton* next = 0,
                              std::function<bool()> onEscapeBeforeCancel = {});
void bindCustomShortcut(QAction* action, const QString& shortcutId, const QKeySequence& fallback);
void bindCustomShortcut(QShortcut* shortcut, const QString& shortcutId, const QKeySequence& fallback);
void bindCustomShortcut(QAbstractButton* button, const QString& shortcutId, const QKeySequence& fallback);
void refreshCustomShortcuts(QWidget* root);
void applyMonoFontToWidgets(const QList<QWidget*>& targets);
void refreshPagePreferences(QWidget* page);
void installLinkedFontZoom(QWidget* owner, const QList<QWidget*>& targets);
void configurePathField(QLabel* label,
                        QLineEdit* edit,
                        QAbstractButton* browse,
                        const QString& accessibleName);
void configurePathField(QLabel* label,
                        QComboBox* combo,
                        QAbstractButton* browse,
                        const QString& accessibleName);
void configureExport(QAbstractButton* button, const QString& scope);
QMenuBar* createSessionMenuBar(QWidget* parent,
                               const SessionShellCommands& commands,
                               const AppMenus& appMenus = {});
QTabBar* createTitle(QWidget* parent, const QString& title);
void installSessionShell(QVBoxLayout* layout,
                         QWidget* parent,
                         const QString& title,
                         const SessionShellCommands& commands,
                         const AppMenus& appMenus = {});
void embedShell(QWidget* page);
void setStatusBar(QWidget* statusBar);
void setRetryState(QAbstractButton* button,
                   const QString& normalText,
                   bool retry);
void setDisclosureButton(QToolButton* button,
                         bool expanded,
                         const QString& label = QString());
void setTabSequence(const QList<QWidget*>& widgets);
bool isNeutralDropTarget(const QWidget* container, const QWidget* hit);
std::optional<bool> resolveDropSide(const QWidget* container,
                                    const QPoint& globalPos,
                                    const QList<const QWidget*>& leftWidgets,
                                    const QList<const QWidget*>& rightWidgets);

// Path input quote normalization (handles Windows Explorer Ctrl+Shift+C "C:\..."),
// middle elision, smart file-dialog directory memory, and 150ms anti-flicker busy helper.
QString normalizePathInput(const QString& raw);
void installPathInputNormalizer(QLineEdit* edit);
QString elidePathMiddle(const QString& path, const QFontMetrics& fm, int maxWidth);
QString smartDialogDir(const QString& currentPath,
                       const QString& otherPath,
                       const QString& workflowKey);
void rememberDialogDir(const QString& workflowKey, const QString& selectedPath);
QString browseOpenFile(QWidget* parent,
                       const QString& title,
                       const QString& currentPath,
                       const QString& otherPath,
                       const QString& workflowKey,
                       const QString& filter = QString());
QString browseExistingDirectory(QWidget* parent,
                                const QString& title,
                                const QString& currentPath,
                                const QString& otherPath,
                                const QString& workflowKey);
void setDelayedBusyVisible(QWidget* indicator, bool running, int delayMs = 150);
void revealInExplorer(const QString& path);
QString escapePlainToolTip(const QString& rawText);
void showPlainToolTip(const QPoint& globalPos,
                      const QString& rawText,
                      QWidget* widget = nullptr,
                      const QRect& rect = QRect());
void appendShortcutTooltip(QAbstractButton* button, const QKeySequence& seq);
void persistSplitter(QSplitter* splitter, const QString& settingsKey);
void persistHeaderWidths(QHeaderView* header, const QString& settingsKey);

class DelayedBusyController final : public QObject {
    Q_OBJECT

public:
    explicit DelayedBusyController(QObject* parent = nullptr, int delayMs = 150);

    void start(std::function<void(bool)> onBusyVisibilityChanged);
    void stop();
    bool isBusyVisible() const { return busyVisible_; }
    bool isActive() const { return active_; }

private:
    QTimer* timer_ = nullptr;
    std::function<void(bool)> callback_;
    int delayMs_ = 150;
    bool active_ = false;
    bool busyVisible_ = false;
};

} // namespace workflowux

#endif
