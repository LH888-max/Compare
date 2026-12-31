#include "imagenavigatoroverlay.h"

#include "apptheme_tokens.h"
#include "i18n.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

namespace {

constexpr int kNavigatorWidth = 176;
constexpr int kNavigatorHeight = 124;
constexpr int kNavigatorPadding = 8;
constexpr int kNavigatorMargin = 14;

} // namespace

ImageNavigatorOverlay::ImageNavigatorOverlay(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("imageZoomNavigator"));
    setFixedSize(kNavigatorWidth, kNavigatorHeight);
    setCursor(Qt::PointingHandCursor);
    setProperty("bfcThemeAware", true);
    setAttribute(Qt::WA_StyledBackground, false);
    setToolTip(i18n::tr("导航缩略图：点击或拖动快速平移放大视口"));
    hide();
}

void ImageNavigatorOverlay::setThumbnailSource(const QImage& image,
                                               const QSize& fullCanvasSize,
                                               const QVector<QRect>& regions)
{
    if (image.isNull()) {
        clear();
        return;
    }
    const QSize maxThumb(kNavigatorWidth * 2, kNavigatorHeight * 2);
    thumbImage_ = (image.width() > maxThumb.width() || image.height() > maxThumb.height())
        ? image.scaled(maxThumb, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        : image;
    fullCanvasSize_ = fullCanvasSize.isValid() && !fullCanvasSize.isEmpty() ? fullCanvasSize : image.size();
    regions_ = regions;
    laneCache_.invalidate();
    update();
}

void ImageNavigatorOverlay::clear()
{
    thumbImage_ = QImage();
    fullCanvasSize_ = QSize();
    regions_.clear();
    normalizedViewport_ = QRectF(0.0, 0.0, 1.0, 1.0);
    laneCache_.clear();
    hide();
}

void ImageNavigatorOverlay::setViewportRect(const QRectF& normalizedRect)
{
    const qreal x = qBound(0.0, normalizedRect.x(), 1.0);
    const qreal y = qBound(0.0, normalizedRect.y(), 1.0);
    const qreal w = qBound(0.0, normalizedRect.width(), 1.0 - x);
    const qreal h = qBound(0.0, normalizedRect.height(), 1.0 - y);
    const QRectF clamped(x, y, w, h);
    if (clamped == normalizedViewport_) return;
    normalizedViewport_ = clamped;
    if (isVisible()) update();
}

void ImageNavigatorOverlay::repositionInParent()
{
    QWidget* p = parentWidget();
    if (!p) return;
    const int x = qMax(kNavigatorMargin, p->width() - width() - kNavigatorMargin);
    const int y = qMax(kNavigatorMargin, p->height() - height() - kNavigatorMargin);
    move(x, y);
    if (isVisible()) raise();
}

QRectF ImageNavigatorOverlay::thumbnailDrawRect() const
{
    const QRectF avail(kNavigatorPadding, kNavigatorPadding,
                       width() - kNavigatorPadding * 2,
                       height() - kNavigatorPadding * 2);
    if (thumbImage_.isNull() || thumbImage_.width() <= 0 || thumbImage_.height() <= 0) {
        return avail;
    }
    QSizeF scaled(thumbImage_.size());
    scaled.scale(avail.size(), Qt::KeepAspectRatio);
    const qreal left = avail.left() + (avail.width() - scaled.width()) * 0.5;
    const qreal top = avail.top() + (avail.height() - scaled.height()) * 0.5;
    return QRectF(left, top, scaled.width(), scaled.height());
}

void ImageNavigatorOverlay::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (thumbImage_.isNull()) return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QRectF thumbRect = thumbnailDrawRect();

    const QPixmap& cachedCard = laneCache_.ensure(
        size(), devicePixelRatioF(), dark,
        [&](QPainter& p) {
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            QColor bg = tk.surface;
            bg.setAlpha(dark ? 235 : 240);
            p.setPen(QPen(tk.borderStrong, 1.0));
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8.0, 8.0);

            p.fillRect(thumbRect, tk.sunken);
            p.drawImage(thumbRect, thumbImage_);

            if (!regions_.isEmpty() && fullCanvasSize_.width() > 0 && fullCanvasSize_.height() > 0) {
                QColor diffMark = tk.danger;
                diffMark.setAlpha(dark ? 185 : 165);
                p.setPen(Qt::NoPen);
                p.setBrush(diffMark);
                const int lim = qMin(regions_.size(), 120);
                for (int i = 0; i < lim; ++i) {
                    const QRect& r = regions_.at(i);
                    const QRectF mr(
                        thumbRect.left() + (static_cast<qreal>(r.x()) / fullCanvasSize_.width()) * thumbRect.width(),
                        thumbRect.top() + (static_cast<qreal>(r.y()) / fullCanvasSize_.height()) * thumbRect.height(),
                        qMax(2.0, (static_cast<qreal>(r.width()) / fullCanvasSize_.width()) * thumbRect.width()),
                        qMax(2.0, (static_cast<qreal>(r.height()) / fullCanvasSize_.height()) * thumbRect.height()));
                    p.drawRect(mr.intersected(thumbRect));
                }
            }
            p.setPen(QPen(tk.border, 1.0));
            p.setBrush(Qt::NoBrush);
            p.drawRect(thumbRect);
        });
    painter.drawPixmap(0, 0, cachedCard);

    const QRectF vp(
        thumbRect.left() + normalizedViewport_.x() * thumbRect.width(),
        thumbRect.top() + normalizedViewport_.y() * thumbRect.height(),
        qMax(6.0, normalizedViewport_.width() * thumbRect.width()),
        qMax(6.0, normalizedViewport_.height() * thumbRect.height()));
    const QRectF clampedVp = vp.intersected(thumbRect);
    if (!clampedVp.isEmpty()) {
        QPainterPath scrim;
        scrim.addRect(thumbRect);
        QPainterPath hole;
        hole.addRect(clampedVp);
        QColor maskCol = dark ? QColor(0, 0, 0, 105) : QColor(15, 23, 42, 68);
        painter.fillPath(scrim.subtracted(hole), maskCol);

        QColor vpFill = tk.accentSoft;
        vpFill.setAlpha(dark ? 45 : 36);
        painter.fillRect(clampedVp, vpFill);
        painter.setPen(QPen(tk.accent, 1.8));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(clampedVp.adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

void ImageNavigatorOverlay::emitNavigateForPos(const QPointF& localPos)
{
    const QRectF tr = thumbnailDrawRect();
    if (tr.width() <= 0.0 || tr.height() <= 0.0) return;
    const double nx = qBound(0.0, (localPos.x() - tr.left()) / tr.width(), 1.0);
    const double ny = qBound(0.0, (localPos.y() - tr.top()) / tr.height(), 1.0);
    emit navigateRequested(nx, ny);
}

void ImageNavigatorOverlay::mousePressEvent(QMouseEvent* event)
{
    if (event && event->button() == Qt::LeftButton) {
        dragging_ = true;
        emitNavigateForPos(event->position());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ImageNavigatorOverlay::mouseMoveEvent(QMouseEvent* event)
{
    if (dragging_ && event && (event->buttons() & Qt::LeftButton)) {
        emitNavigateForPos(event->position());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void ImageNavigatorOverlay::mouseReleaseEvent(QMouseEvent* event)
{
    if (dragging_ && event && event->button() == Qt::LeftButton) {
        dragging_ = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}
