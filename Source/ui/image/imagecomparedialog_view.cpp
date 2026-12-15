#include "imagecomparedialog.h"

#include "imageblendcanvas.h"
#include "imageflickercontroller.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QTransform>
#include <QWheelEvent>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

} // namespace

void ImageCompareDialog::resetPixelInfo()
{
    lastInspectedPos_ = QPoint(-1, -1);
    setProperty("imageLastInspectedPixel", QPoint(-1, -1));
    if (leftSwatch_) {
        leftSwatch_->setStyleSheet(QStringLiteral("border:1px solid #888;border-radius:3px;"));
    }
    if (rightSwatch_) {
        rightSwatch_->setStyleSheet(QStringLiteral("border:1px solid #888;border-radius:3px;"));
    }
    if (pixelInfoLabel_) {
        pixelInfoLabel_->setText(
            text("移动鼠标至图像查看坐标与 RGBA 差值（右键可将当前像素设为忽略色）"));
        pixelInfoLabel_->setToolTip(pixelInfoLabel_->text());
    }
}

void ImageCompareDialog::inspectPixel(int x, int y)
{
    if (leftPreviewImage_.isNull() && rightPreviewImage_.isNull()) {
        resetPixelInfo();
        return;
    }
    const imagecompare::PixelSample s = imagecompare::samplePixel(
        leftPreviewImage_, rightPreviewImage_, x, y, currentOptions());
    if (!s.hasA && !s.hasB) {
        resetPixelInfo();
        return;
    }
    lastInspectedPos_ = QPoint(x, y);
    setProperty("imageLastInspectedPixel", lastInspectedPos_);
    const auto formatColor = [](bool has, QRgb rgb) -> QString {
        if (!has) return text("<无>");
        const QColor c = QColor::fromRgba(rgb);
        return text("%1 (%2,%3,%4,%5)")
            .arg(c.name(QColor::HexRgb).toUpper())
            .arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
    };
    const auto applySwatch = [](QLabel* swatch, bool has, QRgb rgb) {
        if (!swatch) return;
        if (!has) {
            swatch->setStyleSheet(QStringLiteral("border:1px dashed #888;border-radius:3px;"));
            return;
        }
        const QColor c = QColor::fromRgba(rgb);
        swatch->setStyleSheet(
            QStringLiteral("background:rgba(%1,%2,%3,%4);border:1px solid #888;border-radius:3px;")
                .arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha()));
    };
    applySwatch(leftSwatch_, s.hasA, s.colorA);
    applySwatch(rightSwatch_, s.hasB, s.colorB);
    const QString state = s.ignored
        ? text("已忽略")
        : (s.different ? text("差异") : text("相同"));
    const QString info = text("(%1, %2)  A %3  |  B %4  |  Δ(%5,%6,%7,%8) 最大 %9 · %10")
        .arg(x).arg(y)
        .arg(formatColor(s.hasA, s.colorA))
        .arg(formatColor(s.hasB, s.colorB))
        .arg(s.diffR).arg(s.diffG).arg(s.diffB).arg(s.diffA)
        .arg(s.maxDiff)
        .arg(state);
    if (pixelInfoLabel_) {
        pixelInfoLabel_->setText(info);
        pixelInfoLabel_->setToolTip(info);
    }
}

QPoint ImageCompareDialog::inverseTransformPos(const QPoint& transPos,
                                               const QSize& origSize) const
{
    if (origSize.isEmpty()) return QPoint(-1, -1);
    const int w = origSize.width();
    const int h = origSize.height();
    int fx = transPos.x();
    int fy = transPos.y();
    if (rotationDegrees_ == 90) {
        fx = transPos.y();
        fy = h - 1 - transPos.x();
    } else if (rotationDegrees_ == 180) {
        fx = w - 1 - transPos.x();
        fy = h - 1 - transPos.y();
    } else if (rotationDegrees_ == 270) {
        fx = w - 1 - transPos.y();
        fy = transPos.x();
    }
    const int x = flipHorizontal_ ? (w - 1 - fx) : fx;
    const int y = flipVertical_ ? (h - 1 - fy) : fy;
    return QPoint(qBound(0, x, w - 1), qBound(0, y, h - 1));
}

QPoint ImageCompareDialog::mapPreviewPos(const QLabel* label,
                                         const QPoint& pos,
                                         const QSize& origSize) const
{
    if (!label || origSize.isEmpty()) return QPoint(-1, -1);
    const QPixmap pm = label->pixmap();
    if (pm.isNull() || pm.width() <= 0 || pm.height() <= 0) return QPoint(-1, -1);
    const int ox = (label->width() - pm.width()) / 2;
    const int oy = (label->height() - pm.height()) / 2;
    const int rx = pos.x() - ox;
    const int ry = pos.y() - oy;
    if (rx < 0 || rx >= pm.width() || ry < 0 || ry >= pm.height()) {
        return QPoint(-1, -1);
    }
    const QSize transSize = (rotationDegrees_ == 90 || rotationDegrees_ == 270)
        ? QSize(origSize.height(), origSize.width())
        : origSize;
    const int tx = qBound(0, rx * transSize.width() / pm.width(), transSize.width() - 1);
    const int ty = qBound(0, ry * transSize.height() / pm.height(), transSize.height() - 1);
    return inverseTransformPos(QPoint(tx, ty), origSize);
}

void ImageCompareDialog::showPixelContextMenu(const QPoint& globalPos, int x, int y)
{
    const imagecompare::PixelSample s = imagecompare::samplePixel(
        leftPreviewImage_, rightPreviewImage_, x, y, currentOptions());
    if (!s.hasA && !s.hasB) return;
    QMenu menu(this);
    QAction* ignoreLeft = nullptr;
    QAction* ignoreRight = nullptr;
    if (s.hasA) {
        ignoreLeft = menu.addAction(
            text("将左侧像素 %1 设为忽略色并重比")
                .arg(QColor::fromRgba(s.colorA).name(QColor::HexRgb).toUpper()));
        ignoreLeft->setEnabled(!busy());
    }
    if (s.hasB) {
        ignoreRight = menu.addAction(
            text("将右侧像素 %1 设为忽略色并重比")
                .arg(QColor::fromRgba(s.colorB).name(QColor::HexRgb).toUpper()));
        ignoreRight->setEnabled(!busy());
    }
    menu.addSeparator();
    QAction* copyInfo = menu.addAction(text("复制当前像素详情"));
    QAction* picked = menu.exec(globalPos);
    if (!picked) return;
    if (picked == ignoreLeft) {
        setIgnoreColor(QColor::fromRgba(s.colorA), true);
        if (canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    } else if (picked == ignoreRight) {
        setIgnoreColor(QColor::fromRgba(s.colorB), true);
        if (canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    } else if (picked == copyInfo && pixelInfoLabel_) {
        QApplication::clipboard()->setText(pixelInfoLabel_->text());
    }
}

bool ImageCompareDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Wheel) {
        auto* we = static_cast<QWheelEvent*>(event);
        if (we->modifiers().testFlag(Qt::ControlModifier)) {
            const int dy = we->angleDelta().y();
            if (dy > 0) zoomIn();
            else if (dy < 0) zoomOut();
            we->accept();
            return true;
        }
    }
    const QLabel* targetLabel = nullptr;
    QScrollArea* targetScroll = nullptr;
    QSize origSize;
    if (watched == leftImageLabel_) {
        targetLabel = leftImageLabel_;
        targetScroll = leftScroll_;
        origSize = leftPreviewImage_.size();
    } else if (watched == rightImageLabel_) {
        targetLabel = rightImageLabel_;
        targetScroll = rightScroll_;
        origSize = rightPreviewImage_.size();
    } else if (watched == differenceImageLabel_) {
        targetLabel = differenceImageLabel_;
        targetScroll = differenceScroll_;
        origSize = differencePreviewImage_.size();
    }
    if (targetLabel) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && !fitToWindow_ && targetScroll) {
                panDragging_ = true;
                panLastPos_ = me->globalPosition().toPoint();
                panSourceScroll_ = targetScroll;
                const_cast<QLabel*>(targetLabel)->setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (panDragging_ && me->button() == Qt::LeftButton) {
                panDragging_ = false;
                panSourceScroll_ = nullptr;
                const_cast<QLabel*>(targetLabel)->unsetCursor();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (panDragging_ && panSourceScroll_) {
                const QPoint cur = me->globalPosition().toPoint();
                const QPoint delta = cur - panLastPos_;
                panLastPos_ = cur;
                panSourceScroll_->horizontalScrollBar()->setValue(
                    panSourceScroll_->horizontalScrollBar()->value() - delta.x());
                panSourceScroll_->verticalScrollBar()->setValue(
                    panSourceScroll_->verticalScrollBar()->value() - delta.y());
                return true;
            }
            const QPoint pt = mapPreviewPos(targetLabel, me->position().toPoint(), origSize);
            if (pt.x() >= 0) inspectPixel(pt.x(), pt.y());
            else resetPixelInfo();
        } else if (event->type() == QEvent::Leave) {
            resetPixelInfo();
        } else if (event->type() == QEvent::ContextMenu) {
            auto* ce = static_cast<QContextMenuEvent*>(event);
            const QPoint pt = mapPreviewPos(targetLabel, ce->pos(), origSize);
            if (pt.x() >= 0) {
                inspectPixel(pt.x(), pt.y());
                showPixelContextMenu(ce->globalPos(), pt.x(), pt.y());
                return true;
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

void ImageCompareDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    if (!fitToWindow_ || leftPreviewImage_.isNull() || !resizeTimer_) return;
    resizeTimer_->start();
}

void ImageCompareDialog::refreshPreviews()
{
    showImagePreview(leftImageLabel_, leftScroll_, leftPreviewImage_);
    showImagePreview(rightImageLabel_, rightScroll_, rightPreviewImage_);
    showImagePreview(differenceImageLabel_, differenceScroll_, differencePreviewImage_);
    refreshBlendCanvas();
    updatePreviewState();
    updateRegionState();
}

void ImageCompareDialog::updateFlickerControls()
{
    if (!flickerController_) return;
    if (flickerPlayPauseButton_) {
        flickerPlayPauseButton_->setText(flickerController_->isPlaying() ? text("暂停") : text("继续"));
    }
    if (flickerStateLabel_) {
        flickerStateLabel_->setText(
            flickerController_->showingRight() ? text("当前显示：B") : text("当前显示：A"));
    }
}

void ImageCompareDialog::setViewMode(int mode)
{
    viewMode_ = qBound(0, mode, 3);
    setProperty("imageViewMode", viewMode_);
    if (!viewportStack_ || !blendCanvas_ || !blendSlider_) return;
    if (flickerController_) {
        flickerController_->setActive(viewMode_ == 3);
    }
    if (viewMode_ == 0) {
        viewportStack_->setCurrentIndex(0);
        return;
    }
    viewportStack_->setCurrentIndex(1);
    blendCanvas_->setMode(viewMode_);
    const bool isFlicker = (viewMode_ == 3);
    if (blendSliderBar_) blendSliderBar_->setVisible(!isFlicker);
    if (flickerBar_) flickerBar_->setVisible(isFlicker);
    if (!isFlicker) {
        const QSignalBlocker blocker(blendSlider_);
        if (viewMode_ == 1) {
            blendSlider_->setRange(0, 100);
            blendSlider_->setValue(qBound(0, blendSlider_->value(), 100));
            blendSliderLabel_->setText(text("卷帘位置：%1%").arg(blendSlider_->value()));
        } else {
            blendSlider_->setRange(0, 100);
            blendSlider_->setValue(50);
            blendSliderLabel_->setText(text("洋葱皮透明度：50%"));
        }
        blendCanvas_->setRatio(blendSlider_->value());
    } else if (flickerController_) {
        blendCanvas_->setFlickerShowRight(flickerController_->showingRight());
        updateFlickerControls();
    }
    refreshBlendCanvas();
}

void ImageCompareDialog::refreshBlendCanvas()
{
    if (!blendCanvas_) return;
    blendCanvas_->setZoom(fitToWindow_, zoomPercent_);
    if (offsetXSpin_ && offsetYSpin_) {
        blendCanvas_->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value()));
    }
    blendCanvas_->setImages(transformedPreview(leftPreviewImage_),
                            transformedPreview(rightPreviewImage_));
}

QImage ImageCompareDialog::transformedPreview(const QImage& image) const
{
    if (image.isNull()) return image;
    QImage transformed = (flipHorizontal_ || flipVertical_)
        ? image.mirrored(flipHorizontal_, flipVertical_)
        : image;
    if (rotationDegrees_ != 0) {
        QTransform transform;
        transform.rotate(rotationDegrees_);
        transformed = transformed.transformed(transform, Qt::SmoothTransformation);
    }
    const int channel = channelCombo_ ? channelCombo_->currentIndex() : 0;
    if (channel > 0 && channel <= 4) {
        QImage filtered = transformed.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < filtered.height(); ++y) {
            QRgb* line = reinterpret_cast<QRgb*>(filtered.scanLine(y));
            for (int x = 0; x < filtered.width(); ++x) {
                const QRgb px = line[x];
                if (channel == 1) line[x] = qRgba(qRed(px), 0, 0, 255);
                else if (channel == 2) line[x] = qRgba(0, qGreen(px), 0, 255);
                else if (channel == 3) line[x] = qRgba(0, 0, qBlue(px), 255);
                else {
                    const int a = qAlpha(px);
                    line[x] = qRgba(a, a, a, 255);
                }
            }
        }
        return filtered;
    }
    return transformed;
}

QRect ImageCompareDialog::transformedRegion(const QRect& region,
                                            const QSize& imageSize) const
{
    QRect transformed = region.intersected(QRect(QPoint(0, 0), imageSize));
    if (transformed.isEmpty()) return QRect();
    if (flipHorizontal_) {
        transformed.moveLeft(imageSize.width() - transformed.x() - transformed.width());
    }
    if (flipVertical_) {
        transformed.moveTop(imageSize.height() - transformed.y() - transformed.height());
    }
    if (rotationDegrees_ == 90) {
        return QRect(imageSize.height() - transformed.y() - transformed.height(),
                     transformed.x(), transformed.height(), transformed.width());
    }
    if (rotationDegrees_ == 180) {
        return QRect(imageSize.width() - transformed.x() - transformed.width(),
                     imageSize.height() - transformed.y() - transformed.height(),
                     transformed.width(), transformed.height());
    }
    if (rotationDegrees_ == 270) {
        return QRect(transformed.y(),
                     imageSize.width() - transformed.x() - transformed.width(),
                     transformed.height(), transformed.width());
    }
    return transformed;
}

void ImageCompareDialog::showImagePreview(QLabel* label,
                                          QScrollArea* scroll,
                                          const QImage& image)
{
    if (image.isNull()) {
        label->setText(text("无法显示预览"));
        return;
    }
    QImage rendered = transformedPreview(image);
    const QSize transformedSize = rendered.size();
    if (fitToWindow_) {
        QSize available = scroll->viewport()->size() - QSize(8, 8);
        if (available.width() < 64 || available.height() < 64) {
            available = QSize(520, 520);
        }
        rendered = rendered.scaled(available, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    } else {
        const Qt::TransformationMode mode = zoomPercent_ >= 400
            ? Qt::FastTransformation
            : Qt::SmoothTransformation;
        rendered = rendered.scaled(qMax(1, rendered.width() * zoomPercent_ / 100),
                                   qMax(1, rendered.height() * zoomPercent_ / 100),
                                   Qt::IgnoreAspectRatio, mode);
    }
    if (currentRegionIndex_ >= 0 && currentRegionIndex_ < differenceRegions_.size()) {
        const QRect region = transformedRegion(
            differenceRegions_.at(currentRegionIndex_), image.size());
        if (!region.isEmpty() && !transformedSize.isEmpty()) {
            const QRectF renderedRegion(
                region.x() * static_cast<double>(rendered.width()) / transformedSize.width(),
                region.y() * static_cast<double>(rendered.height()) / transformedSize.height(),
                qMax(1.0, region.width() * static_cast<double>(rendered.width()) / transformedSize.width()),
                qMax(1.0, region.height() * static_cast<double>(rendered.height()) / transformedSize.height()));
            if (rendered.format() == QImage::Format_Indexed8
                || rendered.format() == QImage::Format_Mono
                || rendered.format() == QImage::Format_MonoLSB) {
                rendered = rendered.convertToFormat(QImage::Format_ARGB32);
            }
            QPainter painter(&rendered);
            painter.fillRect(renderedRegion, QColor(255, 210, 0, 45));
            QPen pen(QColor(255, 210, 0));
            pen.setWidth(3);
            painter.setPen(pen);
            painter.drawRect(renderedRegion.adjusted(1.5, 1.5, -1.5, -1.5));
        }
    }
    const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
    const QPixmap pixmap = QPixmap::fromImage(imageui::compositeOnCheckerboard(rendered, dark));
    label->setText(QString());
    label->setPixmap(pixmap);
    label->resize(qMax(scroll->viewport()->width(), pixmap.width()),
                  qMax(scroll->viewport()->height(), pixmap.height()));
}

void ImageCompareDialog::zoomIn()
{
    const bool wasFit = fitToWindow_;
    fitToWindow_ = false;
    zoomPercent_ = qMin(800, zoomPercent_ + 25);
    refreshPreviews();
    if (wasFit) centerCurrentRegion();
}

void ImageCompareDialog::zoomOut()
{
    const bool wasFit = fitToWindow_;
    fitToWindow_ = false;
    zoomPercent_ = qMax(25, zoomPercent_ - 25);
    refreshPreviews();
    if (wasFit) centerCurrentRegion();
}

void ImageCompareDialog::fitPreviews()
{
    fitToWindow_ = true;
    zoomPercent_ = 100;
    refreshPreviews();
}

void ImageCompareDialog::rotateLeft()
{
    rotationDegrees_ = (rotationDegrees_ + 270) % 360;
    refreshPreviews();
    centerCurrentRegion();
}

void ImageCompareDialog::rotateRight()
{
    rotationDegrees_ = (rotationDegrees_ + 90) % 360;
    refreshPreviews();
    centerCurrentRegion();
}

void ImageCompareDialog::flipHorizontal()
{
    flipHorizontal_ = !flipHorizontal_;
    refreshPreviews();
    centerCurrentRegion();
}

void ImageCompareDialog::flipVertical()
{
    flipVertical_ = !flipVertical_;
    refreshPreviews();
    centerCurrentRegion();
}

void ImageCompareDialog::previousDifferenceRegion()
{
    if (differenceRegions_.isEmpty()) return;
    currentRegionIndex_ = (currentRegionIndex_ + differenceRegions_.size() - 1)
        % differenceRegions_.size();
    refreshPreviews();
    centerCurrentRegion();
}

void ImageCompareDialog::nextDifferenceRegion()
{
    if (differenceRegions_.isEmpty()) return;
    currentRegionIndex_ = (currentRegionIndex_ + 1) % differenceRegions_.size();
    refreshPreviews();
    centerCurrentRegion();
}

void ImageCompareDialog::centerCurrentRegion()
{
    if (currentRegionIndex_ < 0 || currentRegionIndex_ >= differenceRegions_.size()
        || differencePreviewImage_.isNull()
        || differenceImageLabel_->pixmap().isNull()) {
        return;
    }
    const QRect region = transformedRegion(
        differenceRegions_.at(currentRegionIndex_), differencePreviewImage_.size());
    if (region.isEmpty()) return;
    const QSize transformedSize = rotationDegrees_ == 90 || rotationDegrees_ == 270
        ? QSize(differencePreviewImage_.height(), differencePreviewImage_.width())
        : differencePreviewImage_.size();
    const QSize renderedSize = differenceImageLabel_->pixmap().size();
    const int renderedCenterX = qRound(
        region.center().x() * static_cast<double>(renderedSize.width()) / transformedSize.width());
    const int renderedCenterY = qRound(
        region.center().y() * static_cast<double>(renderedSize.height()) / transformedSize.height());
    const int left = qMax(0, (differenceImageLabel_->width() - renderedSize.width()) / 2);
    const int top = qMax(0, (differenceImageLabel_->height() - renderedSize.height()) / 2);
    differenceScroll_->horizontalScrollBar()->setValue(
        left + renderedCenterX - differenceScroll_->viewport()->width() / 2);
    differenceScroll_->verticalScrollBar()->setValue(
        top + renderedCenterY - differenceScroll_->viewport()->height() / 2);
}

void ImageCompareDialog::updateRegionState()
{
    setProperty("imageDifferenceRegionCount", differenceRegions_.size());
    setProperty("imageCurrentDifferenceRegion",
                currentRegionIndex_ < 0 ? 0 : currentRegionIndex_ + 1);
    setProperty("imageCurrentTransformedDifferenceRegion",
                currentRegionIndex_ < 0 || currentRegionIndex_ >= differenceRegions_.size()
                    || differencePreviewImage_.isNull()
                ? QRect()
                : transformedRegion(differenceRegions_.at(currentRegionIndex_),
                                    differencePreviewImage_.size()));
    if (currentRegionIndex_ < 0 || currentRegionIndex_ >= differenceRegions_.size()) {
        regionStateLabel_->setText(text("差异区域 0 / 0"));
        regionStateLabel_->setToolTip(regionStateLabel_->text());
    } else {
        const QRect region = differenceRegions_.at(currentRegionIndex_);
        const QString compactBlock = differenceRegionBlockWidth_ > 1
                || differenceRegionBlockHeight_ > 1
            ? text("；块 %1×%2").arg(differenceRegionBlockWidth_).arg(differenceRegionBlockHeight_)
            : QString();
        regionStateLabel_->setText(
            text("区域 %1 / %2；(%3,%4) %5×%6%7")
                .arg(currentRegionIndex_ + 1).arg(differenceRegions_.size())
                .arg(region.x()).arg(region.y())
                .arg(region.width()).arg(region.height())
                .arg(compactBlock));
        regionStateLabel_->setToolTip(
            text("差异区域 %1 / %2；原图坐标 (%3,%4) %5×%6；按 %7×%8 像素块归并")
                .arg(currentRegionIndex_ + 1).arg(differenceRegions_.size())
                .arg(region.x()).arg(region.y())
                .arg(region.width()).arg(region.height())
                .arg(differenceRegionBlockWidth_).arg(differenceRegionBlockHeight_));
    }
}

void ImageCompareDialog::updatePreviewState()
{
    setProperty("imageZoomPercent", zoomPercent_);
    setProperty("imageFitToWindow", fitToWindow_);
    setProperty("imageRotationDegrees", rotationDegrees_);
    setProperty("imageFlipHorizontal", flipHorizontal_);
    setProperty("imageFlipVertical", flipVertical_);
    previewStateLabel_->setText(
        text("%1；%2°%3%4")
            .arg(fitToWindow_ ? text("适应") : text("%1%").arg(zoomPercent_))
            .arg(rotationDegrees_)
            .arg(flipHorizontal_ ? text("；横翻") : QString())
            .arg(flipVertical_ ? text("；纵翻") : QString()));
    previewStateLabel_->setToolTip(
        text("%1；旋转 %2°%3%4")
            .arg(fitToWindow_ ? text("适应窗口") : text("缩放 %1%").arg(zoomPercent_))
            .arg(rotationDegrees_)
            .arg(flipHorizontal_ ? text("；水平翻转") : QString())
            .arg(flipVertical_ ? text("；垂直翻转") : QString()));
}

void ImageCompareDialog::connectPreviewScrollSync()
{
    if (blendCanvas_) {
        blendCanvas_->setContextMenuHandler(
            [this](const QPoint& globalPos, const QPoint& transPos, const QSize&) {
                const QSize origSize = !leftPreviewImage_.isNull()
                    ? leftPreviewImage_.size() : rightPreviewImage_.size();
                const QPoint pt = inverseTransformPos(transPos, origSize);
                if (pt.x() >= 0) {
                    inspectPixel(pt.x(), pt.y());
                    showPixelContextMenu(globalPos, pt.x(), pt.y());
                }
            });
    }
    const QList<QScrollArea*> previewScrolls = {leftScroll_, rightScroll_, differenceScroll_};
    for (QScrollArea* sourceArea : previewScrolls) {
        connect(sourceArea->horizontalScrollBar(), &QScrollBar::valueChanged,
                this, [sourceArea, previewScrolls](int value) {
            for (QScrollArea* targetArea : previewScrolls) {
                if (targetArea == sourceArea) continue;
                const QSignalBlocker blocker(targetArea->horizontalScrollBar());
                targetArea->horizontalScrollBar()->setValue(value);
            }
        });
        connect(sourceArea->verticalScrollBar(), &QScrollBar::valueChanged,
                this, [sourceArea, previewScrolls](int value) {
            for (QScrollArea* targetArea : previewScrolls) {
                if (targetArea == sourceArea) continue;
                const QSignalBlocker blocker(targetArea->verticalScrollBar());
                targetArea->verticalScrollBar()->setValue(value);
            }
        });
    }
}

void ImageCompareDialog::swapSides()
{
    if (busy()) return;
    const QString left = leftEdit_->text();
    leftEdit_->setText(rightEdit_->text());
    rightEdit_->setText(left);
    const QString leftMeta = leftMetadataLabel_->text();
    leftMetadataLabel_->setText(rightMetadataLabel_->text());
    rightMetadataLabel_->setText(leftMeta);
    const int lr = leftRotationCombo_->currentIndex();
    const bool lfh = leftFlipHCheck_->isChecked();
    const bool lfv = leftFlipVCheck_->isChecked();
    const QSignalBlocker b1(leftRotationCombo_), b2(rightRotationCombo_),
        b3(leftFlipHCheck_), b4(leftFlipVCheck_), b5(rightFlipHCheck_), b6(rightFlipVCheck_);
    leftRotationCombo_->setCurrentIndex(rightRotationCombo_->currentIndex());
    rightRotationCombo_->setCurrentIndex(lr);
    leftFlipHCheck_->setChecked(rightFlipHCheck_->isChecked());
    leftFlipVCheck_->setChecked(rightFlipVCheck_->isChecked());
    rightFlipHCheck_->setChecked(lfh);
    rightFlipVCheck_->setChecked(lfv);
    if (!leftPreviewImage_.isNull()
        && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
}
