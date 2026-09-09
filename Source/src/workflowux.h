#ifndef WORKFLOWUX_H
#define WORKFLOWUX_H

#include <QList>
#include <QString>
#include <QWidget>

class QAbstractButton;
class QAction;
class QApplication;
class QComboBox;
class QLabel;
class QLineEdit;
class QLayout;
class QMenuBar;
class QProgressBar;
class QTabBar;
class QVBoxLayout;
class QWidget;

namespace workflowux {

class CompareShellStatusBar final : public QWidget {
public:
    CompareShellStatusBar(const QString& initialText, QWidget* parent);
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

enum CompareShellActionId {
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
                 CompareShellStatusBar* status, QWidget* parent = nullptr,
                 QWidget* details = nullptr);
};

struct CompareShellActionSlot {
    CompareShellActionSlot();

    CompareShellActionId id;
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

QList<CompareShellActionSlot> compareShellActionSlots();

void configureApplicationFont(QApplication& app);
void installStandardShortcuts(QWidget* owner,
                              QAbstractButton* start,
                              QAbstractButton* cancel,
                              QAbstractButton* previous = 0,
                              QAbstractButton* next = 0);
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
                               const SessionShellCommands& commands);
QTabBar* createSessionTitleBar(QWidget* parent, const QString& title);
void installSessionShell(QVBoxLayout* layout,
                         QWidget* parent,
                         const QString& title,
                         const SessionShellCommands& commands);
void configureEmbeddedSessionShell(QWidget* page);
void configureSessionStatusBar(QWidget* statusBar);
void setRetryState(QAbstractButton* button,
                   const QString& normalText,
                   bool retry);
void setTabSequence(const QList<QWidget*>& widgets);

} // namespace workflowux

#endif
