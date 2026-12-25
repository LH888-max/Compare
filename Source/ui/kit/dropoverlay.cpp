#include "dropoverlay.h"
#include "apptheme.h"

#include <QPainter>
#include <QPainterPath>

DropOverlay::DropOverlay(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("compareDropOverlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    hide();
}

void DropOverlay::showForPosition(const QPoint& localPos,
                                  int urlCount,
                                  int zoneCount,
                                  const QRect& targetRect)
{
    if (targetRect.isValid()) {
        setGeometry(targetRect);
    } else if (parentWidget()) {
        setGeometry(parentWidget()->rect());
    }
    urlCount_ = qMax(1, urlCount);
    zoneCount_ = (zoneCount == 3) ? 3 : 2;
    if (urlCount_ >= 2) {
        activeSide_ = 0;
    } else if (zoneCount_ == 3) {
        const int third = qMax(1, width() / 3);
        if (localPos.x() < third) activeSide_ = 1;
        else if (localPos.x() < third * 2) activeSide_ = 3;
        else activeSide_ = 2;
    } else {
        activeSide_ = localPos.x() < (width() / 2) ? 1 : 2;
    }
    if (!isVisible()) {
        show();
    }
    raise();
    update();
}

void DropOverlay::hideOverlay()
{
    if (isVisible()) {
        hide();
    }
}

void DropOverlay::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QColor scrim = tk.canvas;
    scrim.setAlpha(dark ? 156 : 176);
    p.fillRect(rect(), scrim);

    const int margin = 16;
    const int gap = 14;
    const int h = height() - margin * 2;
    if (h <= 40) return;

    const auto drawZone = [&](const QRect& box, const QString& title, const QString& sub, bool active) {
        QColor fill = active ? tk.accentSoft : tk.surface;
        fill.setAlpha(active ? (dark ? 195 : 225) : (dark ? 150 : 185));
        QColor border = active ? tk.accent : tk.borderStrong;
        p.setBrush(fill);
        QPen pen(border, active ? 2.5 : 1.5, Qt::DashLine);
        p.setPen(pen);
        p.drawRoundedRect(box, 12.0, 12.0);

        QFont titleFont = font();
        titleFont.setPointSize(13);
        titleFont.setWeight(QFont::DemiBold);
        p.setFont(titleFont);
        p.setPen(active ? tk.accent : tk.textPrimary);
        p.drawText(box.adjusted(12, 0, -12, -26), Qt::AlignCenter, title);

        QFont subFont = font();
        subFont.setPointSize(9);
        p.setFont(subFont);
        p.setPen(tk.textSecondary);
        p.drawText(box.adjusted(12, 26, -12, 0), Qt::AlignCenter, sub);
    };

    if (zoneCount_ == 3) {
        const int colW = (width() - margin * 2 - gap * 2) / 3;
        if (colW <= 40) return;
        const QRect leftBox(margin, margin, colW, h);
        const QRect baseBox(margin + colW + gap, margin, colW, h);
        const QRect rightBox(margin + (colW + gap) * 2, margin, colW, h);
        const QString sub = urlCount_ >= 3
            ? QString::fromUtf8("松开即可自动载入三方合并（左 / 基准 / 右）")
            : (urlCount_ == 2 ? QString::fromUtf8("松开即可自动载入左右两侧")
                              : QString::fromUtf8("松开以载入到此槽位"));
        drawZone(leftBox, QString::fromUtf8("左侧 A"), sub, activeSide_ == 0 || activeSide_ == 1);
        drawZone(baseBox, QString::fromUtf8("基准 Base"), sub, activeSide_ == 0 || activeSide_ == 3);
        drawZone(rightBox, QString::fromUtf8("右侧 B"), sub, activeSide_ == 0 || activeSide_ == 2);
        return;
    }

    const int halfW = (width() - margin * 2 - gap) / 2;
    if (halfW <= 40) return;
    const QRect leftBox(margin, margin, halfW, h);
    const QRect rightBox(margin + halfW + gap, margin, halfW, h);
    const bool leftActive = (activeSide_ == 0 || activeSide_ == 1);
    const bool rightActive = (activeSide_ == 0 || activeSide_ == 2);
    const QString sub = urlCount_ >= 2
        ? QString::fromUtf8("松开即可自动载入左右两侧并开始比较")
        : QString::fromUtf8("松开以载入到此侧");
    drawZone(leftBox, QString::fromUtf8("左侧 A"), sub, leftActive);
    drawZone(rightBox, QString::fromUtf8("右侧 B"), sub, rightActive);
}
