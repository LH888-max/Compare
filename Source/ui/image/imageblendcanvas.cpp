#include "imageblendcanvas.h"

#include "apptheme_tokens.h"
#include "i18n.h"

#include <QBrush>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QPixmapCache>
#include <QWheelEvent>

#include <cmath>

namespace {


QBrush cachedCheckerBrush(bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QString key = QStringLiteral("bfc_img_checker_%1_%2_%3")
        .arg(dark ? 1 : 0)
        .arg(static_cast<qulonglong>(tk.surface.rgba()), 0, 16)
        .arg(static_cast<qulonglong>(tk.sunken.rgba()), 0, 16);
    QPixmap tile;
    if (!QPixmapCache::find(key, &tile)) {
        tile = QPixmap(16, 16);
        tile.fill(tk.surface);
        QPainter tp(&tile);
        tp.fillRect(0, 8, 8, 8, tk.sunken);
        tp.fillRect(8, 0, 8, 8, tk.sunken);
        QPixmapCache::insert(key, tile);
    }
    return QBrush(tile);
}

QImage toFastPremultiplied(const QImage& img)
{
    if (img.isNull() || img.format() == QImage::Format_ARGB32_Premultiplied) {
        return img;
    }
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// Viewport-clipped drawImage: maps only the visible intersection back to source pixels
// so 800% zoom on a 4K image rasterizes only visible pixels (< 2ms/frame).
void drawClippedImage(QPainter& painter,
                      const QRect& destRect,
                      const QImage& img,
                      const QRect& clipBounds)
{
    if (img.isNull() || destRect.isEmpty()) return;
    const QRect visibleDest = destRect.intersected(clipBounds);
    if (visibleDest.isEmpty()) return;
    const double sx = static_cast<double>(img.width()) / static_cast<double>(destRect.width());
    const double sy = static_cast<double>(img.height()) / static_cast<double>(destRect.height());
    const QRectF srcRect(
        (visibleDest.left() - destRect.left()) * sx,
        (visibleDest.top() - destRect.top()) * sy,
        visibleDest.width() * sx,
        visibleDest.height() * sy);
    painter.drawImage(QRectF(visibleDest), img, srcRect);
}

} // namespace

namespace imageui {

void drawCheckerboard(QPainter* painter, const QRect& rect, bool dark)
{
    if (!painter || rect.isEmpty()) return;
    painter->save();
    painter->setBrushOrigin(rect.topLeft());
    painter->fillRect(rect, cachedCheckerBrush(dark));
    painter->restore();
}

QImage compositeOnCheckerboard(const QImage& image, bool dark)
{
    if (image.isNull() || !image.hasAlphaChannel()) return image;
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    drawCheckerboard(&p, out.rect(), dark);
    p.drawImage(0, 0, image);
    return out;
}

} // namespace imageui

ImageLoupeOverlay::ImageLoupeOverlay(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("imageLoupeOverlay"));
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFixedSize(196, 152);
    setVisible(false);
}

void ImageLoupeOverlay::updateLoupe(const QImage& left,
                                    const QImage& right,
                                    const QPoint& pixelA,
                                    const QPoint& pixelB,
                                    const QString& caption,
                                    const QPoint& cursorInParent)
{
    left_ = left;
    right_ = right;
    pixelA_ = pixelA;
    pixelB_ = pixelB;
    caption_ = caption;
    if (QWidget* p = parentWidget()) {
        int x = cursorInParent.x() + 18;
        int y = cursorInParent.y() + 18;
        if (x + width() > p->width() - 8) x = cursorInParent.x() - width() - 18;
        if (y + height() > p->height() - 8) y = cursorInParent.y() - height() - 18;
        move(qBound(8, x, qMax(8, p->width() - width() - 8)),
             qBound(8, y, qMax(8, p->height() - height() - 8)));
    }
    if (!isVisible()) show();
    raise();
    update();
}

void ImageLoupeOverlay::hideLoupe()
{
    if (isVisible()) hide();
}

void ImageLoupeOverlay::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);

    const QRectF card(0.5, 0.5, width() - 1.0, height() - 1.0);
    painter.setBrush(tk.elevated);
    painter.setPen(QPen(tk.borderStrong, 1.0));
    painter.drawRoundedRect(card, 10.0, 10.0);

    const QRect gridRect(8, 8, width() - 16, height() - 34);
    const int halfW = gridRect.width() / 2;
    const QRect leftBox(gridRect.left(), gridRect.top(), halfW, gridRect.height());
    const QRect rightBox(gridRect.left() + halfW, gridRect.top(), gridRect.width() - halfW, gridRect.height());

    imageui::drawCheckerboard(&painter, gridRect, dark);
    constexpr int kZoom = 8;
    const auto drawPatch = [&](const QRect& box, const QImage& img, const QPoint& centerPx, const QString& tag) {
        painter.save();
        painter.setClipRect(box);
        if (!img.isNull() && centerPx.x() >= 0 && centerPx.y() >= 0) {
            const int cols = qMax(3, box.width() / kZoom + 2);
            const int rows = qMax(3, box.height() / kZoom + 2);
            const int halfC = cols / 2;
            const int halfR = rows / 2;
            const int cx = box.center().x() - kZoom / 2;
            const int cy = box.center().y() - kZoom / 2;
            const QRect srcRect = QRect(centerPx.x() - halfC, centerPx.y() - halfR, cols, rows)
                                      .intersected(img.rect());
            if (!srcRect.isEmpty()) {
                const QRect dstRect(cx + (srcRect.left() - centerPx.x()) * kZoom,
                                    cy + (srcRect.top() - centerPx.y()) * kZoom,
                                    srcRect.width() * kZoom,
                                    srcRect.height() * kZoom);
                painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
                painter.drawImage(dstRect, img, srcRect);
            }
            // Center pixel reticle
            painter.setRenderHint(QPainter::Antialiasing, false);
            painter.setPen(QPen(Qt::white, 1.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(QRect(cx - 1, cy - 1, kZoom + 1, kZoom + 1));
            painter.setPen(QPen(apptheme::accentColor(dark), 1.0));
            painter.drawRect(QRect(cx, cy, kZoom - 1, kZoom - 1));
        }
        painter.setRenderHint(QPainter::Antialiasing, true);
        QColor badgeBg = apptheme::tokens(true).canvas;
        badgeBg.setAlpha(185);
        painter.setPen(Qt::NoPen);
        painter.setBrush(badgeBg);
        painter.drawRoundedRect(QRect(box.left() + 4, box.top() + 4, 18, 16), 4, 4);
        painter.setPen(Qt::white);
        painter.setFont(apptheme::monoFont(8));
        painter.drawText(QRect(box.left() + 4, box.top() + 4, 18, 16), Qt::AlignCenter, tag);
        painter.restore();
    };
    drawPatch(leftBox, left_, pixelA_, QStringLiteral("A"));
    drawPatch(rightBox, right_, pixelB_, QStringLiteral("B"));

    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(tk.borderStrong, 1.0));
    painter.drawLine(leftBox.right(), gridRect.top(), leftBox.right(), gridRect.bottom());
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(gridRect.adjusted(0, 0, -1, -1));

    painter.setPen(tk.textPrimary);
    painter.setFont(apptheme::monoFont(8));
    painter.drawText(QRect(8, gridRect.bottom() + 3, width() - 16, 20),
                     Qt::AlignVCenter | Qt::AlignHCenter,
                     caption_);
}

ImageBlendCanvas::ImageBlendCanvas(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("imageInteractiveCanvas"));
    setMinimumSize(240, 180);
    setMouseTracking(true);
}

void ImageBlendCanvas::setImages(const QImage& left, const QImage& right)
{
    left_ = toFastPremultiplied(left);
    right_ = toFastPremultiplied(right);
    update();
}

void ImageBlendCanvas::setZoom(bool fit, int percent)
{
    fitToWindow_ = fit;
    zoomPercent_ = qBound(25, percent, 800);
    if (fitToWindow_) panOffset_ = QPoint(0, 0);
    update();
}

void ImageBlendCanvas::setRightOffset(const QPoint& offset)
{
    if (rightOffset_ == offset) return;
    rightOffset_ = offset;
    update();
}

void ImageBlendCanvas::setZoomStepHandler(const std::function<void(int)>& handler)
{
    zoomStep_ = handler;
}

void ImageBlendCanvas::setMode(int mode)
{
    mode_ = qBound(static_cast<int>(SplitMode), mode, static_cast<int>(FlickerMode));
    setCursor(mode_ == SplitMode ? Qt::SplitHCursor : Qt::ArrowCursor);
    update();
}

void ImageBlendCanvas::setRatio(int percent)
{
    const int clamped = qBound(0, percent, 100);
    if (ratio_ == clamped) return;
    ratio_ = clamped;
    update();
}

void ImageBlendCanvas::setFlickerShowRight(bool showRight)
{
    if (flickerShowRight_ == showRight) return;
    flickerShowRight_ = showRight;
    if (mode_ == FlickerMode) update();
}

void ImageBlendCanvas::setRatioChangedHandler(const std::function<void(int)>& handler)
{
    ratioChanged_ = handler;
}

void ImageBlendCanvas::setHoverHandler(const std::function<void(const QPoint&, const QSize&)>& handler)
{
    hoverChanged_ = handler;
}

void ImageBlendCanvas::setLeaveHandler(const std::function<void()>& handler)
{
    hoverLeft_ = handler;
}

void ImageBlendCanvas::setContextMenuHandler(
    const std::function<void(const QPoint&, const QPoint&, const QSize&)>& handler)
{
    contextMenuRequested_ = handler;
}

void ImageBlendCanvas::setViewportChangedHandler(const std::function<void()>& handler)
{
    viewportChanged_ = handler;
}

void ImageBlendCanvas::setMeasureMode(bool enabled)
{
    measureMode_ = enabled;
    selecting_ = false;
    setCursor(measureMode_ ? Qt::CrossCursor : (mode_ == SplitMode ? Qt::SplitHCursor : Qt::ArrowCursor));
    update();
}

void ImageBlendCanvas::setSelectionRect(const QRect& pixelRect)
{
    if (selectionPixelRect_ == pixelRect) return;
    selectionPixelRect_ = pixelRect;
    update();
}

void ImageBlendCanvas::clearSelectionRect()
{
    if (selectionPixelRect_.isNull()) return;
    selectionPixelRect_ = QRect();
    update();
}

void ImageBlendCanvas::setSelectionChangedHandler(const std::function<void(const QRect&)>& handler)
{
    selectionChanged_ = handler;
}

QRectF ImageBlendCanvas::normalizedViewport() const
{
    if (canvasRect_.isEmpty() || width() <= 0 || height() <= 0) {
        return QRectF(0.0, 0.0, 1.0, 1.0);
    }
    const QRect vis = canvasRect_.intersected(rect());
    if (vis.isEmpty()) return QRectF(0.0, 0.0, 1.0, 1.0);
    const double x = static_cast<double>(vis.left() - canvasRect_.left()) / canvasRect_.width();
    const double y = static_cast<double>(vis.top() - canvasRect_.top()) / canvasRect_.height();
    const double w = static_cast<double>(vis.width()) / canvasRect_.width();
    const double h = static_cast<double>(vis.height()) / canvasRect_.height();
    return QRectF(qBound(0.0, x, 1.0), qBound(0.0, y, 1.0), qBound(0.0, w, 1.0), qBound(0.0, h, 1.0));
}

void ImageBlendCanvas::centerOnNormalized(double normX, double normY)
{
    if (fitToWindow_ || canvasRect_.isEmpty()) return;
    const int baseOriginX = canvasRect_.left() - panOffset_.x();
    const int baseOriginY = canvasRect_.top() - panOffset_.y();
    const int targetCanvasX = baseOriginX + qRound(qBound(0.0, normX, 1.0) * canvasRect_.width());
    const int targetCanvasY = baseOriginY + qRound(qBound(0.0, normY, 1.0) * canvasRect_.height());
    panOffset_ = QPoint(width() / 2 - targetCanvasX, height() / 2 - targetCanvasY);
    update();
    if (viewportChanged_) viewportChanged_();
}

void ImageBlendCanvas::contextMenuEvent(QContextMenuEvent* event)
{
    QPoint pixel(-1, -1);
    QSize baseSize;
    if (contextMenuRequested_) {
        mapPosToPixel(event->pos(), &pixel, &baseSize);
        contextMenuRequested_(event->globalPos(), pixel, baseSize);
        event->accept();
        return;
    }
    QWidget::contextMenuEvent(event);
}

void ImageBlendCanvas::wheelEvent(QWheelEvent* event)
{
    if (event->modifiers().testFlag(Qt::ControlModifier) && zoomStep_) {
        const int dy = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->pixelDelta().y();
        if (dy != 0) {
            zoomStep_(dy > 0 ? 1 : -1);
            event->accept();
            return;
        }
    }
    if (!fitToWindow_) {
        const QPoint pd = event->pixelDelta();
        if (!pd.isNull()) {
            panOffset_ += pd;
            update();
            event->accept();
            return;
        }
        const QPoint ad = event->angleDelta();
        if (!ad.isNull()) {
            panOffset_ += QPoint(ad.x() / 3, ad.y() / 3);
            update();
            event->accept();
            return;
        }
    }
    QWidget::wheelEvent(event);
}

void ImageBlendCanvas::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (measureMode_ || event->modifiers().testFlag(Qt::ShiftModifier)) {
            QPoint pixel;
            QSize baseSize;
            if (mapPosToPixel(event->position().toPoint(), &pixel, &baseSize)) {
                selecting_ = true;
                selectStartPixel_ = pixel;
                selectionPixelRect_ = QRect(pixel, QSize(1, 1));
                update();
                if (selectionChanged_) selectionChanged_(selectionPixelRect_);
                event->accept();
                return;
            }
        }
        const QRect splitRef = canvasRect_.isValid() ? canvasRect_ : targetRect_;
        if (mode_ == SplitMode && splitRef.width() > 0) {
            const int splitX = splitRef.left() + splitRef.width() * ratio_ / 100;
            if (qAbs(qRound(event->position().x()) - splitX) <= 18) {
                dragging_ = true;
                updateSplitFromX(qRound(event->position().x()));
                event->accept();
                return;
            }
        }
        if (!fitToWindow_) {
            panning_ = true;
            panStart_ = event->position().toPoint();
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        if (mode_ == SplitMode) {
            dragging_ = true;
            updateSplitFromX(qRound(event->position().x()));
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void ImageBlendCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (selecting_) {
        QPoint pixel;
        QSize baseSize;
        if (mapPosToPixel(event->position().toPoint(), &pixel, &baseSize)) {
            selectionPixelRect_ = QRect(selectStartPixel_, pixel).normalized();
            if (selectionPixelRect_.width() == 0) selectionPixelRect_.setWidth(1);
            if (selectionPixelRect_.height() == 0) selectionPixelRect_.setHeight(1);
            update();
            if (selectionChanged_) selectionChanged_(selectionPixelRect_);
        }
        event->accept();
        return;
    }
    if (panning_) {
        const QPoint cur = event->position().toPoint();
        panOffset_ += (cur - panStart_);
        panStart_ = cur;
        update();
        if (viewportChanged_) viewportChanged_();
        event->accept();
        return;
    }
    if (mode_ == SplitMode && dragging_) {
        updateSplitFromX(qRound(event->position().x()));
        event->accept();
        return;
    }
    emitHoverAt(event->position().toPoint());
    QWidget::mouseMoveEvent(event);
}

void ImageBlendCanvas::leaveEvent(QEvent* event)
{
    if (hoverLeft_) hoverLeft_();
    QWidget::leaveEvent(event);
}

void ImageBlendCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (selecting_ && event->button() == Qt::LeftButton) {
        selecting_ = false;
        if (selectionChanged_ && selectionPixelRect_.isValid()) {
            selectionChanged_(selectionPixelRect_);
        }
        event->accept();
        return;
    }
    if (panning_ && event->button() == Qt::LeftButton) {
        panning_ = false;
        setCursor(mode_ == SplitMode ? Qt::SplitHCursor : Qt::ArrowCursor);
        event->accept();
        return;
    }
    if (dragging_ && event->button() == Qt::LeftButton) {
        dragging_ = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void ImageBlendCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    painter.fillRect(rect(), tk.sunken);

    if (left_.isNull() && right_.isNull()) {
        painter.setPen(tk.textMuted);
        painter.drawText(rect(), Qt::AlignCenter, i18n::tr("比较后可在此使用卷帘滑块、洋葱皮叠加或自动闪烁对比"));
        return;
    }

    const QSize baseSize = (fullLeftSize_.isValid() && !fullLeftSize_.isEmpty())
        ? fullLeftSize_
        : (!left_.isNull() ? left_.size()
                           : ((fullRightSize_.isValid() && !fullRightSize_.isEmpty())
                                  ? fullRightSize_ : right_.size()));
    const QSize rightFull = (fullRightSize_.isValid() && !fullRightSize_.isEmpty())
        ? fullRightSize_ : right_.size();
    const QSize avail = size() - QSize(24, 24);
    if (avail.width() <= 0 || avail.height() <= 0 || baseSize.isEmpty()) return;
    const bool hasBoth = !left_.isNull() && !right_.isNull();
    const QPoint effOff = hasBoth ? rightOffset_ : QPoint(0, 0);
    const int minX = hasBoth ? qMin(0, effOff.x()) : 0;
    const int minY = hasBoth ? qMin(0, effOff.y()) : 0;
    const int maxX = qMax(!left_.isNull() ? baseSize.width() : 0,
                          !right_.isNull() ? (effOff.x() + rightFull.width()) : 0);
    const int maxY = qMax(!left_.isNull() ? baseSize.height() : 0,
                          !right_.isNull() ? (effOff.y() + rightFull.height()) : 0);
    const QSize unionFull(qMax(1, maxX - minX), qMax(1, maxY - minY));
    const double scale = fitToWindow_
        ? qMin(static_cast<double>(avail.width()) / unionFull.width(),
               static_cast<double>(avail.height()) / unionFull.height())
        : (static_cast<double>(zoomPercent_) / 100.0);
    const QSize unionScaled(qMax(1, qRound(unionFull.width() * scale)),
                            qMax(1, qRound(unionFull.height() * scale)));
    const QPoint unionOrigin((width() - unionScaled.width()) / 2 + panOffset_.x(),
                             12 + panOffset_.y());
    targetRect_ = QRect(
        unionOrigin.x() + qRound((-minX) * scale),
        unionOrigin.y() + qRound((-minY) * scale),
        qMax(1, qRound(baseSize.width() * scale)),
        qMax(1, qRound(baseSize.height() * scale)));
    const QRect rightRect(
        unionOrigin.x() + qRound((effOff.x() - minX) * scale),
        unionOrigin.y() + qRound((effOff.y() - minY) * scale),
        !rightFull.isEmpty() ? qMax(1, qRound(rightFull.width() * scale)) : targetRect_.width(),
        !rightFull.isEmpty() ? qMax(1, qRound(rightFull.height() * scale)) : targetRect_.height());
    canvasRect_ = (!left_.isNull() && !right_.isNull())
        ? targetRect_.united(rightRect)
        : (!left_.isNull() ? targetRect_ : rightRect);

    const QRect visibleCanvas = canvasRect_.intersected(rect());
    imageui::drawCheckerboard(&painter, visibleCanvas, dark);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, fitToWindow_ || zoomPercent_ < 400);

    const auto drawBadge = [&](const QRect& r, const QString& label) {
        QColor scrim = apptheme::tokens(true).canvas;
        scrim.setAlpha(192);
        painter.setPen(Qt::NoPen);
        painter.setBrush(scrim);
        painter.drawRoundedRect(r, 4, 4);
        painter.setPen(Qt::white);
        painter.drawText(r, Qt::AlignCenter, label);
    };

    if (mode_ == SplitMode) {
        const int splitX = canvasRect_.left() + canvasRect_.width() * ratio_ / 100;
        if (!left_.isNull()) {
            const QRect leftClip = QRect(canvasRect_.left(), canvasRect_.top(),
                                         qMax(0, splitX - canvasRect_.left()), canvasRect_.height())
                                       .intersected(rect());
            if (!leftClip.isEmpty()) {
                drawClippedImage(painter, targetRect_, left_, leftClip);
            }
        }
        if (!right_.isNull()) {
            const QRect rightClip = QRect(splitX, canvasRect_.top(),
                                          qMax(0, canvasRect_.right() - splitX + 1), canvasRect_.height())
                                        .intersected(rect());
            if (!rightClip.isEmpty()) {
                drawClippedImage(painter, rightRect, right_, rightClip);
            }
        }
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QColor accent = apptheme::accentColor(dark);
        painter.setPen(QPen(Qt::white, 3.0));
        painter.drawLine(splitX, canvasRect_.top(), splitX, canvasRect_.bottom());
        painter.setPen(QPen(accent, 1.5));
        painter.drawLine(splitX, canvasRect_.top(), splitX, canvasRect_.bottom());

        const QPoint center(splitX, canvasRect_.center().y());
        painter.setPen(QPen(accent, 1.5));
        painter.setBrush(tk.elevated);
        painter.drawEllipse(center, 11, 11);
        painter.setPen(accent);
        painter.drawText(QRect(center.x() - 10, center.y() - 9, 20, 18),
                         Qt::AlignCenter, QString::fromUtf8("↔"));

        drawBadge(QRect(canvasRect_.left() + 8, canvasRect_.top() + 8, 26, 18),
                  QStringLiteral("A"));
        drawBadge(QRect(canvasRect_.right() - 34, canvasRect_.top() + 8, 26, 18),
                  QStringLiteral("B"));
    } else if (mode_ == FlickerMode) {
        if (!flickerShowRight_) {
            if (!left_.isNull()) drawClippedImage(painter, targetRect_, left_, rect());
            drawBadge(QRect(canvasRect_.left() + 8, canvasRect_.top() + 8, 66, 20),
                      i18n::tr("A · 闪烁"));
        } else {
            if (!right_.isNull()) drawClippedImage(painter, rightRect, right_, rect());
            drawBadge(QRect(canvasRect_.left() + 8, canvasRect_.top() + 8, 66, 20),
                      i18n::tr("B · 闪烁"));
        }
    } else {
        if (!left_.isNull()) {
            drawClippedImage(painter, targetRect_, left_, rect());
        }
        if (!right_.isNull()) {
            painter.save();
            painter.setOpacity(static_cast<qreal>(ratio_) / 100.0);
            drawClippedImage(painter, rightRect, right_, rect());
            painter.restore();
        }
    }
    painter.setPen(tk.border);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(canvasRect_);

    if (!selectionPixelRect_.isEmpty() && targetRect_.width() > 0 && targetRect_.height() > 0 && !baseSize.isEmpty()) {
        const double sx = static_cast<double>(targetRect_.width()) / static_cast<double>(baseSize.width());
        const double sy = static_cast<double>(targetRect_.height()) / static_cast<double>(baseSize.height());
        const QRectF selBox(
            targetRect_.left() + selectionPixelRect_.left() * sx,
            targetRect_.top() + selectionPixelRect_.top() * sy,
            qMax(2.0, selectionPixelRect_.width() * sx),
            qMax(2.0, selectionPixelRect_.height() * sy));
        const QColor accent = apptheme::accentColor(dark);
        QColor fill = accent;
        fill.setAlpha(dark ? 42 : 30);
        painter.fillRect(selBox, fill);
        QPen dashPen(accent, 1.5, Qt::DashLine);
        painter.setPen(dashPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(selBox);
        const QString dimText = QStringLiteral("%1×%2").arg(selectionPixelRect_.width()).arg(selectionPixelRect_.height());
        const QFontMetrics fm(apptheme::monoFont(8));
        const QRect badgeRect(qRound(selBox.left()), qMax(4, qRound(selBox.top()) - 20),
                              fm.horizontalAdvance(dimText) + 12, 18);
        painter.setFont(apptheme::monoFont(8));
        drawBadge(badgeRect, dimText);
    }
}

void ImageBlendCanvas::updateSplitFromX(int x)
{
    const QRect splitRef = canvasRect_.isValid() ? canvasRect_ : targetRect_;
    if (splitRef.width() <= 0) return;
    const int pct = qBound(0, (x - splitRef.left()) * 100 / splitRef.width(), 100);
    if (pct == ratio_) return;
    ratio_ = pct;
    if (ratioChanged_) ratioChanged_(ratio_);
    update();
}

bool ImageBlendCanvas::mapPosToPixel(const QPoint& pos, QPoint* pixelOut, QSize* baseSizeOut) const
{
    if (targetRect_.width() <= 0 || targetRect_.height() <= 0) {
        return false;
    }
    const QRect hitRect = canvasRect_.isValid() ? canvasRect_ : targetRect_;
    if (!hitRect.contains(pos)) {
        return false;
    }
    const QSize baseSize = (fullLeftSize_.isValid() && !fullLeftSize_.isEmpty())
        ? fullLeftSize_
        : (!left_.isNull() ? left_.size()
                           : ((fullRightSize_.isValid() && !fullRightSize_.isEmpty()) ? fullRightSize_ : right_.size()));
    if (baseSize.isEmpty()) return false;
    const int tx = static_cast<int>(std::floor(
        static_cast<double>(pos.x() - targetRect_.left()) * baseSize.width() / targetRect_.width()));
    const int ty = static_cast<int>(std::floor(
        static_cast<double>(pos.y() - targetRect_.top()) * baseSize.height() / targetRect_.height()));
    if (pixelOut) *pixelOut = QPoint(tx, ty);
    if (baseSizeOut) *baseSizeOut = baseSize;
    return true;
}

void ImageBlendCanvas::setFullSizes(const QSize& fullLeft, const QSize& fullRight)
{
    fullLeftSize_ = fullLeft;
    fullRightSize_ = fullRight;
}

void ImageBlendCanvas::emitHoverAt(const QPoint& pos)
{
    if (!hoverChanged_) return;
    QPoint pixel;
    QSize baseSize;
    if (!mapPosToPixel(pos, &pixel, &baseSize)) {
        if (hoverLeft_) hoverLeft_();
        return;
    }
    hoverChanged_(pixel, baseSize);
}
