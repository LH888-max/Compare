#ifndef BFC_SHELLSTATUS_H
#define BFC_SHELLSTATUS_H

#include <QList>
#include <QString>
#include <QWidget>

class QAction;
class QLabel;
class QProgressBar;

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

class CompareShell final : public QWidget {
public:
    CompareShell(CompareShellHeader* header, QWidget* content,
                 ShellStatus* status, QWidget* parent = nullptr,
                 QWidget* details = nullptr);
};

} // namespace workflowux

#endif // BFC_SHELLSTATUS_H
