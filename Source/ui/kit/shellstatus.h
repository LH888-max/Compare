#ifndef BFC_SHELLSTATUS_H
#define BFC_SHELLSTATUS_H

#include <QList>
#include <QString>
#include <QWidget>

class QAction;
class QLabel;
class QProgressBar;

class QTimer;

namespace workflowux {

struct AppMenus {
    QList<QAction*> session;
    QAction* settings = nullptr;
    QList<QAction*> help;
};

class ShellStatus final : public QWidget {
public:
    ShellStatus(const QString& initialText, QWidget* parent);
    QLabel* messageLabel() const { return messageLabel_; }
    QProgressBar* progressBar() const { return progressBar_; }
    void addIndicator(QWidget* indicator, bool beforeMessage = false);
    QLabel* addMetric(const QString& title, const QString& initialValue);
    static void setMetricVisible(QLabel* valueLabel, bool visible);
    void setProgressIndeterminate(bool busy);
    void syncProgressVisibility();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QLabel* messageLabel_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QTimer* hideTimer_ = nullptr;
    bool syncQueued_ = false;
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
