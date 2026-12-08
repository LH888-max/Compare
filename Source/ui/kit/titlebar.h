#ifndef TITLEBAR_H
#define TITLEBAR_H

#include <QWidget>

class QLabel;
class QPoint;
class QResizeEvent;
class QTabBar;
class QToolButton;

class TitleBar : public QWidget {
    Q_OBJECT

public:
    enum class HitZone {
        Client,
        Caption,
        MaxButton
    };

    explicit TitleBar(QTabBar* tabs, QWidget* parent = nullptr);

    QToolButton* menuButton() const { return menuButton_; }
    QToolButton* homeButton() const { return homeButton_; }
    QToolButton* addButton() const { return addButton_; }
    QToolButton* searchButton() const { return searchButton_; }
    QToolButton* themeButton() const { return themeButton_; }
    QToolButton* minButton() const { return minButton_; }
    QToolButton* maxButton() const { return maxButton_; }
    QToolButton* closeButton() const { return closeButton_; }

    HitZone hitTestLocal(const QPoint& pos) const;
    void setHomeActive(bool active);
    void setDark(bool dark);
    void setMaximized(bool maximized);
    void setMaxHovered(bool hovered);
    void setMaxPressed(bool pressed);
    void refreshIcons();

signals:
    void homeClicked();
    void searchClicked();
    void themeToggled();
    void minClicked();
    void maxClicked();
    void closeClicked();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void syncSearchLabel();

    QLabel* brandIcon_ = nullptr;
    QToolButton* menuButton_ = nullptr;
    QToolButton* homeButton_ = nullptr;
    QTabBar* tabs_ = nullptr;
    QToolButton* addButton_ = nullptr;
    QToolButton* searchButton_ = nullptr;
    QToolButton* themeButton_ = nullptr;
    QToolButton* minButton_ = nullptr;
    QToolButton* maxButton_ = nullptr;
    QToolButton* closeButton_ = nullptr;
    bool dark_ = false;
};

#endif // TITLEBAR_H
