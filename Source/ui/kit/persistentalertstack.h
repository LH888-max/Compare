#ifndef BFC_PERSISTENTALERTSTACK_H
#define BFC_PERSISTENTALERTSTACK_H

#include <QHash>
#include <QString>
#include <QWidget>

#include <functional>

class QEvent;
class QFrame;
class QLabel;
class QPushButton;
class QToolButton;
class QVBoxLayout;

// Non-overlapping stack of persistent in-window alert banners (e.g. crash recovery,
// portable read-only notice). Each alert is keyed by an id so distinct notices never
// overwrite each other and remain visible until acted upon or dismissed.
class PersistentAlertStack final : public QWidget {
    Q_OBJECT

public:
    enum class Severity {
        Info,
        Warning,
        Danger
    };

    explicit PersistentAlertStack(QWidget* parent = nullptr);

    void showBanner(const QString& id,
                    const QString& message,
                    const QString& primaryActionText = QString(),
                    std::function<void()> primaryAction = {},
                    const QString& secondaryActionText = QString(),
                    std::function<void()> secondaryAction = {},
                    Severity severity = Severity::Warning);
    void dismissBanner(const QString& id);
    bool hasBanner(const QString& id) const;
    int bannerCount() const { return entries_.size(); }

protected:
    void changeEvent(QEvent* event) override;

private:
    struct Entry {
        QFrame* frame = nullptr;
        QLabel* messageLabel = nullptr;
        QPushButton* primaryBtn = nullptr;
        QPushButton* secondaryBtn = nullptr;
        QToolButton* closeBtn = nullptr;
        std::function<void()> primaryCallback;
        std::function<void()> secondaryCallback;
    };

    void refreshIcons();
    void updateContainerVisibility();

    QVBoxLayout* layout_ = nullptr;
    QHash<QString, Entry> entries_;
};

#endif // BFC_PERSISTENTALERTSTACK_H
