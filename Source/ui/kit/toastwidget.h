#ifndef BFC_TOASTWIDGET_H
#define BFC_TOASTWIDGET_H

#include <QFrame>
#include <functional>

class QEvent;
class QGraphicsDropShadowEffect;
class QLabel;
class QPropertyAnimation;
class QPushButton;
class QTimer;
class QToolButton;

class ToastWidget final : public QFrame {
    Q_OBJECT

public:
    explicit ToastWidget(QWidget* parent = nullptr);

    void showMessage(const QString& message,
                     const QString& actionText = QString(),
                     std::function<void()> onAction = {},
                     int durationMs = 4500);
    void dismiss();
    void reposition();
    QString currentMessage() const;

    static void showToast(QWidget* host, const QString& message, int durationMs = 2400);

protected:
    void changeEvent(QEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void updateShadowColor();
    QPoint targetPosition() const;

    QLabel* messageLabel_ = nullptr;
    QPushButton* actionButton_ = nullptr;
    QToolButton* closeButton_ = nullptr;
    QTimer* timer_ = nullptr;
    QGraphicsDropShadowEffect* shadowEffect_ = nullptr;
    QPropertyAnimation* showAnim_ = nullptr;
    std::function<void()> actionCallback_;
    int pausedRemainingMs_ = 0;
};

#endif // BFC_TOASTWIDGET_H
