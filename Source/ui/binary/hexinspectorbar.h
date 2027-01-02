#ifndef HEXINSPECTORBAR_H
#define HEXINSPECTORBAR_H

#include <QFrame>
#include <QPointer>
#include <QVector>
#include <QtGlobal>

#include <functional>

class HexViewWidget;
class QLabel;
class QToolButton;
class QWidget;

class HexInspectorBar : public QFrame {
    Q_OBJECT

public:
    using OffsetMapper = std::function<quint64(bool fromRight, quint64 offset)>;

    explicit HexInspectorBar(QWidget* parent = nullptr);

    void bindViews(HexViewWidget* leftView, HexViewWidget* rightView);
    void setOffsetMapper(OffsetMapper mapper);
    void updateFromView(HexViewWidget* source, bool isRightSide);
    void reset();
    void applyPreferences();
    int differingFieldCount() const { return differingFieldCount_; }
    QToolButton* closeButton() const { return closeButton_; }

protected:
    void changeEvent(QEvent* event) override;

private:
    struct FieldRow {
        QLabel* nameLabel = nullptr;
        QLabel* leftValue = nullptr;
        QLabel* rightValue = nullptr;
    };

    void updateExtendedVisibility();

    QToolButton* endianButton_ = nullptr;
    QToolButton* moreTypesButton_ = nullptr;
    QToolButton* closeButton_ = nullptr;
    QLabel* diffBadge_ = nullptr;
    QLabel* leftRowLabel_ = nullptr;
    QLabel* rightRowLabel_ = nullptr;
    QWidget* extendedContainer_ = nullptr;
    QVector<FieldRow> coreRows_;
    QVector<FieldRow> extendedRows_;
    QPointer<HexViewWidget> leftView_;
    QPointer<HexViewWidget> rightView_;
    QPointer<HexViewWidget> lastSource_;
    OffsetMapper offsetMapper_;
    bool lastRightSide_ = false;
    bool bigEndian_ = false;
    int differingFieldCount_ = 0;
};

#endif // HEXINSPECTORBAR_H
