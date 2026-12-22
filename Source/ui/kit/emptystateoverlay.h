#ifndef EMPTYSTATEOVERLAY_H
#define EMPTYSTATEOVERLAY_H

#include "apptheme.h"

#include <QWidget>
#include <functional>

class QLabel;
class QPushButton;

// Centered Apple-style empty state overlay: soft rounded icon badge + title +
// concise guidance text + optional primary action button.
class EmptyStateOverlay : public QWidget {
    Q_OBJECT

public:
    explicit EmptyStateOverlay(QWidget* parent = nullptr);

    void setIcon(apptheme::IconId id);
    void setTitle(const QString& title);
    void setDescription(const QString& description);
    void setAction(const QString& text, std::function<void()> callback);
    void clearAction();
    void attachTo(QWidget* host);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void syncGeometryToHost();
    void refreshVisuals();

    apptheme::IconId iconId_ = apptheme::IconId::File;
    QLabel* iconBadge_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* descLabel_ = nullptr;
    QPushButton* actionButton_ = nullptr;
    std::function<void()> actionCallback_;
    QWidget* host_ = nullptr;
};

#endif // EMPTYSTATEOVERLAY_H
