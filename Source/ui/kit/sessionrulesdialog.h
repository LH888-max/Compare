#ifndef BFC_SESSIONRULESDIALOG_H
#define BFC_SESSIONRULESDIALOG_H

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <functional>

class IWorkflowPage;
class QComboBox;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTabBar;
class QToolButton;
class QWidget;

// Apple-style tabbed session rules dialog replacing multi-row inline drawers.
// Hosts existing page option controls directly so member pointers, findChild<>
// contracts, and session serialization remain 100% intact while permanently
// freeing >=85% viewport area for comparison content.
class SessionRulesDialog : public QDialog {
    Q_OBJECT

public:
    enum class ApplyScope {
        CurrentViewOnly = 0,
        AlsoUpdateDefault = 1
    };

    explicit SessionRulesDialog(const QString& title, QWidget* parent = nullptr);

    int addTab(const QString& label, QWidget* pageWidget);
    void setCurrentTab(int index);
    int currentTab() const;
    void setResetHandler(std::function<void()> onReset);
    void setApplyHandler(std::function<void()> onApply);
    void setWorkflowPage(IWorkflowPage* page);
    ApplyScope applyScope() const;
    void setApplyScope(ApplyScope scope);

    // Creates a macOS Unified Panel card with an external muted group header,
    // rounded surface card, and 1px hairline dividers between rows.
    static QWidget* createGroupCard(const QString& groupTitle,
                                    const QList<QWidget*>& rows,
                                    QWidget* parent = nullptr);

    // Non-blocking open (no nested exec()). Captures a control snapshot so Cancel
    // restores previous values and OK commits via applyHandler / rulesApplied().
    void openRules();
    void toggleRules();

signals:
    void rulesApplied();
    void defaultsUpdated(const QString& workflowId);

public slots:
    void reject() override;
    void accept() override;

private:
    struct ControlSnapshot {
        QPointer<QWidget> widget;
        QVariant value;
    };

    IWorkflowPage* resolveWorkflowPage() const;
    void captureSnapshot();
    void restoreSnapshot();
    void syncTabBarVisibility();

    QTabBar* tabBar_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    QToolButton* helpButton_ = nullptr;
    QPushButton* resetButton_ = nullptr;
    QComboBox* applyScopeCombo_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QPushButton* okButton_ = nullptr;
    IWorkflowPage* workflowPage_ = nullptr;
    std::function<void()> resetHandler_;
    std::function<void()> applyHandler_;
    QList<ControlSnapshot> snapshot_;
};

#endif // BFC_SESSIONRULESDIALOG_H
