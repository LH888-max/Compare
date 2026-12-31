#include "applecolordialog.h"

#include "apptheme_tokens.h"
#include "i18n.h"

#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

#include <array>
#include <functional>

namespace {

void paintCheckerboardRect(QPainter& p, const QRectF& rect, bool dark)
{
    const auto cb = apptheme::checkerboardColors(dark);
    constexpr int cell = 6;
    QPixmap tile(cell * 2, cell * 2);
    tile.fill(cb.first);
    QPainter tp(&tile);
    tp.fillRect(cell, 0, cell, cell, cb.second);
    tp.fillRect(0, cell, cell, cell, cb.second);
    p.fillRect(rect, QBrush(tile));
}

const std::array<QColor, 16>& applePresetColors()
{
    static const std::array<QColor, 16> kPresets = {
        QColor(QStringLiteral("#FF3B30")), QColor(QStringLiteral("#FF9500")),
        QColor(QStringLiteral("#FFCC00")), QColor(QStringLiteral("#34C759")),
        QColor(QStringLiteral("#00C7BE")), QColor(QStringLiteral("#30B0C7")),
        QColor(QStringLiteral("#007AFF")), QColor(QStringLiteral("#5856D6")),
        QColor(QStringLiteral("#AF52DE")), QColor(QStringLiteral("#FF2D55")),
        QColor(QStringLiteral("#A2845E")), QColor(QStringLiteral("#FFFFFF")),
        QColor(QStringLiteral("#D1D1D6")), QColor(QStringLiteral("#8E8E93")),
        QColor(QStringLiteral("#3A3A3C")), QColor(QStringLiteral("#1C1C1E"))
    };
    return kPresets;
}

} // namespace

namespace applecolor::detail {

class ColorSVPlane final : public QWidget {
public:
    explicit ColorSVPlane(QWidget* parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("appleColorSVPlane"));
        setProperty("bfcThemeAware", true);
        setMinimumSize(280, 168);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::CrossCursor);
    }

    void setHsv(qreal h, qreal s, qreal v)
    {
        hue_ = qBound<qreal>(0.0, h, 359.999);
        sat_ = qBound<qreal>(0.0, s, 1.0);
        val_ = qBound<qreal>(0.0, v, 1.0);
        update();
    }

    std::function<void(qreal, qreal)> onChanged;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        constexpr qreal kRingPad = 8.0;
        const QRectF r = QRectF(rect()).adjusted(kRingPad, kRingPad, -kRingPad, -kRingPad);
        QPainterPath clip;
        clip.addRoundedRect(r, 8.0, 8.0);
        p.save();
        p.setClipPath(clip);

        const QColor pureHue = QColor::fromHsvF(static_cast<float>(hue_ / 360.0), 1.0f, 1.0f);
        QLinearGradient hGrad(r.topLeft(), r.topRight());
        hGrad.setColorAt(0.0, Qt::white);
        hGrad.setColorAt(1.0, pureHue);
        p.fillRect(r, hGrad);

        QLinearGradient vGrad(r.topLeft(), r.bottomLeft());
        vGrad.setColorAt(0.0, QColor(0, 0, 0, 0));
        vGrad.setColorAt(1.0, QColor(0, 0, 0, 255));
        p.fillRect(r, vGrad);
        p.restore();

        const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
        p.setPen(QPen(tk.borderStrong, 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(clip);

        const qreal cx = r.left() + sat_ * r.width();
        const qreal cy = r.top() + (1.0 - val_) * r.height();
        p.setPen(QPen(QColor(0, 0, 0, 120), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(cx, cy), 7.5, 7.5);
        p.setPen(QPen(Qt::white, 2.2));
        p.drawEllipse(QPointF(cx, cy), 6.0, 6.0);
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton) {
            dragging_ = true;
            updateFromPos(e->position());
        }
    }

    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (dragging_) updateFromPos(e->position());
    }

    void mouseReleaseEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton) dragging_ = false;
    }

    void keyPressEvent(QKeyEvent* e) override
    {
        constexpr qreal step = 0.025;
        if (e->key() == Qt::Key_Left) sat_ = qMax<qreal>(0.0, sat_ - step);
        else if (e->key() == Qt::Key_Right) sat_ = qMin<qreal>(1.0, sat_ + step);
        else if (e->key() == Qt::Key_Up) val_ = qMin<qreal>(1.0, val_ + step);
        else if (e->key() == Qt::Key_Down) val_ = qMax<qreal>(0.0, val_ - step);
        else { QWidget::keyPressEvent(e); return; }
        update();
        if (onChanged) onChanged(sat_, val_);
    }

private:
    void updateFromPos(const QPointF& pos)
    {
        constexpr qreal kRingPad = 8.0;
        const QRectF r = QRectF(rect()).adjusted(kRingPad, kRingPad, -kRingPad, -kRingPad);
        const qreal w = qMax<qreal>(1.0, r.width());
        const qreal h = qMax<qreal>(1.0, r.height());
        sat_ = qBound<qreal>(0.0, (pos.x() - r.left()) / w, 1.0);
        val_ = qBound<qreal>(0.0, 1.0 - (pos.y() - r.top()) / h, 1.0);
        update();
        if (onChanged) onChanged(sat_, val_);
    }

    qreal hue_ = 0.0;
    qreal sat_ = 1.0;
    qreal val_ = 1.0;
    bool dragging_ = false;
};

class ColorSpectrumBar final : public QWidget {
public:
    enum Mode { Hue, Alpha };

    explicit ColorSpectrumBar(Mode mode, QWidget* parent = nullptr)
        : QWidget(parent), mode_(mode)
    {
        setProperty("bfcThemeAware", true);
        setFixedHeight(20);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
    }

    void setValue(qreal norm)
    {
        value_ = qBound<qreal>(0.0, norm, 1.0);
        update();
    }

    void setBaseColor(const QColor& c)
    {
        baseColor_ = c;
        update();
    }

    std::function<void(qreal)> onChanged;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const bool dark = apptheme::isDark();
        const apptheme::Tokens tk = apptheme::tokens(dark);
        constexpr qreal pad = 8.0;
        const QRectF track(pad, (height() - 10.0) * 0.5, qMax<qreal>(10.0, width() - pad * 2.0), 10.0);
        QPainterPath trackPath;
        trackPath.addRoundedRect(track, 5.0, 5.0);

        p.save();
        p.setClipPath(trackPath);
        if (mode_ == Hue) {
            QLinearGradient g(track.left(), 0, track.right(), 0);
            g.setColorAt(0.000, QColor(255, 0, 0));
            g.setColorAt(0.167, QColor(255, 255, 0));
            g.setColorAt(0.333, QColor(0, 255, 0));
            g.setColorAt(0.500, QColor(0, 255, 255));
            g.setColorAt(0.667, QColor(0, 0, 255));
            g.setColorAt(0.833, QColor(255, 0, 255));
            g.setColorAt(1.000, QColor(255, 0, 0));
            p.fillRect(track, g);
        } else {
            paintCheckerboardRect(p, track, dark);
            QColor c0 = baseColor_;
            c0.setAlpha(0);
            QColor c1 = baseColor_;
            c1.setAlpha(255);
            QLinearGradient g(track.left(), 0, track.right(), 0);
            g.setColorAt(0.0, c0);
            g.setColorAt(1.0, c1);
            p.fillRect(track, g);
        }
        p.restore();

        p.setPen(QPen(tk.borderStrong, 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(trackPath);

        const qreal tx = track.left() + value_ * track.width();
        const QPointF center(tx, track.center().y());
        p.setPen(QPen(QColor(0, 0, 0, 72), 1.0));
        p.setBrush(Qt::white);
        p.drawEllipse(center, 7.0, 7.0);
        QColor dotColor = (mode_ == Hue)
            ? QColor::fromHsvF(static_cast<float>(qBound<qreal>(0.0, value_, 0.9999)), 1.0f, 1.0f)
            : baseColor_;
        dotColor.setAlpha(255);
        p.setPen(Qt::NoPen);
        p.setBrush(dotColor);
        p.drawEllipse(center, 4.0, 4.0);
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton) {
            dragging_ = true;
            updateFromX(e->position().x());
        }
    }

    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (dragging_) updateFromX(e->position().x());
    }

    void mouseReleaseEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton) dragging_ = false;
    }

private:
    void updateFromX(qreal x)
    {
        constexpr qreal pad = 8.0;
        const qreal span = qMax<qreal>(1.0, width() - pad * 2.0);
        value_ = qBound<qreal>(0.0, (x - pad) / span, 1.0);
        update();
        if (onChanged) onChanged(value_);
    }

    Mode mode_;
    qreal value_ = 0.0;
    QColor baseColor_ = Qt::blue;
    bool dragging_ = false;
};

class ColorCompareSwatch final : public QWidget {
public:
    explicit ColorCompareSwatch(QWidget* parent = nullptr) : QWidget(parent)
    {
        setProperty("bfcThemeAware", true);
        setFixedSize(64, 30);
        setToolTip(i18n::tr("左侧为原色（点击恢复），右侧为当前选中色"));
        setCursor(Qt::PointingHandCursor);
    }

    void setColors(const QColor& initial, const QColor& current)
    {
        initial_ = initial;
        current_ = current;
        update();
    }

    std::function<void()> onResetClicked;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const bool dark = apptheme::isDark();
        const apptheme::Tokens tk = apptheme::tokens(dark);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath path;
        path.addRoundedRect(r, 7.0, 7.0);
        p.save();
        p.setClipPath(path);
        paintCheckerboardRect(p, r, dark);
        p.fillRect(QRectF(r.left(), r.top(), r.width() * 0.5, r.height()), initial_);
        p.fillRect(QRectF(r.left() + r.width() * 0.5, r.top(), r.width() * 0.5, r.height()), current_);
        p.restore();
        p.setPen(QPen(tk.borderStrong, 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() == Qt::LeftButton && e->position().x() <= width() * 0.5 && onResetClicked) {
            onResetClicked();
        }
    }

private:
    QColor initial_;
    QColor current_;
};

class ColorPresetStrip final : public QWidget {
public:
    explicit ColorPresetStrip(QWidget* parent = nullptr) : QWidget(parent)
    {
        setProperty("bfcThemeAware", true);
        setFixedHeight(54);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
    }

    void setSelectedColor(const QColor& c)
    {
        selected_ = c;
        update();
    }

    std::function<void(const QColor&)> onPicked;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
        const auto& presets = applePresetColors();
        for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
            const QRectF cell = swatchRect(i);
            const QColor c = presets[static_cast<size_t>(i)];
            const bool active = (selected_.rgb() == c.rgb());
            p.setPen(QPen(active ? tk.accent : tk.borderStrong, active ? 2.0 : 1.0));
            p.setBrush(c);
            p.drawEllipse(cell);
        }
    }

    void mousePressEvent(QMouseEvent* e) override
    {
        if (e->button() != Qt::LeftButton || !onPicked) return;
        const auto& presets = applePresetColors();
        for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
            if (swatchRect(i).adjusted(-3, -3, 3, 3).contains(e->position())) {
                onPicked(presets[static_cast<size_t>(i)]);
                return;
            }
        }
    }

private:
    QRectF swatchRect(int index) const
    {
        constexpr int cols = 8;
        const int row = index / cols;
        const int col = index % cols;
        const qreal cellW = static_cast<qreal>(width()) / cols;
        const qreal cx = cellW * (col + 0.5);
        const qreal cy = row == 0 ? 14.0 : 40.0;
        return QRectF(cx - 10.0, cy - 10.0, 20.0, 20.0);
    }

    QColor selected_;
};

} // namespace applecolor::detail

AppleColorDialog::AppleColorDialog(const QColor& initial, bool showAlpha, QWidget* parent)
    : QDialog(parent),
      initial_(initial.isValid() ? initial : QColor(QStringLiteral("#007AFF"))),
      current_(initial_),
      showAlpha_(showAlpha)
{
    setObjectName(QStringLiteral("appleColorDialog"));
    setProperty("bfcThemeAware", true);
    setWindowTitle(i18n::tr("选择颜色"));
    setModal(true);
    setMinimumWidth(356);
    float h = 0.0f, s = 0.0f, v = 0.0f;
    current_.getHsvF(&h, &s, &v);
    hue_ = (h < 0.0f) ? 0.0 : static_cast<qreal>(h) * 360.0;
    sat_ = static_cast<qreal>(s);
    val_ = static_cast<qreal>(v);
    initUi();
    syncControlsFromColor();
}

void AppleColorDialog::setCurrentColor(const QColor& color)
{
    if (!color.isValid()) return;
    current_ = color;
    if (!showAlpha_) current_.setAlpha(255);
    float h = 0.0f, s = 0.0f, v = 0.0f;
    current_.getHsvF(&h, &s, &v);
    if (h >= 0.0f) hue_ = static_cast<qreal>(h) * 360.0;
    sat_ = static_cast<qreal>(s);
    val_ = static_cast<qreal>(v);
    syncControlsFromColor();
}

QColor AppleColorDialog::getColor(const QColor& initial,
                                  QWidget* parent,
                                  const QString& title,
                                  bool showAlpha)
{
    AppleColorDialog dlg(initial, showAlpha, parent);
    if (!title.trimmed().isEmpty()) {
        dlg.setWindowTitle(title);
    }
    if (dlg.exec() == QDialog::Accepted) {
        return dlg.selectedColor();
    }
    return QColor();
}

void AppleColorDialog::initUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 14);
    root->setSpacing(10);

    svPlane_ = new applecolor::detail::ColorSVPlane(this);
    svPlane_->onChanged = [this](qreal s, qreal v) {
        applyFromHsv(hue_, s, v, current_.alpha());
    };
    root->addWidget(svPlane_, 1);

    hueBar_ = new applecolor::detail::ColorSpectrumBar(applecolor::detail::ColorSpectrumBar::Hue, this);
    hueBar_->setObjectName(QStringLiteral("appleColorHueBar"));
    hueBar_->onChanged = [this](qreal norm) {
        applyFromHsv(norm * 359.999, sat_, val_, current_.alpha());
    };
    root->addWidget(hueBar_);

    if (showAlpha_) {
        alphaBar_ = new applecolor::detail::ColorSpectrumBar(applecolor::detail::ColorSpectrumBar::Alpha, this);
        alphaBar_->setObjectName(QStringLiteral("appleColorAlphaBar"));
        alphaBar_->onChanged = [this](qreal norm) {
            applyFromHsv(hue_, sat_, val_, qRound(norm * 255.0));
        };
        root->addWidget(alphaBar_);
    }

    auto* readoutRow = new QHBoxLayout;
    readoutRow->setSpacing(8);
    compareSwatch_ = new applecolor::detail::ColorCompareSwatch(this);
    compareSwatch_->setObjectName(QStringLiteral("appleColorCompareSwatch"));
    compareSwatch_->onResetClicked = [this]() { setCurrentColor(initial_); };

    auto* hexLabel = new QLabel(QStringLiteral("Hex"), this);
    hexLabel->setProperty("role", QStringLiteral("mutedHint"));
    hexEdit_ = new QLineEdit(this);
    hexEdit_->setObjectName(QStringLiteral("appleColorHexEdit"));
    hexEdit_->setFont(apptheme::monoFont(9));
    hexEdit_->setAccessibleName(i18n::tr("十六进制颜色值"));
    connect(hexEdit_, &QLineEdit::editingFinished, this, &AppleColorDialog::applyFromHexEdit);

    readoutRow->addWidget(compareSwatch_);
    readoutRow->addSpacing(4);
    readoutRow->addWidget(hexLabel);
    readoutRow->addWidget(hexEdit_, 1);
    root->addLayout(readoutRow);

    auto* rgbGrid = new QGridLayout;
    rgbGrid->setHorizontalSpacing(8);
    rgbGrid->setVerticalSpacing(2);
    auto makeChannelSpin = [this](const QString& objName, const QString& acc) {
        auto* sp = new QSpinBox(this);
        sp->setObjectName(objName);
        sp->setRange(0, 255);
        sp->setAccessibleName(acc);
        connect(sp, qOverload<int>(&QSpinBox::valueChanged), this, [this](int) { applyFromRgbSpins(); });
        return sp;
    };
    rSpin_ = makeChannelSpin(QStringLiteral("appleColorRSpin"), QStringLiteral("R"));
    gSpin_ = makeChannelSpin(QStringLiteral("appleColorGSpin"), QStringLiteral("G"));
    bSpin_ = makeChannelSpin(QStringLiteral("appleColorBSpin"), QStringLiteral("B"));
    auto addChannel = [rgbGrid, this](int col, const QString& label, QSpinBox* spin) {
        auto* lbl = new QLabel(label, this);
        lbl->setProperty("role", QStringLiteral("mutedHint"));
        lbl->setAlignment(Qt::AlignCenter);
        rgbGrid->addWidget(spin, 0, col);
        rgbGrid->addWidget(lbl, 1, col);
    };
    addChannel(0, QStringLiteral("R"), rSpin_);
    addChannel(1, QStringLiteral("G"), gSpin_);
    addChannel(2, QStringLiteral("B"), bSpin_);
    if (showAlpha_) {
        aSpin_ = makeChannelSpin(QStringLiteral("appleColorASpin"), QStringLiteral("A"));
        addChannel(3, QStringLiteral("A"), aSpin_);
    }
    root->addLayout(rgbGrid);

    auto* presetTitle = new QLabel(i18n::tr("常用色板"), this);
    presetTitle->setProperty("role", QStringLiteral("groupHeader"));
    root->addWidget(presetTitle);

    presetStrip_ = new applecolor::detail::ColorPresetStrip(this);
    presetStrip_->setObjectName(QStringLiteral("appleColorPresetStrip"));
    presetStrip_->onPicked = [this](const QColor& picked) {
        QColor next = picked;
        if (showAlpha_) next.setAlpha(current_.alpha());
        setCurrentColor(next);
    };
    root->addWidget(presetStrip_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok, this);
    if (auto* okBtn = buttons->button(QDialogButtonBox::Ok)) {
        okBtn->setText(i18n::tr("确定"));
        okBtn->setProperty("primaryAction", true);
        okBtn->setDefault(true);
    }
    if (auto* cancelBtn = buttons->button(QDialogButtonBox::Cancel)) {
        cancelBtn->setText(i18n::tr("取消"));
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void AppleColorDialog::syncControlsFromColor()
{
    if (syncing_) return;
    syncing_ = true;
    svPlane_->setHsv(hue_, sat_, val_);
    hueBar_->setValue(hue_ / 360.0);
    if (alphaBar_) {
        alphaBar_->setBaseColor(current_);
        alphaBar_->setValue(current_.alpha() / 255.0);
    }
    compareSwatch_->setColors(initial_, current_);
    presetStrip_->setSelectedColor(current_);
    {
        const QSignalBlocker br(rSpin_), bg(gSpin_), bb(bSpin_), bh(hexEdit_);
        rSpin_->setValue(current_.red());
        gSpin_->setValue(current_.green());
        bSpin_->setValue(current_.blue());
        if (aSpin_) {
            const QSignalBlocker ba(aSpin_);
            aSpin_->setValue(current_.alpha());
        }
        hexEdit_->setText(current_.name(showAlpha_ ? QColor::HexArgb : QColor::HexRgb).toUpper());
    }
    syncing_ = false;
}

void AppleColorDialog::applyFromHsv(qreal h, qreal s, qreal v, int a)
{
    hue_ = qBound<qreal>(0.0, h, 359.999);
    sat_ = qBound<qreal>(0.0, s, 1.0);
    val_ = qBound<qreal>(0.0, v, 1.0);
    current_ = QColor::fromHsvF(static_cast<float>(hue_ / 360.0),
                                static_cast<float>(sat_),
                                static_cast<float>(val_),
                                static_cast<float>(qBound(0, a, 255)) / 255.0f);
    if (!showAlpha_) current_.setAlpha(255);
    syncControlsFromColor();
}

void AppleColorDialog::applyFromRgbSpins()
{
    if (syncing_) return;
    const int a = (showAlpha_ && aSpin_) ? aSpin_->value() : 255;
    setCurrentColor(QColor(rSpin_->value(), gSpin_->value(), bSpin_->value(), a));
}

void AppleColorDialog::applyFromHexEdit()
{
    if (syncing_) return;
    QString raw = hexEdit_->text().trimmed();
    if (!raw.startsWith(QLatin1Char('#'))) {
        raw.prepend(QLatin1Char('#'));
    }
    const QColor parsed(raw);
    if (parsed.isValid()) {
        setCurrentColor(parsed);
    } else {
        syncControlsFromColor();
    }
}
