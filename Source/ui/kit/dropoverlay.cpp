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

void DropOverlay::showForPosition(const QPoint& localPos, int urlCount)
{
    if (parentWidget()) {
        setGeometry(parentWidget()->rect());
    }
    urlCount_ = qMax(1, urlCount);
    if (urlCount_ >= 2) {
        activeSide_ = 0;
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
    QColor scrim = dark ? QColor(12, 15, 22, 148) : QColor(248, 250, 252, 168);
    p.fillRect(rect(), scrim);

    const int margin = 16;
    const int gap = 14;
    const int halfW = (width() - margin * 2 - gap) / 2;
    const int h = height() - margin * 2;
    if (halfW <= 40 || h <= 40) return;

    const QRect leftBox(margin, margin, halfW, h);
    const QRect rightBox(margin + halfW + gap, margin, halfW, h);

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

    const bool leftActive = (activeSide_ == 0 || activeSide_ == 1);
    const bool rightActive = (activeSide_ == 0 || activeSide_ == 2);
    const QString sub = urlCount_ >= 2
        ? QString::fromUtf8("松开即可自动载入左右两侧并开始比较")
        : QString::fromUtf8("松开以载入到此侧");
    drawZone(leftBox, QString::fromUtf8("左侧 A"), sub, leftActive);
    drawZone(rightBox, QString::fromUtf8("右侧 B"), sub, rightActive);
}
