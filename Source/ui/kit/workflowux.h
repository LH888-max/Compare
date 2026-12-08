#ifndef WORKFLOWUX_H
#define WORKFLOWUX_H

#include <QList>
#include <QPoint>
#include <QString>
#include <optional>
#include <QWidget>

class QAbstractButton;
class QAction;
class QApplication;
class QComboBox;
class QKeySequence;
class QLabel;
class QLineEdit;
class QLayout;
class QMenuBar;
class QProgressBar;
class QShortcut;
class QTabBar;
class QVBoxLayout;
class QWidget;

namespace texttask {
struct TextSessionState;
}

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

// Typed boundary between the public session shell and the Text page.
// The page keeps its comparison implementation; the host consumes only
// lifecycle and action capabilities through this contract.
class TextPageContract {
public:
    virtual ~TextPageContract() = default;
    virtual bool canRecompare() const = 0;
    virtual bool isComparisonRunning() const = 0;
    virtual void requestCancel() = 0;
    virtual void recompare() = 0;
    virtual void setDropStatus(const QString& message) = 0;
    virtual void dropFiles(const QStringList& paths, QWidget* target, const QPointF& position) = 0;
    virtual bool hasUnsavedChanges() const = 0;
    virtual void setSession(const QString& sessionId) = 0;
    virtual texttask::TextSessionState sessionState() const = 0;
    virtual bool restoreSessionState(const texttask::TextSessionState& state,
                                     QString* error = nullptr) = 0;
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
                              QAbstractButton* next = 0);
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
void setTabSequence(const QList<QWidget*>& widgets);
bool isNeutralDropTarget(const QWidget* container, const QWidget* hit);
std::optional<bool> resolveDropSide(const QWidget* container,
                                    const QPoint& globalPos,
                                    const QList<const QWidget*>& leftWidgets,
                                    const QList<const QWidget*>& rightWidgets);

} // namespace workflowux

#endif
