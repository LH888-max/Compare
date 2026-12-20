#include "imagecomparedialog.h"

#include "asynctaskhost.h"
#include "formatregistry.h"
#include "imagealign.h"
#include "imageblendcanvas.h"
#include "imageflickercontroller.h"
#include "imagemetadatapanel.h"
#include "printbus.h"

#include <QAction>
#include <QCheckBox>
#include <QColorDialog>
#include <QColorSpace>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QSlider>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>

#include <algorithm>
#include <memory>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QImage loadBoundedPreviewImage(const QString& path,
                               QString* colorSpaceFallback = nullptr,
                               int pageIndex = 0)
{
    QImageReader sizeProbe(path);
    sizeProbe.setAutoTransform(true);
    const QSize rawSz = sizeProbe.size();
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const int pageCount = qMax(1, reader.imageCount());
    constexpr quint64 kMaxPreviewPixels = 16ull * 1024ull * 1024ull;
    if (rawSz.isValid()
        && static_cast<quint64>(rawSz.width()) * static_cast<quint64>(rawSz.height()) > kMaxPreviewPixels) {
        QSize scaled = rawSz;
        scaled.scale(4096, 4096, Qt::KeepAspectRatio);
        reader.setScaledSize(scaled);
    }
    if (pageCount > 1 && pageIndex > 0 && pageIndex < pageCount && reader.jumpToImage(pageIndex)) {
        QImage img = reader.read();
        if (!img.isNull() && colorSpaceFallback) {
            const QColorSpace cs = img.colorSpace();
            if (cs.isValid()) *colorSpaceFallback = cs.description();
        }
        return img;
    }
    QImage img = reader.read();
    for (int step = 1; step <= pageIndex && !img.isNull(); ++step) {
        img = reader.read();
    }
    if (!img.isNull() && colorSpaceFallback) {
        const QColorSpace cs = img.colorSpace();
        if (cs.isValid()) {
            *colorSpaceFallback = cs.description();
        }
    }
    if (!img.isNull()
        && (img.format() == QImage::Format_Indexed8
            || img.format() == QImage::Format_Mono
            || img.format() == QImage::Format_MonoLSB)) {
        img = img.convertToFormat(QImage::Format_ARGB32);
    }
    return img;
}

int comboRotationDegrees(const QComboBox* combo)
{
    return combo ? combo->currentData().toInt() : 0;
}

void setComboRotationDegrees(QComboBox* combo, int deg)
{
    if (!combo) return;
    const int normalized = ((deg % 360) + 360) % 360;
    const int idx = combo->findData(normalized);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}

} // namespace

bool ImageCompareDialog::busy() const
{
    return taskHost_ && taskHost_->isRunning();
}

void ImageCompareDialog::notifyInputsChanged()
{
    if (!restoring_) emit inputsChanged();
}

bool ImageCompareDialog::canRecompare() const
{
    return !busy();
}

void ImageCompareDialog::recompare()
{
    if (canRecompare()) startCompare();
}

QString ImageCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void ImageCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

bool ImageCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("图片比较正在运行，请等待任务结束后再替换输入。"));
    return true;
}

void ImageCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

std::optional<bool> ImageCompareDialog::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {leftScroll_, leftImageLabel_, leftEdit_, leftButton_},
        {rightScroll_, rightImageLabel_, rightEdit_, rightButton_});
}

void ImageCompareDialog::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isFile();
        })) {
        setDropStatus(text("请拖入一个或两个本地图片文件。"));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        const bool right = side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty());
        if (busy()) return;
        setInputPath(right, paths.first());
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

QJsonObject ImageCompareDialog::sessionState() const
{
    return {{QStringLiteral("imageLeftPath"), leftEdit_->text()},
            {QStringLiteral("imageRightPath"), rightEdit_->text()},
            {QStringLiteral("imageTolerance"), toleranceSpin_->value()},
            {QStringLiteral("imageCompareAlpha"), alphaCheck_->isChecked()},
            {QStringLiteral("imageIgnoreColorEnabled"), ignoreColorCheck_->isChecked()},
            {QStringLiteral("imageIgnoreColor"), ignoreColor_.name(QColor::HexArgb)},
            {QStringLiteral("imageIgnoreTolerance"), ignoreTolSpin_->value()},
            {QStringLiteral("imageOffsetX"), offsetXSpin_ ? offsetXSpin_->value() : 0},
            {QStringLiteral("imageOffsetY"), offsetYSpin_ ? offsetYSpin_->value() : 0},
            {QStringLiteral("imageDiffMode"), diffModeCombo_ ? diffModeCombo_->currentIndex() : 0},
            {QStringLiteral("imageChannel"), channelCombo_ ? channelCombo_->currentIndex() : 0},
            {QStringLiteral("imageZoomPercent"), zoomPercent_},
            {QStringLiteral("imageFitToWindow"), fitToWindow_},
            {QStringLiteral("imageLeftRotation"), comboRotationDegrees(leftRotationCombo_)},
            {QStringLiteral("imageRightRotation"), comboRotationDegrees(rightRotationCombo_)},
            {QStringLiteral("imageLeftFlipH"), leftFlipHCheck_ && leftFlipHCheck_->isChecked()},
            {QStringLiteral("imageLeftFlipV"), leftFlipVCheck_ && leftFlipVCheck_->isChecked()},
            {QStringLiteral("imageRightFlipH"), rightFlipHCheck_ && rightFlipHCheck_->isChecked()},
            {QStringLiteral("imageRightFlipV"), rightFlipVCheck_ && rightFlipVCheck_->isChecked()},
            {QStringLiteral("imageFlickerIntervalMs"), flickerController_ ? flickerController_->intervalMs() : 500}};
}

bool ImageCompareDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("图片任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("imageLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("imageRightPath")).toString());
    toleranceSpin_->setValue(state.value(QStringLiteral("imageTolerance")).toInt());
    alphaCheck_->setChecked(state.value(QStringLiteral("imageCompareAlpha")).toBool(true));
    ignoreColorCheck_->setChecked(
        state.value(QStringLiteral("imageIgnoreColorEnabled")).toBool(false));
    const QColor restoredColor(
        state.value(QStringLiteral("imageIgnoreColor")).toString(QStringLiteral("#ffff00ff")));
    ignoreColor_ = restoredColor.isValid() ? restoredColor : QColor(255, 0, 255, 255);
    ignoreTolSpin_->setValue(state.value(QStringLiteral("imageIgnoreTolerance")).toInt(0));
    if (offsetXSpin_) offsetXSpin_->setValue(state.value(QStringLiteral("imageOffsetX")).toInt(0));
    if (offsetYSpin_) offsetYSpin_->setValue(state.value(QStringLiteral("imageOffsetY")).toInt(0));
    if (diffModeCombo_) {
        const int dm = state.value(QStringLiteral("imageDiffMode")).toInt(0);
        if (dm >= 0 && dm < diffModeCombo_->count()) diffModeCombo_->setCurrentIndex(dm);
    }
    if (channelCombo_) {
        const int ch = state.value(QStringLiteral("imageChannel")).toInt(0);
        if (ch >= 0 && ch < channelCombo_->count()) channelCombo_->setCurrentIndex(ch);
    }
    setComboRotationDegrees(leftRotationCombo_, state.value(QStringLiteral("imageLeftRotation")).toInt(0));
    setComboRotationDegrees(rightRotationCombo_, state.value(QStringLiteral("imageRightRotation")).toInt(0));
    if (leftFlipHCheck_) leftFlipHCheck_->setChecked(state.value(QStringLiteral("imageLeftFlipH")).toBool(false));
    if (leftFlipVCheck_) leftFlipVCheck_->setChecked(state.value(QStringLiteral("imageLeftFlipV")).toBool(false));
    if (rightFlipHCheck_) rightFlipHCheck_->setChecked(state.value(QStringLiteral("imageRightFlipH")).toBool(false));
    if (rightFlipVCheck_) rightFlipVCheck_->setChecked(state.value(QStringLiteral("imageRightFlipV")).toBool(false));
    const int flickerMs = qBound(150, state.value(QStringLiteral("imageFlickerIntervalMs")).toInt(500), 2000);
    if (flickerIntervalSpin_) {
        const QSignalBlocker blocker(flickerIntervalSpin_);
        flickerIntervalSpin_->setValue(flickerMs);
    }
    if (flickerController_) flickerController_->setIntervalMs(flickerMs);

    zoomPercent_ = qBound(25, state.value(QStringLiteral("imageZoomPercent")).toInt(100), 800);
    fitToWindow_ = state.value(QStringLiteral("imageFitToWindow")).toBool(true);
    if (blendCanvas_) {
        blendCanvas_->setRightOffset(QPoint(offsetXSpin_ ? offsetXSpin_->value() : 0,
                                            offsetYSpin_ ? offsetYSpin_->value() : 0));
        blendCanvas_->setZoom(fitToWindow_, zoomPercent_);
    }
    updateIgnoreColorBtn();
    updatePreviewState();
    updateFlickerControls();
    restoring_ = false;
    return true;
}

imagecompare::ImageCompareOptions ImageCompareDialog::currentOptions() const
{
    imagecompare::ImageCompareOptions options;
    options.channelTolerance = toleranceSpin_->value();
    options.includeAlpha = alphaCheck_->isChecked();
    options.createDifferenceImage = true;
    options.ignoreColorEnabled = ignoreColorCheck_ && ignoreColorCheck_->isChecked();
    options.ignoreColor = ignoreColor_.rgba();
    options.ignoreTolerance = ignoreTolSpin_ ? ignoreTolSpin_->value() : 0;
    options.offsetX = offsetXSpin_ ? offsetXSpin_->value() : 0;
    options.offsetY = offsetYSpin_ ? offsetYSpin_->value() : 0;
    options.diffMode = diffModeCombo_
        ? static_cast<imagecompare::DiffMode>(diffModeCombo_->currentIndex())
        : imagecompare::DiffMode::Highlight;
    options.leftRotationDeg = comboRotationDegrees(leftRotationCombo_);
    options.rightRotationDeg = comboRotationDegrees(rightRotationCombo_);
    options.leftFlipH = leftFlipHCheck_ && leftFlipHCheck_->isChecked();
    options.leftFlipV = leftFlipVCheck_ && leftFlipVCheck_->isChecked();
    options.rightFlipH = rightFlipHCheck_ && rightFlipHCheck_->isChecked();
    options.rightFlipV = rightFlipVCheck_ && rightFlipVCheck_->isChecked();
    return options;
}

void ImageCompareDialog::updateIgnoreColorBtn()
{
    if (!ignoreColorBtn_) return;
    QPixmap swatch(12, 12);
    swatch.fill(ignoreColor_);
    QPainter p(&swatch);
    p.setPen(QColor(120, 128, 140));
    p.drawRect(0, 0, 11, 11);
    ignoreColorBtn_->setIcon(QIcon(swatch));
    ignoreColorBtn_->setText(ignoreColor_.name(QColor::HexRgb).toUpper());
}

void ImageCompareDialog::setIgnoreColor(const QColor& color, bool enable)
{
    if (!color.isValid()) return;
    ignoreColor_ = color;
    if (ignoreColorCheck_) ignoreColorCheck_->setChecked(enable);
    updateIgnoreColorBtn();
    notifyInputsChanged();
    if (lastInspectedPos_.x() >= 0) inspectPixel(lastInspectedPos_.x(), lastInspectedPos_.y());
}

void ImageCompareDialog::pickIgnoreColor()
{
    if (busy()) return;
    const QColor chosen = QColorDialog::getColor(
        ignoreColor_, this, text("选择忽略颜色"), QColorDialog::ShowAlphaChannel);
    if (!chosen.isValid()) return;
    setIgnoreColor(chosen, true);
}

void ImageCompareDialog::setSideTransform(bool rightSide,
                                          int rotationDeg,
                                          bool flipH,
                                          bool flipV,
                                          bool recompareNow)
{
    if (busy()) return;
    QComboBox* rotCombo = rightSide ? rightRotationCombo_ : leftRotationCombo_;
    QCheckBox* flipHBox = rightSide ? rightFlipHCheck_ : leftFlipHCheck_;
    QCheckBox* flipVBox = rightSide ? rightFlipVCheck_ : leftFlipVCheck_;
    {
        const QSignalBlocker b1(rotCombo), b2(flipHBox), b3(flipVBox);
        setComboRotationDegrees(rotCombo, rotationDeg);
        if (flipHBox) flipHBox->setChecked(flipH);
        if (flipVBox) flipVBox->setChecked(flipV);
    }
    notifyInputsChanged();
    if (recompareNow && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        startCompare();
    }
}

void ImageCompareDialog::triggerSideTransformRecompare()
{
    notifyInputsChanged();
    if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) {
        startCompare();
    }
}

void ImageCompareDialog::setFlickerIntervalMs(int ms)
{
    const int clamped = qBound(150, ms, 2000);
    if (flickerIntervalSpin_) {
        const QSignalBlocker blocker(flickerIntervalSpin_);
        flickerIntervalSpin_->setValue(clamped);
    }
    if (flickerController_) flickerController_->setIntervalMs(clamped);
    notifyInputsChanged();
}

void ImageCompareDialog::setFlickerPlaying(bool playing)
{
    if (flickerController_) flickerController_->setPlaying(playing);
}

void ImageCompareDialog::stepFlicker()
{
    if (flickerController_) flickerController_->stepOnce();
}

void ImageCompareDialog::setMetadataPanelVisible(bool visible)
{
    if (metadataPanel_) metadataPanel_->setVisible(visible);
    if (metadataToggleButton_ && metadataToggleButton_->isChecked() != visible) {
        const QSignalBlocker blocker(metadataToggleButton_);
        metadataToggleButton_->setChecked(visible);
    }
}

void ImageCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择左侧图像"), QString(), formatregistry::fileDialogFilter(QStringLiteral("picture")));
    if (!path.isEmpty()) {
        leftEdit_->setText(path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ImageCompareDialog::browseRight()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择右侧图像"), QString(), formatregistry::fileDialogFilter(QStringLiteral("picture")));
    if (!path.isEmpty()) {
        rightEdit_->setText(path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void ImageCompareDialog::runCompare()
{
    startCompare();
}

void ImageCompareDialog::previewSingleSide(bool rightSide, const QString& path)
{
    if (busy() || path.isEmpty()) return;
    setInputPath(rightSide, path);
    setInputPath(!rightSide, QString());
    QString csFallback;
    const QImage img = loadBoundedPreviewImage(path, &csFallback);
    if (img.isNull()) {
        statusLabel_->setText(text("无法解码单侧图像：") + QFileInfo(path).fileName());
        return;
    }
    const imagecompare::ImageMetadata sideMeta = imagecompare::readImageMetadata(path, img);
    comparedLeftPath_ = rightSide ? QString() : path;
    comparedRightPath_ = rightSide ? path : QString();
    leftPreviewImage_ = rightSide ? QImage() : img;
    rightPreviewImage_ = rightSide ? img : QImage();
    differencePreviewImage_ = QImage();
    leftMetadata_ = rightSide ? imagecompare::ImageMetadata() : sideMeta;
    rightMetadata_ = rightSide ? sideMeta : imagecompare::ImageMetadata();
    if (metadataPanel_) {
        metadataPanel_->setMetadata(leftMetadata_, rightMetadata_,
                                    rightSide ? QString() : csFallback,
                                    rightSide ? csFallback : QString());
    }
    differenceRegions_.clear();
    currentRegionIndex_ = -1;
    const QSize trueSz(sideMeta.width > 0 ? sideMeta.width : img.width(),
                       sideMeta.height > 0 ? sideMeta.height : img.height());
    fullSizeA_ = rightSide ? QSize() : trueSz;
    fullSizeB_ = rightSide ? trueSz : QSize();
    fullCanvasSize_ = trueSz;
    canvasOrigin_ = QPoint(0, 0);
    comparedPageIndex_ = 0;
    totalPageCount_ = qMax(1, sideMeta.pageCount);
    const QString meta = text("%1 × %2；%3")
        .arg(trueSz.width()).arg(trueSz.height()).arg(QFileInfo(path).fileName());
    leftMetadataLabel_->setText(rightSide ? text("左侧：空") : (text("左侧：") + meta));
    rightMetadataLabel_->setText(rightSide ? (text("右侧：") + meta) : text("右侧：空"));
    setPreview(true);
    refreshPreviews();
    statusLabel_->setText(text("单侧图像预览：%1（另一侧为空）").arg(QFileInfo(path).fileName()));
}

void ImageCompareDialog::runAutoAlign()
{
    if (busy()) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少图像"), text("请选择左右两个图像文件后再自动对齐。"));
        return;
    }
    const imagecompare::ImageCompareOptions options = currentOptions();
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在计算最佳像素偏移对齐..."));
    auto alignBox = std::make_shared<imagecompare::AutoAlignResult>();
    taskHost_->start(
        [leftPath, rightPath, options, alignBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *alignBox = imagecompare::autoAlignFiles(
                leftPath, rightPath, options, 256,
                [&canceled]() { return canceled.load(std::memory_order_acquire); });
            comparetask::AsyncTaskOutcome out;
            out.ok = alignBox->ok;
            out.canceled = alignBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = alignBox->error.isEmpty() ? text("无法完成自动像素对齐。") : alignBox->error;
            return out;
        },
        [this, alignBox](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            if (out.canceled || alignBox->canceled) {
                statusLabel_->setText(text("已取消自动像素对齐。"));
                return;
            }
            if (!out.ok || !alignBox->ok) {
                statusLabel_->setText(text("自动对齐失败：") + out.error);
                return;
            }
            if (offsetXSpin_) offsetXSpin_->setValue(alignBox->offsetX);
            if (offsetYSpin_) offsetYSpin_->setValue(alignBox->offsetY);
            setProperty("imageLastAutoAlignOffset", QPoint(alignBox->offsetX, alignBox->offsetY));
            if (alignBox->offsetX == 0 && alignBox->offsetY == 0) {
                statusLabel_->setText(text("图像已对齐（偏移 0, 0 px），正在更新比较结果..."));
            } else {
                statusLabel_->setText(
                    text("自动对齐完成：偏移 (%1, %2) px（置信度 %3%），正在重新比较...")
                        .arg(alignBox->offsetX)
                        .arg(alignBox->offsetY)
                        .arg(qRound(alignBox->confidence * 100.0)));
            }
            startCompare();
        });
    setRunning(true);
}

void ImageCompareDialog::startCompare()
{
    if (busy()) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少图像"), text("请选择左右两个图像文件。"));
        return;
    }

    const imagecompare::ImageCompareOptions options = currentOptions();
    comparedLeftPath_ = leftPath;
    comparedRightPath_ = rightPath;
    leftImageLabel_->clear();
    rightImageLabel_->clear();
    differenceImageLabel_->clear();
    leftPreviewImage_ = QImage();
    rightPreviewImage_ = QImage();
    differencePreviewImage_ = QImage();
    differenceRegions_.clear();
    currentRegionIndex_ = -1;
    differenceRegionBlockWidth_ = 0;
    differenceRegionBlockHeight_ = 0;
    updateRegionState();
    setPreview(false);
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在解码并比较图像..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);

    struct WorkerPayload {
        imagecompare::ImageCompareResult result;
        QImage leftPreview;
        QImage rightPreview;
        imagecompare::ImageMetadata leftMeta;
        imagecompare::ImageMetadata rightMeta;
        QString leftCsFallback;
        QString rightCsFallback;
    };
    auto payload = std::make_shared<WorkerPayload>();
    taskHost_->start(
        [leftPath, rightPath, options, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            payload->result = imagecompare::compareImages(
                leftPath, rightPath, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const imagecompare::ImageProgress& progress) {
                    report(progress.rowsProcessed, progress.rowsTotal, QString());
                });
            if (payload->result.ok && !payload->result.canceled
                && !canceled.load(std::memory_order_acquire)) {
                const int pageIdx = payload->result.comparedPageIndex;
                const QImage rawLeft = (pageIdx < payload->result.pageCountA)
                    ? loadBoundedPreviewImage(leftPath, &payload->leftCsFallback, pageIdx)
                    : QImage();
                const QImage rawRight = (pageIdx < payload->result.pageCountB)
                    ? loadBoundedPreviewImage(rightPath, &payload->rightCsFallback, pageIdx)
                    : QImage();
                payload->leftMeta = imagecompare::readImageMetadata(leftPath, rawLeft);
                payload->rightMeta = imagecompare::readImageMetadata(rightPath, rawRight);
                payload->leftPreview = imagecompare::applySideTransform(
                    rawLeft, options.leftRotationDeg, options.leftFlipH, options.leftFlipV);
                payload->rightPreview = imagecompare::applySideTransform(
                    rawRight, options.rightRotationDeg, options.rightFlipH, options.rightFlipV);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = payload->result.error.isEmpty()
                ? text("无法完成图片比较。") : payload->result.error;
            return out;
        },
        [this, payload](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            if (out.canceled || payload->result.canceled) comparisonCanceled();
            else if (!out.ok || !payload->result.ok) comparisonFailed(out.error);
            else comparisonCompleted(payload->result, payload->leftPreview, payload->rightPreview,
                                     payload->leftMeta, payload->rightMeta,
                                     payload->leftCsFallback, payload->rightCsFallback);
        },
        [this](int rowsProcessed, int rowsTotal, const QString&) {
            updateProgress(rowsTotal, rowsProcessed);
        });
    setRunning(true);
}

void ImageCompareDialog::cancelCompare()
{
    if (!busy()) return;
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消图像比较..."));
}

void ImageCompareDialog::updateProgress(int rowsTotal, int rowsProcessed)
{
    progressBar_->setValue(rowsTotal <= 0 ? 0 : qMin(999, rowsProcessed * 1000 / rowsTotal));
    statusLabel_->setText(text("正在比较像素行：%1 / %2").arg(rowsProcessed).arg(rowsTotal));
}

void ImageCompareDialog::comparisonCompleted(
    const imagecompare::ImageCompareResult& result,
    const QImage& leftPreview,
    const QImage& rightPreview,
    const imagecompare::ImageMetadata& leftMeta,
    const imagecompare::ImageMetadata& rightMeta,
    const QString& leftCsFallback,
    const QString& rightCsFallback)
{
    progressBar_->setValue(1000);
    leftPreviewImage_ = leftPreview;
    rightPreviewImage_ = rightPreview;
    leftMetadata_ = leftMeta;
    rightMetadata_ = rightMeta;
    if (metadataPanel_) {
        metadataPanel_->setMetadata(leftMeta, rightMeta, leftCsFallback, rightCsFallback);
    }
    leftMetadataLabel_->setText(
        text("%1 × %2；%3 字节").arg(result.widthA).arg(result.heightA).arg(leftMeta.fileSize));
    rightMetadataLabel_->setText(
        text("%1 × %2；%3 字节").arg(result.widthB).arg(result.heightB).arg(rightMeta.fileSize));
    differencePreviewImage_ = result.differenceImage;
    fullSizeA_ = QSize(result.widthA, result.heightA);
    fullSizeB_ = QSize(result.widthB, result.heightB);
    canvasOrigin_ = QPoint(result.canvasOriginX, result.canvasOriginY);
    const int effOffX = (result.widthA > 0 && result.widthB > 0 && offsetXSpin_) ? offsetXSpin_->value() : 0;
    const int effOffY = (result.widthA > 0 && result.widthB > 0 && offsetYSpin_) ? offsetYSpin_->value() : 0;
    fullCanvasSize_ = !result.differenceImage.isNull()
        ? result.differenceImage.size()
        : QSize(qMax(result.widthA, effOffX + result.widthB) - result.canvasOriginX,
                qMax(result.heightA, effOffY + result.heightB) - result.canvasOriginY);
    comparedPageIndex_ = result.comparedPageIndex;
    totalPageCount_ = qMax(1, qMax(result.pageCountA, result.pageCountB));
    differenceRegions_ = result.differenceRegions;
    currentRegionIndex_ = differenceRegions_.isEmpty() ? -1 : 0;
    differenceRegionBlockWidth_ = result.differenceRegionBlockWidth;
    differenceRegionBlockHeight_ = result.regionHeight;
    if (sizeMismatchBanner_) {
        const bool mismatch = result.widthA != result.widthB || result.heightA != result.heightB;
        sizeMismatchBanner_->setVisible(mismatch);
        if (mismatch) {
            sizeMismatchBanner_->setText(
                text("尺寸不一致：A %1×%2 ≠ B %3×%4")
                    .arg(result.widthA).arg(result.heightA)
                    .arg(result.widthB).arg(result.heightB));
        }
    }
    if (regionSummaryLabel_) {
        regionSummaryLabel_->setText(
            text("A：%1×%2  B：%3×%4\n差异像素：%5（%6%）\n最大通道差：%7  区域：%8 个")
                .arg(result.widthA).arg(result.heightA)
                .arg(result.widthB).arg(result.heightB)
                .arg(result.differingPixels)
                .arg(result.totalPixels > 0 ? result.differingPercent : 0.0, 0, 'f', 2)
                .arg(result.maxChannelDifference)
                .arg(differenceRegions_.size()));
    }
    if (regionList_) {
        const QSignalBlocker blocker(regionList_);
        regionList_->clear();
        const int limit = qMin(differenceRegions_.size(), 200);
        for (int i = 0; i < limit; ++i) {
            const QRect& r = differenceRegions_.at(i);
            regionList_->addItem(text("#%1  (%2,%3)  %4×%5")
                                     .arg(i + 1).arg(r.x()).arg(r.y())
                                     .arg(r.width()).arg(r.height()));
        }
        if (differenceRegions_.size() > limit) {
            auto* more = new QListWidgetItem(
                text("... 其余 %1 个区域已省略").arg(differenceRegions_.size() - limit),
                regionList_);
            more->setFlags(Qt::NoItemFlags);
        }
        if (currentRegionIndex_ >= 0 && currentRegionIndex_ < limit) {
            regionList_->setCurrentRow(currentRegionIndex_);
        }
    }
    refreshPreviews();
    centerCurrentRegion();
    setPreview(true);
    setProperty("imageIgnoredPixels", static_cast<qulonglong>(result.ignoredPixels));
    setProperty("imageDifferingPixels", static_cast<qulonglong>(result.differingPixels));
    setProperty("imageComparedPageIndex", result.comparedPageIndex);
    setProperty("imageDifferingPageCount", result.differingPageCount);
    resetPixelInfo();
    const QString bounds = result.differenceBounds.isNull()
        ? text("无")
        : text("(%1,%2) %3×%4")
              .arg(result.differenceBounds.x()).arg(result.differenceBounds.y())
              .arg(result.differenceBounds.width()).arg(result.differenceBounds.height());
    const QString pctText = result.totalPixels > 0
        ? text("（%1%）").arg(result.differingPercent, 0, 'f', 2) : QString();
    const QString ignoredText = result.ignoredPixels > 0
        ? text("；已忽略像素 %1").arg(result.ignoredPixels) : QString();
    const QString pageText = totalPageCount_ > 1
        ? text("；第 %1/%2 页（共 %3 页差异）")
              .arg(result.comparedPageIndex + 1).arg(totalPageCount_).arg(result.differingPageCount)
        : QString();
    statusLabel_->setText(
        text("图像比较完成：A %1×%2，B %3×%4；差异像素 %5 / %6%9；最大通道差 %7；差异边界 %8。")
            .arg(result.widthA).arg(result.heightA).arg(result.widthB).arg(result.heightB)
            .arg(result.differingPixels).arg(result.totalPixels)
            .arg(result.maxChannelDifference).arg(bounds).arg(pctText + ignoredText + pageText));
}

void ImageCompareDialog::comparisonCanceled()
{
    statusLabel_->setText(text("图像比较已取消。"));
}

void ImageCompareDialog::comparisonFailed(const QString& error)
{
    statusLabel_->setText(text("图像比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void ImageCompareDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    toleranceSpin_->setEnabled(!running);
    if (toleranceQuickSlider_) toleranceQuickSlider_->setEnabled(!running);
    alphaCheck_->setEnabled(!running);
    if (ignoreColorCheck_) ignoreColorCheck_->setEnabled(!running);
    if (ignoreColorBtn_) ignoreColorBtn_->setEnabled(!running);
    if (ignoreTolSpin_) ignoreTolSpin_->setEnabled(!running);
    if (offsetXSpin_) offsetXSpin_->setEnabled(!running);
    if (offsetYSpin_) offsetYSpin_->setEnabled(!running);
    if (diffModeCombo_) diffModeCombo_->setEnabled(!running);
    if (channelCombo_) channelCombo_->setEnabled(!running);
    if (leftRotationCombo_) leftRotationCombo_->setEnabled(!running);
    if (rightRotationCombo_) rightRotationCombo_->setEnabled(!running);
    if (leftFlipHCheck_) leftFlipHCheck_->setEnabled(!running);
    if (leftFlipVCheck_) leftFlipVCheck_->setEnabled(!running);
    if (rightFlipHCheck_) rightFlipHCheck_->setEnabled(!running);
    if (rightFlipVCheck_) rightFlipVCheck_->setEnabled(!running);
    if (resetSideTransformsButton_) resetSideTransformsButton_->setEnabled(!running);
    if (autoAlignButton_) autoAlignButton_->setEnabled(!running);
    for (QPushButton* btn : offsetNudgeButtons_) {
        if (btn) btn->setEnabled(!running);
    }
    swapButton_->setEnabled(!running);
    startButton_->setEnabled(!running);
    cancelButton_->setEnabled(running);
    startAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    leftBrowseAction_->setEnabled(!running);
    rightBrowseAction_->setEnabled(!running);
    emit busyChanged();
}

void ImageCompareDialog::setPreview(bool enabled)
{
    zoomInButton_->setEnabled(enabled);
    zoomOutButton_->setEnabled(enabled);
    fitButton_->setEnabled(enabled);
    rotateLeftButton_->setEnabled(enabled);
    rotateRightButton_->setEnabled(enabled);
    flipHorizontalButton_->setEnabled(enabled);
    flipVerticalButton_->setEnabled(enabled);
    previousRegionButton_->setEnabled(enabled && !differenceRegions_.isEmpty());
    nextRegionButton_->setEnabled(enabled && !differenceRegions_.isEmpty());
    saveDifferenceButton_->setEnabled(enabled && !differencePreviewImage_.isNull());
    saveDifferenceAction_->setEnabled(enabled && !differencePreviewImage_.isNull());
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
}

bool ImageCompareDialog::canPrint() const
{
    return !busy() && (!leftPreviewImage_.isNull() || !rightPreviewImage_.isNull()
                       || !differencePreviewImage_.isNull());
}

bool ImageCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的图像比较结果。");
        return false;
    }
    printbus::PrintJob job;
    job.title = text("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = transformedPreview(leftPreviewImage_);
    job.rightImage = transformedPreview(rightPreviewImage_);
    job.diffImage = transformedPreview(differencePreviewImage_);
    job.imageSummary = text("左侧：%1\n右侧：%2\n%3")
        .arg(comparedLeftPath_, comparedRightPath_, statusLabel_ ? statusLabel_->text() : QString());
    return printbus::exportPdf(job, path, error);
}

void ImageCompareDialog::printPreview()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成图像比较再进行打印预览。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = transformedPreview(leftPreviewImage_);
    job.rightImage = transformedPreview(rightPreviewImage_);
    job.diffImage = transformedPreview(differencePreviewImage_);
    job.imageSummary = text("左侧：%1\n右侧：%2\n%3")
        .arg(comparedLeftPath_, comparedRightPath_, statusLabel_ ? statusLabel_->text() : QString());
    printbus::preview(this, job);
}

void ImageCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成图像比较再导出 PDF。"));
        return;
    }
    printbus::PrintJob job;
    job.title = text("图像像素比较报告");
    job.suggestedPdfName = QStringLiteral("Compare_Image_Report.pdf");
    job.leftImage = transformedPreview(leftPreviewImage_);
    job.rightImage = transformedPreview(rightPreviewImage_);
    job.diffImage = transformedPreview(differencePreviewImage_);
    job.imageSummary = text("左侧：%1\n右侧：%2\n%3")
        .arg(comparedLeftPath_, comparedRightPath_, statusLabel_ ? statusLabel_->text() : QString());
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("图像比较 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
    }
}

void ImageCompareDialog::saveDifferenceImage()
{
    const QFileInfo leftInfo(comparedLeftPath_);
    QString suggested = leftInfo.dir().filePath(
        leftInfo.completeBaseName() + text("_difference.png"));
    QString path = QFileDialog::getSaveFileName(
        this, text("保存 PNG 差异图"), suggested, text("PNG 图像 (*.png)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".png");
    saveDiffImage(path);
}

void ImageCompareDialog::saveDiffImage(const QString& path)
{
    QString error;
    if (!imagecompare::saveDifferenceImage(path, differencePreviewImage_, &error)) {
        statusLabel_->setText(text("保存差异图失败：") + error);
        QMessageBox::critical(this, text("保存失败"), error);
        return;
    }
    setProperty("imageLastDifferenceSavePath", path);
    statusLabel_->setText(text("PNG 差异图已保存：") + QDir::toNativeSeparators(path));
}
