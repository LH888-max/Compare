#ifndef HOMEDROPZONE_H
#define HOMEDROPZONE_H

#include <QVariantList>
#include <QWidget>

class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QLabel;
class QPaintEvent;
class QPushButton;

class HomeDropZone final : public QWidget {
    Q_OBJECT

public:
    explicit HomeDropZone(QWidget* parent = nullptr);

    void applyTheme();

signals:
    void urlsDropped(const QVariantList& urls);
    void quickStartRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void updateIconTile();

    bool dragActive_ = false;
    QLabel* iconBadge_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* subtitleLabel_ = nullptr;
    QPushButton* quickStartBtn_ = nullptr;
};

#endif // HOMEDROPZONE_H
