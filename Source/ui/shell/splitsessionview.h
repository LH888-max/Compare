#ifndef SPLITSESSIONVIEW_H
#define SPLITSESSIONVIEW_H

#include <QPointer>
#include <QSplitter>
#include <QString>

class QFrame;
class QLabel;
class QStackedWidget;
class QToolButton;
class QVBoxLayout;
class QWidget;

class SplitSessionView final : public QSplitter {
    Q_OBJECT

public:
    explicit SplitSessionView(QStackedWidget* primaryStack, QWidget* parent = nullptr);

    bool isSplitActive() const;
    QString secondarySessionId() const;
    QWidget* secondaryPage() const;

    void setSecondarySession(const QString& sessionId,
                             const QString& title,
                             QWidget* page);
    void updateSecondaryTitle(const QString& title);
    QWidget* clearSecondary(QStackedWidget* returnTarget = nullptr);
    void applyTheme();
    void updateActiveSideFromFocus(QWidget* focusWidget);

signals:
    void promoteSecondaryRequested(const QString& sessionId);
    void closeSplitRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    QPointer<QStackedWidget> primaryStack_;
    QFrame* secondaryHost_ = nullptr;
    QFrame* secondaryHeader_ = nullptr;
    QLabel* secondaryBadge_ = nullptr;
    QLabel* secondaryTitleLabel_ = nullptr;
    bool secondaryFocused_ = false;
    QToolButton* promoteBtn_ = nullptr;
    QToolButton* closeSplitBtn_ = nullptr;
    QWidget* secondaryBody_ = nullptr;
    QVBoxLayout* secondaryBodyLayout_ = nullptr;
    QString secondarySessionId_;
    QPointer<QWidget> secondaryPage_;
};

#endif // SPLITSESSIONVIEW_H
