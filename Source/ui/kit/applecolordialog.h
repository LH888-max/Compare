#ifndef APPLECOLORDIALOG_H
#define APPLECOLORDIALOG_H

#include <QColor>
#include <QDialog>
#include <QVector>

class QLabel;
class QLineEdit;
class QSpinBox;

namespace applecolor::detail {
class ColorSVPlane;
class ColorSpectrumBar;
class ColorCompareSwatch;
class ColorPresetStrip;
} // namespace applecolor::detail

class AppleColorDialog final : public QDialog {
    Q_OBJECT

public:
    explicit AppleColorDialog(const QColor& initial,
                              bool showAlpha = false,
                              QWidget* parent = nullptr);

    QColor selectedColor() const { return current_; }
    void setCurrentColor(const QColor& color);

    static QColor getColor(const QColor& initial,
                           QWidget* parent = nullptr,
                           const QString& title = QString(),
                           bool showAlpha = false);

private:
    void initUi();
    void syncControlsFromColor();
    void applyFromHsv(qreal h, qreal s, qreal v, int a);
    void applyFromRgbSpins();
    void applyFromHexEdit();

    QColor initial_;
    QColor current_;
    qreal hue_ = 0.0;
    qreal sat_ = 1.0;
    qreal val_ = 1.0;
    bool showAlpha_ = false;
    bool syncing_ = false;

    applecolor::detail::ColorSVPlane* svPlane_ = nullptr;
    applecolor::detail::ColorSpectrumBar* hueBar_ = nullptr;
    applecolor::detail::ColorSpectrumBar* alphaBar_ = nullptr;
    applecolor::detail::ColorCompareSwatch* compareSwatch_ = nullptr;
    applecolor::detail::ColorPresetStrip* presetStrip_ = nullptr;
    QLineEdit* hexEdit_ = nullptr;
    QSpinBox* rSpin_ = nullptr;
    QSpinBox* gSpin_ = nullptr;
    QSpinBox* bSpin_ = nullptr;
    QSpinBox* aSpin_ = nullptr;
};

#endif // APPLECOLORDIALOG_H
