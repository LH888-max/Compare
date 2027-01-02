#include "imageviewportcontroller.h"
#include "apptheme_tokens.h"
#include "colorswatchwidget.h"
#include "imageblendcanvas.h"
#include "imagecolordiff.h"
#include "imageflickercontroller.h"
#include "imagenavigatoroverlay.h"
#include "imageregioncontroller.h"
#include "imageworkbenchlayout.h"
#include "toastwidget.h"
#include "i18n.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTransform>
#include <QWheelEvent>

#include <cmath>


ImageViewportController::ImageViewportController(QObject* parent) : QObject(parent) {}

void ImageViewportController::setImages(const QImage& left, const QImage& right, const QImage& diff,
                                        const QSize& fullA, const QSize& fullB, const QSize& fullCanvas,
                                        const QPoint& canvasOrigin, const QVector<QRect>& regions,
                                        int blockW, int blockH)
{
    leftPreviewImage_ = left;
    rightPreviewImage_ = right;
    differencePreviewImage_ = diff;
    fullSizeA_ = fullA;
    fullSizeB_ = fullB;
    fullCanvasSize_ = fullCanvas;
    canvasOrigin_ = canvasOrigin;
    differenceRegions_ = regions;
    currentRegionIndex_ = regions.isEmpty() ? -1 : 0;
    blockWidth_ = blockW;
    blockHeight_ = blockH;
    measuredRegion_ = QRect();
    if (w_.blendCanvas) w_.blendCanvas->clearSelectionRect();
    if (w_.loupe) w_.loupe->hideLoupe();
    invalidatePaneCaches();
}

void ImageViewportController::clearImages()
{
    if (w_.leftImageLabel) w_.leftImageLabel->clear();
    if (w_.rightImageLabel) w_.rightImageLabel->clear();
    if (w_.diffImageLabel) w_.diffImageLabel->clear();
    leftPreviewImage_ = QImage();
    rightPreviewImage_ = QImage();
    differencePreviewImage_ = QImage();
    differenceRegions_.clear();
    measuredRegion_ = QRect();
    if (w_.blendCanvas) w_.blendCanvas->clearSelectionRect();
    if (w_.loupe) w_.loupe->hideLoupe();
    currentRegionIndex_ = -1;
    blockWidth_ = 0;
    blockHeight_ = 0;
    invalidatePaneCaches();
    if (w_.navigator) w_.navigator->clear();
    updateRegionState();
}

void ImageViewportController::resetPixelInfo()
{
    lastInspectedPos_ = QPoint(-1, -1);
    if (w_.loupe) w_.loupe->hideLoupe();
    if (w_.leftSwatch) w_.leftSwatch->clearColor();
    if (w_.rightSwatch) w_.rightSwatch->clearColor();
    if (w_.pixelInfoLabel) {
        if (!measuredRegion_.isEmpty() && w_.owner) {
            const QString saved = w_.owner->property("imageMeasuredRegionText").toString();
            if (!saved.isEmpty()) {
                w_.pixelInfoLabel->setText(saved);
                w_.pixelInfoLabel->setToolTip(saved);
                return;
            }
        }
        w_.pixelInfoLabel->setText(i18n::tr("移动鼠标至图像查看坐标与 RGBA/ΔE 差值（开启框选测量或按住 Shift 拖拽测量选区）"));
        w_.pixelInfoLabel->setToolTip(w_.pixelInfoLabel->text());
    }
}

void ImageViewportController::setMeasureMode(bool enabled)
{
    measureMode_ = enabled;
    measureDragging_ = false;
    if (w_.blendCanvas) w_.blendCanvas->setMeasureMode(enabled);
    for (QLabel* lbl : {w_.leftImageLabel, w_.rightImageLabel, w_.diffImageLabel}) {
        if (!lbl) continue;
        if (enabled) lbl->setCursor(Qt::CrossCursor);
        else lbl->unsetCursor();
    }
    if (!enabled) clearMeasuredRegion();
}

void ImageViewportController::setLoupeEnabled(bool enabled)
{
    loupeEnabled_ = enabled;
    if (!enabled && w_.loupe) w_.loupe->hideLoupe();
}

void ImageViewportController::clearMeasuredRegion()
{
    if (measuredRegion_.isNull()) return;
    measuredRegion_ = QRect();
    if (w_.owner) w_.owner->setProperty("imageMeasuredRegionText", QString());
    if (w_.blendCanvas) w_.blendCanvas->clearSelectionRect();
    refreshRegionOverlaysOnly();
    resetPixelInfo();
}

QString ImageViewportController::measureRegion(const QRect& region)
{
    if (leftPreviewImage_.isNull() && rightPreviewImage_.isNull()) return QString();
    const QRect norm = region.normalized();
    if (norm.width() <= 0 || norm.height() <= 0) return QString();
    const QSize effCanvas = effectiveFullCanvasSize();
    const QRect bounds(canvasOrigin_, effCanvas.isValid() ? effCanvas : leftPreviewImage_.size());
    const QRect clipped = norm.intersected(bounds);
    if (clipped.isEmpty()) return QString();

    measuredRegion_ = clipped;
    if (w_.blendCanvas) {
        const QSize baseOrig = fullSizeA_.isValid() ? fullSizeA_
            : (!leftPreviewImage_.isNull() ? leftPreviewImage_.size() : rightPreviewImage_.size());
        w_.blendCanvas->setSelectionRect(baseOrig.isValid() && !baseOrig.isEmpty()
                                             ? transformedRegion(clipped, baseOrig)
                                             : clipped);
    }

    const quint64 totalArea = static_cast<quint64>(clipped.width()) * static_cast<quint64>(clipped.height());
    // Stride-sample very large selections so measurement stays < 2ms even on 24MP images.
    constexpr quint64 kMaxSamples = 65536;
    int step = 1;
    while (totalArea / (static_cast<quint64>(step) * static_cast<quint64>(step)) > kMaxSamples) {
        ++step;
    }

    quint64 sampled = 0;
    quint64 diffPixels = 0;
    double sumDr = 0.0, sumDg = 0.0, sumDb = 0.0, sumDe = 0.0;
    int maxDrgb = 0;
    double maxDe = 0.0;

    for (int y = clipped.top(); y <= clipped.bottom(); y += step) {
        for (int x = clipped.left(); x <= clipped.right(); x += step) {
            const imagecompare::PixelSample s = sampleFullPixel(x, y);
            if (!s.hasA && !s.hasB) continue;
            ++sampled;
            if (s.different && !s.ignored) ++diffPixels;
            sumDr += s.diffR;
            sumDg += s.diffG;
            sumDb += s.diffB;
            const int localMax = qMax(s.diffR, qMax(s.diffG, s.diffB));
            maxDrgb = qMax(maxDrgb, localMax);
            const double de = (s.hasA && s.hasB) ? imagecompare::detail::cieLabDeltaE76(s.colorA, s.colorB) : 100.0;
            sumDe += de;
            if (de > maxDe) maxDe = de;
        }
    }

    const double inv = sampled > 0 ? (1.0 / static_cast<double>(sampled)) : 0.0;
    const double pct = sampled > 0 ? (100.0 * static_cast<double>(diffPixels) / static_cast<double>(sampled)) : 0.0;
    const QString text = i18n::tr("选区 (%1,%2) %3×%4 (%5 px) | ΔRGB 均(%6,%7,%8) 最大 %9 | ΔE 均 %10 最大 %11 | 差异 %12%")
        .arg(clipped.x()).arg(clipped.y()).arg(clipped.width()).arg(clipped.height()).arg(totalArea)
        .arg(sumDr * inv, 0, 'f', 1).arg(sumDg * inv, 0, 'f', 1).arg(sumDb * inv, 0, 'f', 1)
        .arg(maxDrgb)
        .arg(sumDe * inv, 0, 'f', 2).arg(maxDe, 0, 'f', 2)
        .arg(pct, 0, 'f', 1);

    if (w_.owner) w_.owner->setProperty("imageMeasuredRegionText", text);
    if (w_.pixelInfoLabel) {
        w_.pixelInfoLabel->setText(text);
        w_.pixelInfoLabel->setToolTip(text);
    }
    if (viewMode_ == 0) refreshRegionOverlaysOnly();
    return text;
}

void ImageViewportController::updateLoupeAt(int fullX, int fullY, const QPoint& cursorInStack)
{
    if (!w_.loupe || !loupeEnabled_ || (leftPreviewImage_.isNull() && rightPreviewImage_.isNull())) {
        if (w_.loupe) w_.loupe->hideLoupe();
        return;
    }
    const imagecompare::ImageCompareOptions opts = optionsProvider_ ? optionsProvider_() : imagecompare::ImageCompareOptions();
    const QSize effA = fullSizeA_.isValid() ? fullSizeA_ : leftPreviewImage_.size();
    const QSize effB = fullSizeB_.isValid() ? fullSizeB_ : rightPreviewImage_.size();
    QPoint pA(-1, -1);
    if (!leftPreviewImage_.isNull() && effA.width() > 0 && effA.height() > 0
        && fullX >= 0 && fullY >= 0 && fullX < effA.width() && fullY < effA.height()) {
        pA = QPoint(
            qBound(0, static_cast<int>(qint64(fullX) * leftPreviewImage_.width() / effA.width()), leftPreviewImage_.width() - 1),
            qBound(0, static_cast<int>(qint64(fullY) * leftPreviewImage_.height() / effA.height()), leftPreviewImage_.height() - 1));
    }
    const int bxFull = fullX - opts.offsetX;
    const int byFull = fullY - opts.offsetY;
    QPoint pB(-1, -1);
    if (!rightPreviewImage_.isNull() && effB.width() > 0 && effB.height() > 0
        && bxFull >= 0 && byFull >= 0 && bxFull < effB.width() && byFull < effB.height()) {
        pB = QPoint(
            qBound(0, static_cast<int>(qint64(bxFull) * rightPreviewImage_.width() / effB.width()), rightPreviewImage_.width() - 1),
            qBound(0, static_cast<int>(qint64(byFull) * rightPreviewImage_.height() / effB.height()), rightPreviewImage_.height() - 1));
    }
    const imagecompare::PixelSample s = sampleFullPixel(fullX, fullY);
    const double de = (s.hasA && s.hasB) ? imagecompare::detail::cieLabDeltaE76(s.colorA, s.colorB) : 0.0;
    const QString cap = QStringLiteral("(%1,%2) Δ%3 · ΔE %4")
        .arg(fullX).arg(fullY).arg(s.maxDiff).arg(de, 0, 'f', 1);
    w_.loupe->updateLoupe(leftPreviewImage_, rightPreviewImage_, pA, pB, cap, cursorInStack);
}

imagecompare::PixelSample ImageViewportController::sampleFullPixel(int fullX, int fullY) const
{
    const imagecompare::ImageCompareOptions opts = optionsProvider_ ? optionsProvider_() : imagecompare::ImageCompareOptions();
    const QSize effA = fullSizeA_.isValid() ? fullSizeA_ : leftPreviewImage_.size();
    const QSize effB = fullSizeB_.isValid() ? fullSizeB_ : rightPreviewImage_.size();
    const bool scaledA = !leftPreviewImage_.isNull() && effA.isValid() && effA != leftPreviewImage_.size();
    const bool scaledB = !rightPreviewImage_.isNull() && effB.isValid() && effB != rightPreviewImage_.size();
    if (!scaledA && !scaledB) {
        return imagecompare::samplePixel(leftPreviewImage_, rightPreviewImage_, fullX, fullY, opts);
    }
    const bool hasA = !leftPreviewImage_.isNull() && fullX >= 0 && fullY >= 0 && fullX < effA.width() && fullY < effA.height();
    const int bxFull = fullX - opts.offsetX, byFull = fullY - opts.offsetY;
    const bool hasB = !rightPreviewImage_.isNull() && bxFull >= 0 && byFull >= 0 && bxFull < effB.width() && byFull < effB.height();
    QImage singleA, singleB;
    if (hasA) {
        singleA = QImage(1, 1, QImage::Format_ARGB32);
        singleA.setPixel(0, 0, leftPreviewImage_.pixel(
            qBound(0, static_cast<int>(qint64(fullX) * leftPreviewImage_.width() / effA.width()), leftPreviewImage_.width() - 1),
            qBound(0, static_cast<int>(qint64(fullY) * leftPreviewImage_.height() / effA.height()), leftPreviewImage_.height() - 1)));
    }
    if (hasB) {
        singleB = QImage(1, 1, QImage::Format_ARGB32);
        singleB.setPixel(0, 0, rightPreviewImage_.pixel(
            qBound(0, static_cast<int>(qint64(bxFull) * rightPreviewImage_.width() / effB.width()), rightPreviewImage_.width() - 1),
            qBound(0, static_cast<int>(qint64(byFull) * rightPreviewImage_.height() / effB.height()), rightPreviewImage_.height() - 1)));
    }
    imagecompare::ImageCompareOptions zeroOff = opts;
    zeroOff.offsetX = 0;
    zeroOff.offsetY = 0;
    imagecompare::PixelSample s = imagecompare::samplePixel(singleA, singleB, 0, 0, zeroOff);
    s.x = fullX;
    s.y = fullY;
    return s;
}

void ImageViewportController::inspectPixel(int x, int y)
{
    if (leftPreviewImage_.isNull() && rightPreviewImage_.isNull()) { resetPixelInfo(); return; }
    const imagecompare::PixelSample s = sampleFullPixel(x, y);
    if (!s.hasA && !s.hasB) { resetPixelInfo(); return; }
    lastInspectedPos_ = QPoint(x, y);
    auto fmt = [](bool has, QRgb rgb) -> QString {
        if (!has) return i18n::tr("<无>");
        const QColor c = QColor::fromRgba(rgb);
        return i18n::tr("%1 (%2,%3,%4,%5)").arg(c.name(QColor::HexRgb).toUpper()).arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
    };
    auto swatch = [](ColorSwatchWidget* sw, bool has, QRgb rgb) {
        if (!sw) return;
        if (!has) { sw->clearColor(); return; }
        sw->setColor(QColor::fromRgba(rgb));
    };
    swatch(w_.leftSwatch, s.hasA, s.colorA);
    swatch(w_.rightSwatch, s.hasB, s.colorB);
    const double de = (s.hasA && s.hasB) ? imagecompare::detail::cieLabDeltaE76(s.colorA, s.colorB) : 0.0;
    const QString info = i18n::tr("(%1, %2)  A %3  |  B %4  |  Δ(%5,%6,%7,%8) 最大 %9 · ΔE %10 · %11")
        .arg(x).arg(y).arg(fmt(s.hasA, s.colorA), fmt(s.hasB, s.colorB))
        .arg(s.diffR).arg(s.diffG).arg(s.diffB).arg(s.diffA).arg(s.maxDiff)
        .arg(de, 0, 'f', 2)
        .arg(s.ignored ? i18n::tr("已忽略") : (s.different ? i18n::tr("差异") : i18n::tr("相同")));
    if (w_.pixelInfoLabel) { w_.pixelInfoLabel->setText(info); w_.pixelInfoLabel->setToolTip(info); }
}

QPoint ImageViewportController::inverseTransformPos(const QPoint& tp, const QSize& origSize) const
{
    if (origSize.isEmpty()) return QPoint(-1, -1);
    const int w = origSize.width(), h = origSize.height();
    int fx = tp.x(), fy = tp.y();
    if (rotationDegrees_ == 90) { fx = tp.y(); fy = h - 1 - tp.x(); }
    else if (rotationDegrees_ == 180) { fx = w - 1 - tp.x(); fy = h - 1 - tp.y(); }
    else if (rotationDegrees_ == 270) { fx = w - 1 - tp.y(); fy = tp.x(); }
    const int x = flipHorizontal_ ? (w - 1 - fx) : fx;
    const int y = flipVertical_ ? (h - 1 - fy) : fy;
    return QPoint(qBound(0, x, w - 1), qBound(0, y, h - 1));
}

QPoint ImageViewportController::mapPreviewPos(const QLabel* label, const QPoint& pos, const QSize& origSize) const
{
    if (!label || origSize.isEmpty()) return QPoint(-1, -1);
    const QPixmap pm = label->pixmap();
    const QSize dispSz = pm.deviceIndependentSize().toSize();
    if (pm.isNull() || dispSz.width() <= 0 || dispSz.height() <= 0) return QPoint(-1, -1);
    const int rx = pos.x() - qMax(0, (label->width() - dispSz.width()) / 2), ry = pos.y();
    if (rx < 0 || rx >= dispSz.width() || ry < 0 || ry >= dispSz.height()) return QPoint(-1, -1);
    const QSize ts = (rotationDegrees_ == 90 || rotationDegrees_ == 270) ? QSize(origSize.height(), origSize.width()) : origSize;
    return inverseTransformPos(QPoint(qBound(0, static_cast<int>(qint64(rx) * ts.width() / dispSz.width()), ts.width() - 1),
                                      qBound(0, static_cast<int>(qint64(ry) * ts.height() / dispSz.height()), ts.height() - 1)), origSize);
}

void ImageViewportController::showPixelContextMenu(const QPoint& globalPos, int x, int y)
{
    const bool hasPixel = (x >= 0 && y >= 0);
    const imagecompare::PixelSample s = hasPixel ? sampleFullPixel(x, y) : imagecompare::PixelSample{};
    const bool hasImages = !leftPreviewImage_.isNull() || !rightPreviewImage_.isNull();
    QMenu menu(w_.owner);
    const bool busy = busyProvider_ && busyProvider_();
    QAction *ignoreLeft = nullptr, *ignoreRight = nullptr, *copyInfo = nullptr;
    if (hasPixel && (s.hasA || s.hasB)) {
        if (s.hasA) { ignoreLeft = menu.addAction(i18n::tr("将左侧像素 %1 设为忽略色并重比").arg(QColor::fromRgba(s.colorA).name(QColor::HexRgb).toUpper())); ignoreLeft->setEnabled(!busy); }
        if (s.hasB) { ignoreRight = menu.addAction(i18n::tr("将右侧像素 %1 设为忽略色并重比").arg(QColor::fromRgba(s.colorB).name(QColor::HexRgb).toUpper())); ignoreRight->setEnabled(!busy); }
        copyInfo = menu.addAction(i18n::tr("复制当前像素详情"));
        menu.addSeparator();
    }
    QAction* actZoomIn = menu.addAction(i18n::tr("放大"));
    QAction* actZoomOut = menu.addAction(i18n::tr("缩小"));
    QAction* actFit = menu.addAction(i18n::tr("适合窗口"));
    menu.addSeparator();
    QAction* actRotL = menu.addAction(i18n::tr("向左旋转 90°"));
    QAction* actRotR = menu.addAction(i18n::tr("向右旋转 90°"));
    QAction* actFlipH = menu.addAction(i18n::tr("水平翻转"));
    QAction* actFlipV = menu.addAction(i18n::tr("垂直翻转"));
    QAction *actCopyLeft = nullptr, *actCopyRight = nullptr, *actCopyDiff = nullptr;
    if (hasImages) {
        menu.addSeparator();
        if (!leftPreviewImage_.isNull()) actCopyLeft = menu.addAction(i18n::tr("复制左侧图像"));
        if (!rightPreviewImage_.isNull()) actCopyRight = menu.addAction(i18n::tr("复制右侧图像"));
        if (!differencePreviewImage_.isNull()) actCopyDiff = menu.addAction(i18n::tr("复制差异图"));
    }
    QAction* picked = menu.exec(globalPos);
    if (!picked) return;
    if (picked == ignoreLeft && ignoreColorHandler_) ignoreColorHandler_(QColor::fromRgba(s.colorA));
    else if (picked == ignoreRight && ignoreColorHandler_) ignoreColorHandler_(QColor::fromRgba(s.colorB));
    else if (picked == copyInfo && w_.pixelInfoLabel) {
        QApplication::clipboard()->setText(w_.pixelInfoLabel->text());
        ToastWidget::showToast(w_.owner, i18n::tr("已复制像素详情到剪贴板"));
    } else if (picked == actZoomIn) zoomIn();
    else if (picked == actZoomOut) zoomOut();
    else if (picked == actFit) fitPreviews();
    else if (picked == actRotL) rotateLeft();
    else if (picked == actRotR) rotateRight();
    else if (picked == actFlipH) flipHorizontalToggle();
    else if (picked == actFlipV) flipVerticalToggle();
    else if (picked == actCopyLeft) { QApplication::clipboard()->setImage(transformedPreview(leftPreviewImage_)); ToastWidget::showToast(w_.owner, i18n::tr("已复制左侧图像到剪贴板")); }
    else if (picked == actCopyRight) { QApplication::clipboard()->setImage(transformedPreview(rightPreviewImage_)); ToastWidget::showToast(w_.owner, i18n::tr("已复制右侧图像到剪贴板")); }
    else if (picked == actCopyDiff) { QApplication::clipboard()->setImage(transformedPreview(differencePreviewImage_, false)); ToastWidget::showToast(w_.owner, i18n::tr("已复制差异图到剪贴板")); }
}

bool ImageViewportController::handleEventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel) {
        auto* we = static_cast<QWheelEvent*>(event);
        if (we->modifiers().testFlag(Qt::ControlModifier)) {
            if (we->angleDelta().y() > 0) zoomIn();
            else if (we->angleDelta().y() < 0) zoomOut();
            we->accept();
            return true;
        }
    }
    const QLabel* targetLabel = nullptr;
    QScrollArea* targetScroll = nullptr;
    QSize origSize;
    QPoint coordOffset(0, 0);
    if (watched == w_.leftImageLabel) {
        targetLabel = w_.leftImageLabel; targetScroll = w_.leftScroll;
        origSize = fullSizeA_.isValid() ? fullSizeA_ : leftPreviewImage_.size();
    } else if (watched == w_.rightImageLabel) {
        targetLabel = w_.rightImageLabel; targetScroll = w_.rightScroll;
        origSize = fullSizeB_.isValid() ? fullSizeB_ : rightPreviewImage_.size();
        if (w_.offsetXSpin && w_.offsetYSpin) coordOffset = QPoint(w_.offsetXSpin->value(), w_.offsetYSpin->value());
    } else if (watched == w_.diffImageLabel) {
        targetLabel = w_.diffImageLabel; targetScroll = w_.diffScroll;
        origSize = effectiveFullCanvasSize();
        coordOffset = canvasOrigin_;
    }
    if (!targetLabel) return false;
    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && (measureMode_ || me->modifiers().testFlag(Qt::ShiftModifier))) {
            const QPoint pt = mapPreviewPos(targetLabel, me->position().toPoint(), origSize);
            if (pt.x() >= 0) {
                measureDragging_ = true;
                measureStartPos_ = pt + coordOffset;
                measureRegion(QRect(measureStartPos_, QSize(1, 1)));
                return true;
            }
        }
        if (me->button() == Qt::LeftButton && !fitToWindow_ && targetScroll) {
            panDragging_ = true; panLastPos_ = me->globalPosition().toPoint(); panSourceScroll_ = targetScroll;
            const_cast<QLabel*>(targetLabel)->setCursor(Qt::ClosedHandCursor);
            return true;
        }
    } else if (event->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (measureDragging_ && me->button() == Qt::LeftButton) {
            measureDragging_ = false;
            const QPoint pt = mapPreviewPos(targetLabel, me->position().toPoint(), origSize);
            if (pt.x() >= 0) {
                const QRect rect = QRect(measureStartPos_, pt + coordOffset).normalized();
                const QRect finalRect = rect.isEmpty() ? QRect(measureStartPos_, QSize(1, 1)) : rect;
                measureRegion(finalRect);
                if (regionController_) regionController_->onViewportRegionDragged(finalRect);
            }
            return true;
        }
        if (panDragging_ && me->button() == Qt::LeftButton) {
            panDragging_ = false; panSourceScroll_ = nullptr;
            const_cast<QLabel*>(targetLabel)->setCursor(measureMode_ ? Qt::CrossCursor : Qt::ArrowCursor);
            return true;
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (measureDragging_) {
            const QPoint pt = mapPreviewPos(targetLabel, me->position().toPoint(), origSize);
            if (pt.x() >= 0) {
                const QRect rect = QRect(measureStartPos_, pt + coordOffset).normalized();
                measureRegion(rect.isEmpty() ? QRect(measureStartPos_, QSize(1, 1)) : rect);
            }
            return true;
        }
        if (panDragging_ && panSourceScroll_) {
            const QPoint cur = me->globalPosition().toPoint(), delta = cur - panLastPos_;
            panLastPos_ = cur;
            panSourceScroll_->horizontalScrollBar()->setValue(panSourceScroll_->horizontalScrollBar()->value() - delta.x());
            panSourceScroll_->verticalScrollBar()->setValue(panSourceScroll_->verticalScrollBar()->value() - delta.y());
            return true;
        }
        const QPoint pt = mapPreviewPos(targetLabel, me->position().toPoint(), origSize);
        if (pt.x() >= 0) {
            const int fx = pt.x() + coordOffset.x();
            const int fy = pt.y() + coordOffset.y();
            inspectPixel(fx, fy);
            if (loupeEnabled_ && w_.viewportStack) {
                const QPoint inStack = w_.viewportStack->mapFromGlobal(me->globalPosition().toPoint());
                updateLoupeAt(fx, fy, inStack);
            }
        } else {
            resetPixelInfo();
        }
    } else if (event->type() == QEvent::Leave) {
        resetPixelInfo();
    } else if (event->type() == QEvent::ContextMenu) {
        auto* ce = static_cast<QContextMenuEvent*>(event);
        const QPoint pt = mapPreviewPos(targetLabel, ce->pos(), origSize);
        if (pt.x() >= 0) {
            inspectPixel(pt.x() + coordOffset.x(), pt.y() + coordOffset.y());
            showPixelContextMenu(ce->globalPos(), pt.x() + coordOffset.x(), pt.y() + coordOffset.y());
        } else {
            showPixelContextMenu(ce->globalPos(), -1, -1);
        }
        return true;
    }
    return false;
}

QSize ImageViewportController::effectiveFullCanvasSize() const
{
    if (fullCanvasSize_.isValid() && !fullCanvasSize_.isEmpty()) return fullCanvasSize_;
    if (!differencePreviewImage_.isNull()) return differencePreviewImage_.size();
    const QSize a = fullSizeA_.isValid() ? fullSizeA_ : leftPreviewImage_.size();
    const QSize b = fullSizeB_.isValid() ? fullSizeB_ : rightPreviewImage_.size();
    return QSize(qMax(a.width(), b.width()), qMax(a.height(), b.height()));
}

double ImageViewportController::sharedPreviewScale(const QScrollArea* scroll) const
{
    if (!fitToWindow_) return static_cast<double>(zoomPercent_) / 100.0;
    const QSize full = effectiveFullCanvasSize();
    const QSize trans = (rotationDegrees_ == 90 || rotationDegrees_ == 270) ? QSize(full.height(), full.width()) : full;
    if (trans.isEmpty()) return 1.0;
    QSize avail = scroll ? (scroll->viewport()->size() - QSize(8, 8)) : QSize(520, 520);
    if (avail.width() < 64 || avail.height() < 64) avail = QSize(520, 520);
    return qMin(static_cast<double>(avail.width()) / trans.width(), static_cast<double>(avail.height()) / trans.height());
}

void ImageViewportController::invalidatePaneCaches()
{
    for (CachedPaneBase& slot : paneCaches_) {
        slot = CachedPaneBase{};
    }
    navSourceValid_ = false;
}

void ImageViewportController::refreshRegionOverlaysOnly()
{
    if (viewMode_ == 0) {
        const QSize effA = fullSizeA_.isValid() ? fullSizeA_ : leftPreviewImage_.size();
        const QSize effB = fullSizeB_.isValid() ? fullSizeB_ : rightPreviewImage_.size();
        const QSize effC = effectiveFullCanvasSize();
        const int offX = (w_.offsetXSpin && !leftPreviewImage_.isNull() && !rightPreviewImage_.isNull()) ? w_.offsetXSpin->value() : 0;
        const int offY = (w_.offsetYSpin && !leftPreviewImage_.isNull() && !rightPreviewImage_.isNull()) ? w_.offsetYSpin->value() : 0;
        showImagePreview(w_.leftImageLabel, w_.leftScroll, leftPreviewImage_, effA, QPoint(-canvasOrigin_.x(), -canvasOrigin_.y()), true, 0);
        showImagePreview(w_.rightImageLabel, w_.rightScroll, rightPreviewImage_, effB, QPoint(offX - canvasOrigin_.x(), offY - canvasOrigin_.y()), true, 1);
        showImagePreview(w_.diffImageLabel, w_.diffScroll, differencePreviewImage_, effC, QPoint(0, 0), false, 2);
    }
    updateRegionState();
}

void ImageViewportController::refreshPreviews()
{
    if (viewMode_ == 0) {
        const QSize effA = fullSizeA_.isValid() ? fullSizeA_ : leftPreviewImage_.size();
        const QSize effB = fullSizeB_.isValid() ? fullSizeB_ : rightPreviewImage_.size();
        const QSize effC = effectiveFullCanvasSize();
        const int offX = (w_.offsetXSpin && !leftPreviewImage_.isNull() && !rightPreviewImage_.isNull()) ? w_.offsetXSpin->value() : 0;
        const int offY = (w_.offsetYSpin && !leftPreviewImage_.isNull() && !rightPreviewImage_.isNull()) ? w_.offsetYSpin->value() : 0;
        showImagePreview(w_.leftImageLabel, w_.leftScroll, leftPreviewImage_, effA, QPoint(-canvasOrigin_.x(), -canvasOrigin_.y()), true, 0);
        showImagePreview(w_.rightImageLabel, w_.rightScroll, rightPreviewImage_, effB, QPoint(offX - canvasOrigin_.x(), offY - canvasOrigin_.y()), true, 1);
        showImagePreview(w_.diffImageLabel, w_.diffScroll, differencePreviewImage_, effC, QPoint(0, 0), false, 2);
    } else {
        refreshBlendCanvas();
    }
    updatePreviewState();
    updateRegionState();
    updateNavigator();
}

void ImageViewportController::updateFlickerControls()
{
    if (!w_.flickerController) return;
    if (w_.flickerPlayPauseButton) w_.flickerPlayPauseButton->setText(w_.flickerController->isPlaying() ? i18n::tr("暂停") : i18n::tr("继续"));
    if (w_.flickerStateLabel) w_.flickerStateLabel->setText(w_.flickerController->showingRight() ? i18n::tr("当前显示：B") : i18n::tr("当前显示：A"));
}

void ImageViewportController::setViewMode(int mode)
{
    viewMode_ = qBound(0, mode, 3);
    if (w_.owner) w_.owner->setProperty("imageViewMode", viewMode_);
    if (!w_.viewportStack || !w_.blendCanvas || !w_.blendSlider) return;
    if (w_.flickerController) w_.flickerController->setActive(viewMode_ == 3);
    if (viewMode_ == 0) {
        w_.viewportStack->setCurrentIndex(0);
        refreshPreviews();
        return;
    }
    w_.viewportStack->setCurrentIndex(1);
    w_.blendCanvas->setMode(viewMode_);
    const bool isFlicker = (viewMode_ == 3);
    if (w_.blendSliderBar) w_.blendSliderBar->setVisible(!isFlicker);
    if (w_.flickerBar) w_.flickerBar->setVisible(isFlicker);
    if (!isFlicker) {
        const QSignalBlocker block(w_.blendSlider);
        w_.blendSlider->setRange(0, 100);
        if (viewMode_ == 1) {
            w_.blendSlider->setValue(qBound(0, w_.blendSlider->value(), 100));
            w_.blendSliderLabel->setText(i18n::tr("卷帘位置：%1%").arg(w_.blendSlider->value()));
        } else {
            w_.blendSlider->setValue(50);
            w_.blendSliderLabel->setText(i18n::tr("洋葱皮透明度：50%"));
        }
        w_.blendCanvas->setRatio(w_.blendSlider->value());
    } else if (w_.flickerController) {
        w_.blendCanvas->setFlickerShowRight(w_.flickerController->showingRight());
        updateFlickerControls();
    }
    refreshBlendCanvas();
}

void ImageViewportController::refreshBlendCanvas()
{
    if (!w_.blendCanvas) return;
    w_.blendCanvas->setZoom(fitToWindow_, zoomPercent_);
    if (w_.offsetXSpin && w_.offsetYSpin) w_.blendCanvas->setRightOffset(QPoint(w_.offsetXSpin->value(), w_.offsetYSpin->value()));
    const QSize effA = fullSizeA_.isValid() ? fullSizeA_ : leftPreviewImage_.size();
    const QSize effB = fullSizeB_.isValid() ? fullSizeB_ : rightPreviewImage_.size();
    w_.blendCanvas->setFullSizes((rotationDegrees_ == 90 || rotationDegrees_ == 270) ? QSize(effA.height(), effA.width()) : effA,
                                 (rotationDegrees_ == 90 || rotationDegrees_ == 270) ? QSize(effB.height(), effB.width()) : effB);
    w_.blendCanvas->setImages(transformedPreview(leftPreviewImage_), transformedPreview(rightPreviewImage_));
    if (!measuredRegion_.isEmpty() && effA.isValid() && !effA.isEmpty()) {
        w_.blendCanvas->setSelectionRect(transformedRegion(measuredRegion_, effA));
    }
}

QImage ImageViewportController::transformedPreview(const QImage& image, bool applyChannelFilter) const
{
    if (image.isNull()) return image;
    QImage out = (flipHorizontal_ || flipVertical_) ? image.mirrored(flipHorizontal_, flipVertical_) : image;
    if (rotationDegrees_ != 0) {
        QTransform t;
        t.rotate(rotationDegrees_);
        out = out.transformed(t, Qt::SmoothTransformation);
    }
    const int ch = (applyChannelFilter && w_.channelCombo) ? w_.channelCombo->currentIndex() : 0;
    if (ch > 0 && ch <= 4) {
        QImage filtered = out.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < filtered.height(); ++y) {
            QRgb* line = reinterpret_cast<QRgb*>(filtered.scanLine(y));
            for (int x = 0; x < filtered.width(); ++x) {
                const QRgb px = line[x];
                if (ch == 1) line[x] = qRgba(qRed(px), 0, 0, 255);
                else if (ch == 2) line[x] = qRgba(0, qGreen(px), 0, 255);
                else if (ch == 3) line[x] = qRgba(0, 0, qBlue(px), 255);
                else { const int a = qAlpha(px); line[x] = qRgba(a, a, a, 255); }
            }
        }
        return filtered;
    }
    return out;
}

QRect ImageViewportController::transformedRegion(const QRect& region, const QSize& imageSize) const
{
    QRect t = region.intersected(QRect(QPoint(0, 0), imageSize));
    if (t.isEmpty()) return QRect();
    if (flipHorizontal_) t.moveLeft(imageSize.width() - t.x() - t.width());
    if (flipVertical_) t.moveTop(imageSize.height() - t.y() - t.height());
    if (rotationDegrees_ == 90) return QRect(imageSize.height() - t.y() - t.height(), t.x(), t.height(), t.width());
    if (rotationDegrees_ == 180) return QRect(imageSize.width() - t.x() - t.width(), imageSize.height() - t.y() - t.height(), t.width(), t.height());
    if (rotationDegrees_ == 270) return QRect(t.y(), imageSize.width() - t.x() - t.width(), t.height(), t.width());
    return t;
}

void ImageViewportController::showImagePreview(QLabel* label, QScrollArea* scroll, const QImage& image,
                                               const QSize& fullPaneSize, const QPoint& paneOriginInCanvas,
                                               bool applyChannelFilter, int paneSlot)
{
    if (!label || !scroll) return;
    if (image.isNull()) {
        if (paneSlot >= 0 && paneSlot < 3) paneCaches_[paneSlot] = CachedPaneBase{};
        label->setPixmap(QPixmap());
        label->setText(i18n::tr("无法显示预览"));
        return;
    }
    const QSize trueFull = (fullPaneSize.isValid() && !fullPaneSize.isEmpty()) ? fullPaneSize : image.size();
    const QSize transFull = (rotationDegrees_ == 90 || rotationDegrees_ == 270) ? QSize(trueFull.height(), trueFull.width()) : trueFull;
    const double scale = sharedPreviewScale(scroll);
    const qreal dpr = qMax<qreal>(1.0, label->devicePixelRatioF());
    double effScale = scale;
    const double reqLogicalPixels = double(transFull.width()) * effScale * double(transFull.height()) * effScale;
    const double reqPhysPixels = reqLogicalPixels * dpr * dpr;
    if (reqPhysPixels > 16000000.0 && reqPhysPixels > 0.0) {
        effScale *= std::sqrt(16000000.0 / reqPhysPixels);
    }
    const QSize logicalTargetSize(qMax(1, qRound(transFull.width() * effScale)),
                                  qMax(1, qRound(transFull.height() * effScale)));
    const QSize physTargetSize(qMax(1, qRound(logicalTargetSize.width() * dpr)),
                               qMax(1, qRound(logicalTargetSize.height() * dpr)));
    const int channel = (applyChannelFilter && w_.channelCombo) ? w_.channelCombo->currentIndex() : 0;
    const bool dark = apptheme::isDarkPalette(w_.owner);
    const bool fastScale = (!fitToWindow_ && zoomPercent_ >= 400);

    QPixmap basePixmap;
    bool cacheHit = false;
    if (paneSlot >= 0 && paneSlot < 3) {
        const CachedPaneBase& slot = paneCaches_[paneSlot];
        if (!slot.basePixmap.isNull()
            && slot.imageKey == image.cacheKey()
            && slot.targetSize == physTargetSize
            && qFuzzyCompare(slot.dpr, dpr)
            && slot.rotation == rotationDegrees_
            && slot.flipH == flipHorizontal_
            && slot.flipV == flipVertical_
            && slot.channel == channel
            && slot.dark == dark
            && slot.fastScale == fastScale) {
            basePixmap = slot.basePixmap;
            cacheHit = true;
        }
    }
    if (!cacheHit) {
        QImage rendered = transformedPreview(image, applyChannelFilter);
        rendered = rendered.scaled(physTargetSize.width(), physTargetSize.height(),
                                   Qt::IgnoreAspectRatio,
                                   fastScale ? Qt::FastTransformation : Qt::SmoothTransformation);
        basePixmap = QPixmap::fromImage(imageui::compositeOnCheckerboard(rendered, dark));
        basePixmap.setDevicePixelRatio(dpr);
        if (paneSlot >= 0 && paneSlot < 3) {
            CachedPaneBase& slot = paneCaches_[paneSlot];
            slot.imageKey = image.cacheKey();
            slot.targetSize = physTargetSize;
            slot.dpr = dpr;
            slot.rotation = rotationDegrees_;
            slot.flipH = flipHorizontal_;
            slot.flipV = flipVertical_;
            slot.channel = channel;
            slot.dark = dark;
            slot.fastScale = fastScale;
            slot.basePixmap = basePixmap;
        }
    }

    QPixmap finalPixmap = basePixmap;
    const QSizeF dispSize = finalPixmap.deviceIndependentSize();
    if (!differenceRegions_.isEmpty() && !transFull.isEmpty() && !finalPixmap.isNull()) {
        // Lightweight overlay pass on cached DPR-aware base pixmap (F7/F8 no longer rescales 16MP images).
        QPainter painter(&finalPixmap);
        painter.setRenderHint(QPainter::Antialiasing, false);
        const double activeW = qBound(1.5, 1.5 + std::sqrt(qMax(0.01, scale)) * 1.2, 4.0);
        const double inactiveW = qBound(1.0, activeW * 0.65, 2.5);
        const auto drawOne = [&](int idx, bool active) {
            const QRect region = transformedRegion(differenceRegions_.at(idx).translated(-paneOriginInCanvas), trueFull);
            if (region.isEmpty()) return;
            QRectF box(region.x() * dispSize.width() / transFull.width(),
                       region.y() * dispSize.height() / transFull.height(),
                       qMax(4.0, region.width() * dispSize.width() / transFull.width()),
                       qMax(4.0, region.height() * dispSize.height() / transFull.height()));
            box = box.intersected(QRectF(0.0, 0.0, dispSize.width(), dispSize.height()));
            if (box.width() < 1.0 || box.height() < 1.0) return;
            const double pw = active ? activeW : inactiveW;
            const auto [regionFill, regionStroke] = apptheme::regionHighlightColors(dark, active);
            painter.fillRect(box, regionFill);
            QPen pen(regionStroke);
            pen.setWidthF(pw);
            painter.setPen(pen);
            painter.drawRect((box.width() > pw + 1.0 && box.height() > pw + 1.0) ? box.adjusted(pw * 0.5, pw * 0.5, -pw * 0.5, -pw * 0.5) : box);
        };
        for (int i = 0; i < differenceRegions_.size(); ++i) if (i != currentRegionIndex_) drawOne(i, false);
        if (currentRegionIndex_ >= 0 && currentRegionIndex_ < differenceRegions_.size()) drawOne(currentRegionIndex_, true);
    }
    const QPoint imgAOriginOffset = paneOriginInCanvas + canvasOrigin_;
    if (regionController_ && regionController_->hasAnyRegionFilter() && !transFull.isEmpty() && !finalPixmap.isNull()) {
        QPainter painter(&finalPixmap);
        regionController_->paintOverlays(
            &painter, dispSize, transFull, imgAOriginOffset,
            [this, &trueFull](const QRect& r) { return transformedRegion(r, trueFull); }, dark);
    }
    if (!measuredRegion_.isEmpty() && !transFull.isEmpty() && !finalPixmap.isNull()) {
        const QRect region = transformedRegion(measuredRegion_.translated(-imgAOriginOffset), trueFull);
        if (!region.isEmpty()) {
            QPainter painter(&finalPixmap);
            painter.setRenderHint(QPainter::Antialiasing, false);
            QRectF box(region.x() * dispSize.width() / transFull.width(),
                       region.y() * dispSize.height() / transFull.height(),
                       qMax(2.0, region.width() * dispSize.width() / transFull.width()),
                       qMax(2.0, region.height() * dispSize.height() / transFull.height()));
            box = box.intersected(QRectF(0.0, 0.0, dispSize.width(), dispSize.height()));
            if (box.width() >= 1.0 && box.height() >= 1.0) {
                const QColor accent = apptheme::accentColor(dark);
                QColor fill = accent;
                fill.setAlpha(dark ? 45 : 32);
                painter.fillRect(box, fill);
                painter.setPen(QPen(accent, 1.5, Qt::DashLine));
                painter.drawRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
            }
        }
    }
    label->setText(QString());
    label->setPixmap(finalPixmap);
    const QSize full = effectiveFullCanvasSize();
    const QSize trans = (rotationDegrees_ == 90 || rotationDegrees_ == 270) ? QSize(full.height(), full.width()) : full;
    const QSize logicalDisp = dispSize.toSize();
    label->resize(qMax(scroll->viewport()->width(), qMax(logicalDisp.width(), qMax(1, qRound(trans.width() * scale)))),
                  qMax(scroll->viewport()->height(), qMax(logicalDisp.height(), qMax(1, qRound(trans.height() * scale)))));
}

void ImageViewportController::zoomIn()
{
    static constexpr int kSteps[] = {25, 33, 50, 67, 75, 100, 125, 150, 200, 300, 400, 600, 800};
    const bool wf = fitToWindow_;
    fitToWindow_ = false;
    int next = 800;
    for (int s : kSteps) {
        if (s > zoomPercent_) { next = s; break; }
    }
    zoomPercent_ = next;
    refreshPreviews();
    if (wf) centerCurrentRegion();
}

void ImageViewportController::zoomOut()
{
    static constexpr int kSteps[] = {25, 33, 50, 67, 75, 100, 125, 150, 200, 300, 400, 600, 800};
    const bool wf = fitToWindow_;
    fitToWindow_ = false;
    int prev = 25;
    for (int s : kSteps) {
        if (s < zoomPercent_) prev = s;
        else break;
    }
    zoomPercent_ = prev;
    refreshPreviews();
    if (wf) centerCurrentRegion();
}
void ImageViewportController::fitPreviews() { fitToWindow_ = true; zoomPercent_ = 100; refreshPreviews(); }
void ImageViewportController::rotateLeft() { rotationDegrees_ = (rotationDegrees_ + 270) % 360; refreshPreviews(); centerCurrentRegion(); }
void ImageViewportController::rotateRight() { rotationDegrees_ = (rotationDegrees_ + 90) % 360; refreshPreviews(); centerCurrentRegion(); }
void ImageViewportController::flipHorizontalToggle() { flipHorizontal_ = !flipHorizontal_; refreshPreviews(); centerCurrentRegion(); }
void ImageViewportController::flipVerticalToggle() { flipVertical_ = !flipVertical_; refreshPreviews(); centerCurrentRegion(); }
void ImageViewportController::previousRegion() { if (differenceRegions_.isEmpty()) return; currentRegionIndex_ = (currentRegionIndex_ + differenceRegions_.size() - 1) % differenceRegions_.size(); refreshRegionOverlaysOnly(); centerCurrentRegion(); }
void ImageViewportController::nextRegion() { if (differenceRegions_.isEmpty()) return; currentRegionIndex_ = (currentRegionIndex_ + 1) % differenceRegions_.size(); refreshRegionOverlaysOnly(); centerCurrentRegion(); }

void ImageViewportController::centerCurrentRegion()
{
    const QSize full = effectiveFullCanvasSize();
    if (currentRegionIndex_ < 0 || currentRegionIndex_ >= differenceRegions_.size() || full.isEmpty() || !w_.diffImageLabel || w_.diffImageLabel->pixmap().isNull()) return;
    const QRect region = transformedRegion(differenceRegions_.at(currentRegionIndex_), full);
    if (region.isEmpty()) return;
    const QSize ts = (rotationDegrees_ == 90 || rotationDegrees_ == 270) ? QSize(full.height(), full.width()) : full;
    const QSize rs = w_.diffImageLabel->pixmap().deviceIndependentSize().toSize();
    if (rs.isEmpty()) return;
    const int cx = qRound(region.center().x() * double(rs.width()) / ts.width());
    const int cy = qRound(region.center().y() * double(rs.height()) / ts.height());
    const int left = qMax(0, (w_.diffImageLabel->width() - rs.width()) / 2);
    w_.diffScroll->horizontalScrollBar()->setValue(left + cx - w_.diffScroll->viewport()->width() / 2);
    w_.diffScroll->verticalScrollBar()->setValue(cy - w_.diffScroll->viewport()->height() / 2);
}

void ImageViewportController::updateRegionState()
{
    const QSize full = effectiveFullCanvasSize();
    if (w_.owner) {
        w_.owner->setProperty("imageDifferenceRegionCount", differenceRegions_.size());
        w_.owner->setProperty("imageCurrentDifferenceRegion", currentRegionIndex_ < 0 ? 0 : currentRegionIndex_ + 1);
        w_.owner->setProperty("imageCurrentTransformedDifferenceRegion",
                              (currentRegionIndex_ < 0 || currentRegionIndex_ >= differenceRegions_.size() || full.isEmpty())
                                  ? QRect() : transformedRegion(differenceRegions_.at(currentRegionIndex_), full));
    }
    if (w_.regionStateLabel) {
        if (currentRegionIndex_ < 0 || currentRegionIndex_ >= differenceRegions_.size()) {
            w_.regionStateLabel->setText(i18n::tr("差异区域 0 / 0"));
            w_.regionStateLabel->setToolTip(w_.regionStateLabel->text());
        } else {
            const QRect r = differenceRegions_.at(currentRegionIndex_);
            const QString cb = (blockWidth_ > 1 || blockHeight_ > 1) ? i18n::tr("；块 %1×%2").arg(blockWidth_).arg(blockHeight_) : QString();
            w_.regionStateLabel->setText(i18n::tr("区域 %1 / %2；(%3,%4) %5×%6%7").arg(currentRegionIndex_ + 1).arg(differenceRegions_.size()).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(cb));
            w_.regionStateLabel->setToolTip(i18n::tr("差异区域 %1 / %2；原图坐标 (%3,%4) %5×%6；按 %7×%8 像素块归并").arg(currentRegionIndex_ + 1).arg(differenceRegions_.size()).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(blockWidth_).arg(blockHeight_));
        }
    }
    if (w_.regionList) {
        const QSignalBlocker block(w_.regionList);
        if (currentRegionIndex_ >= 0 && currentRegionIndex_ < w_.regionList->count()
            && w_.regionList->item(currentRegionIndex_)->flags().testFlag(Qt::ItemIsEnabled)) {
            w_.regionList->setCurrentRow(currentRegionIndex_);
        } else if (currentRegionIndex_ < 0) w_.regionList->clearSelection();
    }
}

void ImageViewportController::updatePreviewState()
{
    if (w_.owner) {
        w_.owner->setProperty("imageZoomPercent", zoomPercent_);
        w_.owner->setProperty("imageFitToWindow", fitToWindow_);
        w_.owner->setProperty("imageRotationDegrees", rotationDegrees_);
        w_.owner->setProperty("imageFlipHorizontal", flipHorizontal_);
    }
    if (w_.zoomQuickSlider) {
        const QSignalBlocker block(w_.zoomQuickSlider);
        w_.zoomQuickSlider->setValue(qBound(w_.zoomQuickSlider->minimum(), zoomPercent_, w_.zoomQuickSlider->maximum()));
    }
    if (w_.zoomQuickValue) w_.zoomQuickValue->setText(fitToWindow_ ? i18n::tr("适应") : i18n::tr("%1%").arg(zoomPercent_));
    if (w_.previewStateLabel) {
        w_.previewStateLabel->setText(i18n::tr("%1；%2°%3%4").arg(fitToWindow_ ? i18n::tr("适应") : i18n::tr("%1%").arg(zoomPercent_)).arg(rotationDegrees_).arg(flipHorizontal_ ? i18n::tr("；横翻") : QString(), flipVertical_ ? i18n::tr("；纵翻") : QString()));
        w_.previewStateLabel->setToolTip(i18n::tr("%1；旋转 %2°%3%4").arg(fitToWindow_ ? i18n::tr("适应窗口") : i18n::tr("缩放 %1%").arg(zoomPercent_)).arg(rotationDegrees_).arg(flipHorizontal_ ? i18n::tr("；水平翻转") : QString(), flipVertical_ ? i18n::tr("；垂直翻转") : QString()));
    }
}

void ImageViewportController::connectScrollSync()
{
    if (w_.blendCanvas) {
        w_.blendCanvas->setViewportChangedHandler([this]() { updateNavigator(); });
        w_.blendCanvas->setHoverHandler([this](const QPoint& transPos, const QSize&) {
            const QSize os = !leftPreviewImage_.isNull() ? leftPreviewImage_.size() : rightPreviewImage_.size();
            if (os.isEmpty()) return;
            const QPoint orig = inverseTransformPos(transPos, os);
            inspectPixel(orig.x(), orig.y());
            if (loupeEnabled_ && w_.viewportStack) {
                updateLoupeAt(orig.x(), orig.y(), w_.viewportStack->mapFromGlobal(QCursor::pos()));
            }
        });
        w_.blendCanvas->setSelectionChangedHandler([this](const QRect& sel) {
            const QSize baseOrig = fullSizeA_.isValid() ? fullSizeA_
                : (!leftPreviewImage_.isNull() ? leftPreviewImage_.size() : rightPreviewImage_.size());
            QRect finalRect = sel.normalized();
            if (!baseOrig.isEmpty()) {
                const QPoint p1 = inverseTransformPos(finalRect.topLeft(), baseOrig);
                const QPoint p2 = inverseTransformPos(finalRect.bottomRight(), baseOrig);
                const QRect origRect = QRect(p1, p2).normalized();
                finalRect = origRect.isEmpty() ? QRect(p1, QSize(1, 1)) : origRect;
            }
            measureRegion(finalRect);
            if (regionController_) regionController_->onViewportRegionDragged(finalRect);
        });
        w_.blendCanvas->setLeaveHandler([this]() { resetPixelInfo(); });
        w_.blendCanvas->setZoomStepHandler([this](int step) { if (step > 0) zoomIn(); else zoomOut(); });
        w_.blendCanvas->setContextMenuHandler([this](const QPoint& globalPos, const QPoint& transPos, const QSize&) {
            const QSize os = !leftPreviewImage_.isNull() ? leftPreviewImage_.size() : rightPreviewImage_.size();
            const QPoint pt = (transPos.x() >= 0 && !os.isEmpty()) ? inverseTransformPos(transPos, os) : QPoint(-1, -1);
            if (pt.x() >= 0) inspectPixel(pt.x(), pt.y());
            showPixelContextMenu(globalPos, pt.x(), pt.y());
        });
    }
    const QList<QScrollArea*> scrolls = {w_.leftScroll, w_.rightScroll, w_.diffScroll};
    for (QScrollArea* src : scrolls) {
        connect(src->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this, src, scrolls](int val) {
            for (QScrollArea* dst : scrolls) {
                if (dst == src) continue;
                const QSignalBlocker b(dst->horizontalScrollBar());
                dst->horizontalScrollBar()->setValue(val);
            }
            updateNavigator();
        });
        connect(src->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, src, scrolls](int val) {
            for (QScrollArea* dst : scrolls) {
                if (dst == src) continue;
                const QSignalBlocker b(dst->verticalScrollBar());
                dst->verticalScrollBar()->setValue(val);
            }
            updateNavigator();
        });
    }
    if (w_.navigator) {
        connect(w_.navigator, &ImageNavigatorOverlay::navigateRequested,
                this, &ImageViewportController::navigateToNormalized);
    }
}

void ImageViewportController::updateNavigator()
{
    if (!w_.navigator) return;
    const QImage& srcImg = !differencePreviewImage_.isNull()
        ? differencePreviewImage_
        : (!leftPreviewImage_.isNull() ? leftPreviewImage_ : rightPreviewImage_);
    if (srcImg.isNull() || fitToWindow_) {
        w_.navigator->hide();
        return;
    }
    QRectF normVp(0.0, 0.0, 1.0, 1.0);
    bool overflowing = false;
    if (viewMode_ == 0) {
        QScrollArea* activeScroll = (!differencePreviewImage_.isNull() && w_.diffScroll)
            ? w_.diffScroll
            : ((!leftPreviewImage_.isNull() && w_.leftScroll) ? w_.leftScroll : w_.rightScroll);
        if (activeScroll) {
            QScrollBar* hb = activeScroll->horizontalScrollBar();
            QScrollBar* vb = activeScroll->verticalScrollBar();
            const qreal totalW = qMax<qreal>(1.0, hb->maximum() - hb->minimum() + hb->pageStep());
            const qreal totalH = qMax<qreal>(1.0, vb->maximum() - vb->minimum() + vb->pageStep());
            const qreal nw = qBound(0.02, hb->pageStep() / totalW, 1.0);
            const qreal nh = qBound(0.02, vb->pageStep() / totalH, 1.0);
            const qreal nx = qBound(0.0, (hb->value() - hb->minimum()) / totalW, 1.0 - nw);
            const qreal ny = qBound(0.0, (vb->value() - vb->minimum()) / totalH, 1.0 - nh);
            normVp = QRectF(nx, ny, nw, nh);
            overflowing = (hb->maximum() > hb->minimum()) || (vb->maximum() > vb->minimum());
        }
    } else if (w_.blendCanvas) {
        normVp = w_.blendCanvas->normalizedViewport();
        overflowing = (zoomPercent_ > 100) || (normVp.width() < 0.995) || (normVp.height() < 0.995);
    }
    if (!overflowing) {
        w_.navigator->hide();
        return;
    }
    const QSize full = effectiveFullCanvasSize();
    const NavigatorSourceKey navKey{
        srcImg.cacheKey(), full, rotationDegrees_, flipHorizontal_, flipVertical_,
        differenceRegions_.size(), differenceRegions_.isEmpty() ? QRect() : differenceRegions_.first()
    };
    if (!navSourceValid_ || !(navKey == navSourceKey_)) {
        const QSize transFull = (rotationDegrees_ == 90 || rotationDegrees_ == 270)
            ? QSize(full.height(), full.width()) : full;
        QVector<QRect> transRegions;
        transRegions.reserve(differenceRegions_.size());
        for (const QRect& r : std::as_const(differenceRegions_)) {
            const QRect tr = transformedRegion(r, full);
            if (!tr.isEmpty()) transRegions.append(tr);
        }
        w_.navigator->setThumbnailSource(transformedPreview(srcImg, false), transFull, transRegions);
        navSourceKey_ = navKey;
        navSourceValid_ = true;
    }
    QWidget* anchor = (viewMode_ == 0 && w_.diffPane)
        ? w_.diffPane
        : (w_.blendCanvas ? static_cast<QWidget*>(w_.blendCanvas)
                          : static_cast<QWidget*>(w_.viewportStack));
    if (anchor && w_.navigator->parentWidget() != anchor) {
        w_.navigator->setParent(anchor);
    }
    w_.navigator->setViewportRect(normVp);
    w_.navigator->repositionInParent();
    w_.navigator->show();
    w_.navigator->raise();
}

void ImageViewportController::navigateToNormalized(double normX, double normY)
{
    if (fitToWindow_) return;
    if (viewMode_ == 0) {
        QScrollArea* activeScroll = (!differencePreviewImage_.isNull() && w_.diffScroll)
            ? w_.diffScroll
            : ((!leftPreviewImage_.isNull() && w_.leftScroll) ? w_.leftScroll : w_.rightScroll);
        if (!activeScroll) return;
        QScrollBar* hb = activeScroll->horizontalScrollBar();
        QScrollBar* vb = activeScroll->verticalScrollBar();
        const double totalW = static_cast<double>(hb->maximum() - hb->minimum() + hb->pageStep());
        const double totalH = static_cast<double>(vb->maximum() - vb->minimum() + vb->pageStep());
        const int targetX = hb->minimum() + qRound(normX * totalW) - hb->pageStep() / 2;
        const int targetY = vb->minimum() + qRound(normY * totalH) - vb->pageStep() / 2;
        hb->setValue(qBound(hb->minimum(), targetX, hb->maximum()));
        vb->setValue(qBound(vb->minimum(), targetY, vb->maximum()));
    } else if (w_.blendCanvas) {
        w_.blendCanvas->centerOnNormalized(normX, normY);
    }
}
