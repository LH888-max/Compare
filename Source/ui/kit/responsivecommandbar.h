#ifndef RESPONSIVECOMMANDBAR_H
#define RESPONSIVECOMMANDBAR_H

#include <QWidget>

class QAbstractButton;
class QAction;
class QHBoxLayout;
class QMenu;
class QResizeEvent;
class QSpacerItem;
class QToolButton;

class ResponsiveCommandBar : public QWidget {
    Q_OBJECT

public:
    enum Priority {
        Essential,
        Secondary,
        WideOnly,
        OverflowOnly
    };

    explicit ResponsiveCommandBar(const QString& objectName, QWidget* parent = 0);
    ~ResponsiveCommandBar() override;

    void addButton(QAbstractButton* button, Priority priority,
                   const QString& compactText = QString());
    void addSeparator(Priority priority = Secondary);
    void addWidget(QWidget* widget, int stretch = 0);
    void addAuxiliaryWidget(QWidget* widget, Priority priority, int stretch = 0,
                            QAction* overflowAction = nullptr);
    void addStretch(int stretch = 1);
    void refreshLayout();
    QMenu* overflowMenu() const { return overflowMenu_; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void syncOverflowActions();

private:
    struct Item;
    struct AuxiliaryItem;
    void updateMode();
    int stableHeight() const;

    QHBoxLayout* layout_;
    QToolButton* overflowButton_;
    QMenu* overflowMenu_;
    QSpacerItem* trailingSpacer_;
    bool hasExplicitStretch_;
    QList<Item*> items_;
    QList<AuxiliaryItem*> auxiliaryItems_;
    QString currentMode_;
    bool modeDirty_ = true;
    int lastLogicalWidth_ = -1;
    int lastAvailWidth_ = -1;
    int lastItemCount_ = -1;
};

#endif
