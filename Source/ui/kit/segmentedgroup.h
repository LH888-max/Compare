#ifndef SEGMENTEDGROUP_H
#define SEGMENTEDGROUP_H

#include <QFrame>
#include <QList>
#include <QPointer>
#include <QRectF>

class QAbstractButton;
class QHBoxLayout;
class QVariantAnimation;

// Apple-style recessed track + animated elevated pill slider wrapping existing
// checkable QAbstractButton instances without changing their class or objectName.
class SegmentedGroup : public QFrame {
    Q_OBJECT

public:
    explicit SegmentedGroup(QWidget* parent = nullptr);
    ~SegmentedGroup() override;

    void addButton(QAbstractButton* button);
    void setButtons(const QList<QAbstractButton*>& buttons);
    QList<QAbstractButton*> buttons() const;
    void refreshSelection(bool animate = false);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QRectF targetThumbRect() const;
    void animateThumbTo(const QRectF& target, bool animate);
    void updateDividers();

    QHBoxLayout* layout_ = nullptr;
    QList<QPointer<QAbstractButton>> buttons_;
    QRectF thumbRect_;
    bool hasThumb_ = false;
    bool destroying_ = false;
    QVariantAnimation* anim_ = nullptr;
};

#endif // SEGMENTEDGROUP_H
