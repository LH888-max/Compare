#ifndef HEXINSPECTORBAR_H
#define HEXINSPECTORBAR_H

#include <QFrame>
#include <QPointer>

class HexViewWidget;
class QLabel;
class QToolButton;

class HexInspectorBar : public QFrame {
    Q_OBJECT

public:
    explicit HexInspectorBar(QWidget* parent = nullptr);

    void updateFromView(HexViewWidget* source, bool isRightSide);
    void reset();
    void applyPreferences();

private:
    QToolButton* endianButton_ = nullptr;
    QLabel* valuesLabel_ = nullptr;
    QPointer<HexViewWidget> lastSource_;
    bool lastRightSide_ = false;
    bool bigEndian_ = false;
};

#endif // HEXINSPECTORBAR_H
