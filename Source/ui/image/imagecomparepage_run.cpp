#include "imagecomparepage.h"
#include "imageworkbenchlayout.h"

#include "emptystateoverlay.h"
#include "formatutils.h"
#include "imagemetadatapanel.h"
#include "sessionrulesdialog.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>


void ImageComparePage::runAutoAlign()
{
    if (busy()) return;
    const QString lp = leftEdit_->text().trimmed(), rp = rightEdit_->text().trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { QMessageBox::warning(this, i18n::tr("缺少图像"), i18n::tr("请选择左右两个图像文件后再自动对齐。")); return; }
    progressBar_->setValue(0); statusLabel_->setText(i18n::tr("正在计算最佳像素偏移对齐..."));
    const QPointer<ImageComparePage> self(this);
    runner_->startAutoAlign(lp, rp, currentOptions(), [self](bool canceled, bool ok, const QString& err, int ox, int oy, double conf) {
        if (!self) return;
        self->setRunning(false);
        if (canceled) { self->statusLabel_->setText(i18n::tr("已取消自动像素对齐。")); return; }
        if (!ok) { self->statusLabel_->setText(i18n::tr("自动对齐失败：") + err); return; }
        self->offsetXSpin_->setValue(ox); self->offsetYSpin_->setValue(oy);
        self->setProperty("imageLastAutoAlignOffset", QPoint(ox, oy));
        self->statusLabel_->setText((ox == 0 && oy == 0) ? i18n::tr("图像已对齐（偏移 0, 0 px），正在更新比较结果...")
            : i18n::tr("自动对齐完成：偏移 (%1, %2) px（置信度 %3%），正在重新比较...").arg(ox).arg(oy).arg(qRound(conf * 100.0)));
        self->startCompare();
    });
    setRunning(true);
}

void ImageComparePage::startCompare()
{
    if (busy()) return;
    const QString lp = leftEdit_->text().trimmed(), rp = rightEdit_->text().trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { QMessageBox::warning(this, i18n::tr("缺少图像"), i18n::tr("请选择左右两个图像文件。")); return; }
    const bool sameFiles = (lp == comparedLeftPath_ && rp == comparedRightPath_ && !viewport_->leftImage().isNull());
    setProperty("bfcSameFileRecompare", sameFiles);
    setProperty("bfcSavedRegionIdx", sameFiles ? viewport_->currentRegionIndex() : -1);
    comparedLeftPath_ = lp; comparedRightPath_ = rp;
    if (!sameFiles) {
        requestedPageIndex_ = -1;
        differingPages_.clear();
        if (frameBar_) frameBar_->setVisible(false);
        viewport_->clearImages();
        setPreview(false);
    }
    progressBar_->setValue(0);
    statusLabel_->setText(i18n::tr("正在解码并比较图像..."));
    workflowux::setRetryState(startButton_, i18n::tr("重新比较"), false);
    const QPointer<ImageComparePage> self(this);
    runner_->startCompare(lp, rp, currentOptions(),
        [self](int total, int done) { if (self) self->updateProgress(total, done); },
        [self](bool canceled, bool ok, const QString& err, const ImageCompareRunner::ComparePayload& payload) {
            if (!self) return;
            self->setRunning(false);
            if (canceled) self->comparisonCanceled();
            else if (!ok) self->comparisonFailed(err);
            else self->comparisonCompleted(payload);
        });
    setRunning(true);
}

void ImageComparePage::cancelCompare() { if (!busy()) return; runner_->cancel(); cancelButton_->setEnabled(false); cancelAction_->setEnabled(false); statusLabel_->setText(i18n::tr("正在取消图像比较...")); }
void ImageComparePage::updateProgress(int rowsTotal, int rowsProcessed) { progressBar_->setValue(rowsTotal <= 0 ? 0 : qMin(999, rowsProcessed * 1000 / rowsTotal)); statusLabel_->setText(i18n::tr("正在比较像素行：%1 / %2").arg(rowsProcessed).arg(rowsTotal)); }

void ImageComparePage::comparisonCompleted(const ImageCompareRunner::ComparePayload& payload)
{
    const auto& r = payload.result;
    progressBar_->setValue(1000);
    leftMetadata_ = payload.leftMeta; rightMetadata_ = payload.rightMeta;
    if (metadataPanel_) metadataPanel_->setMetadata(leftMetadata_, rightMetadata_, payload.leftCsFallback, payload.rightCsFallback);
    leftMetadataLabel_->setText(i18n::tr("%1 × %2 · %3").arg(r.widthA).arg(r.heightA)
        .arg(formatutils::formatBytes(static_cast<quint64>(qMax<qint64>(0, leftMetadata_.fileSize)), formatutils::ByteUnitStyle::Short)));
    rightMetadataLabel_->setText(i18n::tr("%1 × %2 · %3").arg(r.widthB).arg(r.heightB)
        .arg(formatutils::formatBytes(static_cast<quint64>(qMax<qint64>(0, rightMetadata_.fileSize)), formatutils::ByteUnitStyle::Short)));
    const int effX = (r.widthA > 0 && r.widthB > 0) ? offsetXSpin_->value() : 0;
    const int effY = (r.widthA > 0 && r.widthB > 0) ? offsetYSpin_->value() : 0;
    const QSize fullCanvas(qMax(0, qMax(r.widthA, effX + r.widthB) - r.canvasOriginX),
                           qMax(0, qMax(r.heightA, effY + r.heightB) - r.canvasOriginY));
    comparedPageIndex_ = r.comparedPageIndex; totalPageCount_ = qMax(1, qMax(r.pageCountA, r.pageCountB));
    differingPages_ = r.differingPages;
    updateFrameBar();
    viewport_->setImages(payload.leftPreview, payload.rightPreview, r.differenceImage,
                         QSize(r.widthA, r.heightA), QSize(r.widthB, r.heightB), fullCanvas,
                         QPoint(r.canvasOriginX, r.canvasOriginY), r.differenceRegions,
                         r.differenceRegionBlockWidth, r.regionHeight);
    if (property("bfcSameFileRecompare").toBool()) {
        const int prevIdx = property("bfcSavedRegionIdx").toInt();
        if (prevIdx >= 0 && prevIdx < r.differenceRegions.size()) viewport_->setCurrentRegionIndex(prevIdx);
    }
    setProperty("bfcSameFileRecompare", false);
    if (sizeMismatchBanner_) {
        const bool mm = r.widthA != r.widthB || r.heightA != r.heightB;
        sizeMismatchBanner_->setVisible(mm || r.scaledRightToMatchLeft);
        if (r.scaledRightToMatchLeft) {
            sizeMismatchBanner_->setText(i18n::tr("已启用异尺寸自适应缩放：右侧 B（原 %1×%2）已平滑缩放至左侧 A（%3×%4）对齐对比")
                .arg(r.originalWidthB).arg(r.originalHeightB).arg(r.widthA).arg(r.heightA));
        } else if (mm) {
            sizeMismatchBanner_->setText(i18n::tr("尺寸不一致：A %1×%2 ≠ B %3×%4").arg(r.widthA).arg(r.heightA).arg(r.widthB).arg(r.heightB));
        }
    }
    if (downsampledBanner_) {
        constexpr quint64 kPreviewHintPixelThreshold = 16ull * 1024ull * 1024ull;
        constexpr quint64 kStreamPixelLimit = 64ull * 1024ull * 1024ull;
        const quint64 pxA = static_cast<quint64>(qMax(0, r.widthA)) * static_cast<quint64>(qMax(0, r.heightA));
        const quint64 pxB = static_cast<quint64>(qMax(0, r.widthB)) * static_cast<quint64>(qMax(0, r.heightB));
        const bool streamA = pxA > kStreamPixelLimit;
        const bool streamB = pxB > kStreamPixelLimit;
        setProperty("imageUltraResLeft", streamA);
        setProperty("imageUltraResRight", streamB);
        const bool isUltraRes = (pxA > kPreviewHintPixelThreshold) || (pxB > kPreviewHintPixelThreshold);
        downsampledBanner_->setVisible(isUltraRes);
        if (isUltraRes) {
            const double mpMax = static_cast<double>(qMax(pxA, pxB)) / 1000000.0;
            downsampledBanner_->setText(
                (streamA || streamB)
                    ? i18n::tr("超清流式模式（%1 MP > 64 MP）：全分辨率精确统计已开启，支持 0°/180° 与水平/垂直翻转；单侧 90°/270° 旋转将自动降级保护内存（可用上方工具栏旋转视图）。")
                          .arg(mpMax, 0, 'f', 1)
                    : i18n::tr("超清原图（%1 MP > 16 MP）：画布已自动降采样以保持流畅缩放与低内存，差异像素与统计仍按原始全分辨率精确计算。")
                          .arg(mpMax, 0, 'f', 1));
        }
    }
    if (regionSummaryLabel_) {
        const QString chTag = (channelCombo_ && channelCombo_->currentIndex() > 0)
            ? i18n::tr("\n通道：%1").arg(channelCombo_->currentText()) : QString();
        const QString percTag = (perceptualToggle_ && perceptualToggle_->isChecked())
            ? i18n::tr("\n模式：感知容差") : QString();
        regionSummaryLabel_->setText(i18n::tr("A：%1×%2  B：%3×%4\n差异像素：%5（%6%）\n最大通道差：%7\n差异区域：%8 个%9%10")
            .arg(r.widthA).arg(r.heightA).arg(r.widthB).arg(r.heightB).arg(r.differingPixels)
            .arg(r.totalPixels > 0 ? r.differingPercent : 0.0, 0, 'f', 2).arg(r.maxChannelDifference).arg(r.differenceRegions.size())
            .arg(chTag, percTag));
    }
    if (regionList_) {
        const QSignalBlocker b(regionList_); regionList_->clear();
        const int lim = qMin(r.differenceRegions.size(), 200);
        for (int i = 0; i < lim; ++i) {
            const QRect& rr = r.differenceRegions.at(i);
            regionList_->addItem(i18n::tr("#%1  (%2,%3)  %4×%5").arg(i + 1).arg(rr.x()).arg(rr.y()).arg(rr.width()).arg(rr.height()));
        }
        if (r.differenceRegions.size() > lim) { auto* more = new QListWidgetItem(i18n::tr("... 其余 %1 个区域已省略").arg(r.differenceRegions.size() - lim), regionList_); more->setFlags(Qt::NoItemFlags); }
        if (viewport_->currentRegionIndex() >= 0 && viewport_->currentRegionIndex() < lim) regionList_->setCurrentRow(viewport_->currentRegionIndex());
    }
    viewport_->refreshPreviews(); viewport_->centerCurrentRegion(); setPreview(true);
    setProperty("imageIgnoredPixels", static_cast<qulonglong>(r.ignoredPixels));
    setProperty("imageDifferingPixels", static_cast<qulonglong>(r.differingPixels));
    viewport_->resetPixelInfo();
    const QString bounds = r.differenceBounds.isNull() ? i18n::tr("无") : i18n::tr("(%1,%2) %3×%4").arg(r.differenceBounds.x()).arg(r.differenceBounds.y()).arg(r.differenceBounds.width()).arg(r.differenceBounds.height());
    const QString chExtra = (channelCombo_ && channelCombo_->currentIndex() > 0)
        ? i18n::tr("；%1").arg(channelCombo_->currentText()) : QString();
    const QString percExtra = (perceptualToggle_ && perceptualToggle_->isChecked())
        ? i18n::tr("；感知容差") : QString();
    const QString extra = (r.totalPixels > 0 ? i18n::tr("（%1%）").arg(r.differingPercent, 0, 'f', 2) : QString())
        + chExtra + percExtra
        + (r.ignoredPixels > 0 ? i18n::tr("；已忽略像素 %1").arg(r.ignoredPixels) : QString())
        + (totalPageCount_ > 1 ? i18n::tr("；第 %1/%2 页（共 %3 页差异）").arg(r.comparedPageIndex + 1).arg(totalPageCount_).arg(r.differingPageCount) : QString());
    statusLabel_->setText(i18n::tr("图像比较完成：A %1×%2，B %3×%4；差异像素 %5 / %6%9；最大通道差 %7；差异边界 %8。")
        .arg(r.widthA).arg(r.heightA).arg(r.widthB).arg(r.heightB).arg(r.differingPixels).arg(r.totalPixels).arg(r.maxChannelDifference).arg(bounds, extra));
}

void ImageComparePage::comparisonCanceled() { statusLabel_->setText(i18n::tr("图像比较已取消。")); }
void ImageComparePage::comparisonFailed(const QString& err) { statusLabel_->setText(i18n::tr("图像比较失败：") + err); workflowux::setRetryState(startButton_, i18n::tr("重新比较"), true); }

QString ImageComparePage::measureRegion(const QRect& region)
{
    return viewport_ ? viewport_->measureRegion(region) : QString();
}

void ImageComparePage::setMeasureMode(bool enabled)
{
    if (viewport_) viewport_->setMeasureMode(enabled);
    if (measureToggleButton_ && measureToggleButton_->isChecked() != enabled) {
        const QSignalBlocker b(measureToggleButton_);
        measureToggleButton_->setChecked(enabled);
    }
}

void ImageComparePage::setLoupeEnabled(bool enabled)
{
    if (viewport_) viewport_->setLoupeEnabled(enabled);
    if (loupeToggleButton_ && loupeToggleButton_->isChecked() != enabled) {
        const QSignalBlocker b(loupeToggleButton_);
        loupeToggleButton_->setChecked(enabled);
    }
}

bool ImageComparePage::selectFrame(int zeroBasedIndex)
{
    if (busy() || totalPageCount_ <= 1) return false;
    const int clamped = qBound(0, zeroBasedIndex, totalPageCount_ - 1);
    if (clamped == comparedPageIndex_ && requestedPageIndex_ == clamped) return false;
    requestedPageIndex_ = clamped;
    startCompare();
    return true;
}

bool ImageComparePage::nextDifferingFrame()
{
    if (busy() || differingPages_.isEmpty()) return false;
    int target = differingPages_.first();
    for (int p : std::as_const(differingPages_)) {
        if (p > comparedPageIndex_) { target = p; break; }
    }
    return selectFrame(target);
}

void ImageComparePage::updateFrameBar()
{
    if (!frameBar_) return;
    const bool multi = totalPageCount_ > 1;
    frameBar_->setVisible(multi);
    if (!multi) return;
    if (frameSpin_) {
        const QSignalBlocker b(frameSpin_);
        frameSpin_->setRange(1, totalPageCount_);
        frameSpin_->setValue(qBound(1, comparedPageIndex_ + 1, totalPageCount_));
    }
    if (frameTotalLabel_) {
        frameTotalLabel_->setText(i18n::tr("/ %1 帧").arg(totalPageCount_));
    }
    if (prevFrameButton_) prevFrameButton_->setEnabled(comparedPageIndex_ > 0);
    if (nextFrameButton_) nextFrameButton_->setEnabled(comparedPageIndex_ + 1 < totalPageCount_);
    if (nextDiffFrameButton_) nextDiffFrameButton_->setEnabled(!differingPages_.isEmpty());
    if (frameDiffSummaryLabel_) {
        if (differingPages_.isEmpty()) {
            frameDiffSummaryLabel_->setText(i18n::tr("所有帧完全一致"));
        } else {
            QStringList listed;
            const int cap = qMin(differingPages_.size(), 8);
            for (int i = 0; i < cap; ++i) {
                listed.append(QStringLiteral("#%1").arg(differingPages_.at(i) + 1));
            }
            QString text = i18n::tr("差异帧 (%1)：%2").arg(differingPages_.size()).arg(listed.join(QStringLiteral(", ")));
            if (differingPages_.size() > cap) text += QStringLiteral(" …");
            frameDiffSummaryLabel_->setText(text);
        }
    }
}

void ImageComparePage::updateDiffPaneTitle()
{
    if (!diffTitleLabel_) return;
    const int mode = diffModeCombo_ ? diffModeCombo_->currentIndex() : 0;
    if (mode == 1) {
        diffTitleLabel_->setText(i18n::tr("差异强度热图（冷色：弱差 · 暖色：强差）"));
    } else if (mode == 2) {
        diffTitleLabel_->setText(i18n::tr("像素异或对比（亮色：通道差值）"));
    } else {
        diffTitleLabel_->setText(i18n::tr("差异图（红：显著差异 · 蓝：容差内差异）"));
    }
}

void ImageComparePage::triggerSideTransformRecompare()
{
    notifyInputsChanged();
    if (rulesDialog_ && rulesDialog_->isEditing()) return;
    const bool ultraL = property("imageUltraResLeft").toBool();
    const bool ultraR = property("imageUltraResRight").toBool();
    const int degL = leftRotationCombo_ ? leftRotationCombo_->currentData().toInt() : 0;
    const int degR = rightRotationCombo_ ? rightRotationCombo_->currentData().toInt() : 0;
    const bool badL = ultraL && (degL == 90 || degL == 270);
    const bool badR = ultraR && (degR == 90 || degR == 270);
    if (badL || badR) {
        if (badL && leftRotationCombo_) {
            const QSignalBlocker b(leftRotationCombo_);
            const int prevL = property("imagePrevRotIdxLeft").isValid() ? property("imagePrevRotIdxLeft").toInt() : 0;
            leftRotationCombo_->setCurrentIndex(qBound(0, prevL, leftRotationCombo_->count() - 1));
        }
        if (badR && rightRotationCombo_) {
            const QSignalBlocker b(rightRotationCombo_);
            const int prevR = property("imagePrevRotIdxRight").isValid() ? property("imagePrevRotIdxRight").toInt() : 0;
            rightRotationCombo_->setCurrentIndex(qBound(0, prevR, rightRotationCombo_->count() - 1));
        }
        const QString msg = i18n::tr("超清流式图像（> 64 MP）不支持单侧 90°/270° 像素转置，已自动恢复原旋转角度并保留当前画布（支持 180°/翻转比对，或使用上方视图旋转按钮）。");
        statusLabel_->setText(msg);
        if (downsampledBanner_) {
            downsampledBanner_->setText(msg);
            downsampledBanner_->setVisible(true);
        }
        return;
    }
    if (leftRotationCombo_) setProperty("imagePrevRotIdxLeft", leftRotationCombo_->currentIndex());
    if (rightRotationCombo_) setProperty("imagePrevRotIdxRight", rightRotationCombo_->currentIndex());
    if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) {
        startCompare();
    }
}

void ImageComparePage::setRunning(bool r)
{
    for (QWidget* w : {static_cast<QWidget*>(leftEdit_), static_cast<QWidget*>(rightEdit_), static_cast<QWidget*>(leftButton_),
                       static_cast<QWidget*>(rightButton_), static_cast<QWidget*>(toleranceSpin_), static_cast<QWidget*>(toleranceQuickSlider_),
                       static_cast<QWidget*>(perceptualToggle_), static_cast<QWidget*>(perceptualQuickToggle_),
                       static_cast<QWidget*>(alphaCheck_), static_cast<QWidget*>(ignoreColorCheck_), static_cast<QWidget*>(ignoreColorBtn_),
                       static_cast<QWidget*>(ignoreTolSpin_), static_cast<QWidget*>(offsetXSpin_), static_cast<QWidget*>(offsetYSpin_),
                       static_cast<QWidget*>(diffModeCombo_), static_cast<QWidget*>(channelCombo_), static_cast<QWidget*>(leftRotationCombo_),
                       static_cast<QWidget*>(rightRotationCombo_), static_cast<QWidget*>(leftFlipHCheck_), static_cast<QWidget*>(leftFlipVCheck_),
                       static_cast<QWidget*>(rightFlipHCheck_), static_cast<QWidget*>(rightFlipVCheck_), static_cast<QWidget*>(resetSideTransformsButton_),
                       static_cast<QWidget*>(autoAlignButton_), static_cast<QWidget*>(swapButton_), static_cast<QWidget*>(startButton_)}) {
        if (w) w->setEnabled(!r);
    }
    for (QPushButton* b : std::as_const(offsetNudgeButtons_)) if (b) b->setEnabled(!r);
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, r);
    startAction_->setEnabled(!r); cancelAction_->setEnabled(r);
    leftBrowseAction_->setEnabled(!r); rightBrowseAction_->setEnabled(!r);
    emit busyChanged();
}

void ImageComparePage::setPreview(bool en)
{
    if (emptyOverlay_) emptyOverlay_->setVisible(!en);
    for (QPushButton* b : {zoomInButton_, zoomOutButton_, fitButton_, rotateLeftButton_, rotateRightButton_, flipHorizontalButton_, flipVerticalButton_}) b->setEnabled(en);
    const bool hasReg = en && !viewport_->regions().isEmpty();
    previousRegionButton_->setEnabled(hasReg); nextRegionButton_->setEnabled(hasReg);
    const bool hasDiff = en && !viewport_->diffImage().isNull();
    saveDifferenceButton_->setEnabled(hasDiff); saveDifferenceAction_->setEnabled(hasDiff);
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
}

void ImageComparePage::swapSides()
{
    if (busy()) return;
    const QString l = leftEdit_->text(); leftEdit_->setText(rightEdit_->text()); rightEdit_->setText(l);
    const QString lm = leftMetadataLabel_->text(); leftMetadataLabel_->setText(rightMetadataLabel_->text()); rightMetadataLabel_->setText(lm);
    const int lr = leftRotationCombo_->currentIndex(); const bool lfh = leftFlipHCheck_->isChecked(), lfv = leftFlipVCheck_->isChecked();
    const QSignalBlocker b1(leftRotationCombo_), b2(rightRotationCombo_), b3(leftFlipHCheck_), b4(leftFlipVCheck_), b5(rightFlipHCheck_), b6(rightFlipVCheck_);
    leftRotationCombo_->setCurrentIndex(rightRotationCombo_->currentIndex()); rightRotationCombo_->setCurrentIndex(lr);
    leftFlipHCheck_->setChecked(rightFlipHCheck_->isChecked()); leftFlipVCheck_->setChecked(rightFlipVCheck_->isChecked());
    rightFlipHCheck_->setChecked(lfh); rightFlipVCheck_->setChecked(lfv);
    if (!viewport_->leftImage().isNull() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
}

bool ImageComparePage::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) { if (error) *error = i18n::tr("当前没有可导出的图像比较结果。"); return false; }
    return ImageCompareRunner::exportPdfReport(path, comparedLeftPath_, comparedRightPath_, statusLabel_->text(),
        viewport_->transformedPreview(viewport_->leftImage()), viewport_->transformedPreview(viewport_->rightImage()),
        viewport_->transformedPreview(viewport_->diffImage(), false), error);
}

void ImageComparePage::printPreview()
{
    if (!canPrint()) { statusLabel_->setText(i18n::tr("请先完成图像比较再进行打印预览。")); return; }
    ImageCompareRunner::printPreview(this, comparedLeftPath_, comparedRightPath_, statusLabel_->text(),
        viewport_->transformedPreview(viewport_->leftImage()), viewport_->transformedPreview(viewport_->rightImage()),
        viewport_->transformedPreview(viewport_->diffImage(), false));
}

void ImageComparePage::promptExportPdf()
{
    if (!canPrint()) { statusLabel_->setText(i18n::tr("请先完成图像比较再导出 PDF。")); return; }
    QString saved;
    if (ImageCompareRunner::promptExportPdf(this, comparedLeftPath_, comparedRightPath_, statusLabel_->text(),
            viewport_->transformedPreview(viewport_->leftImage()), viewport_->transformedPreview(viewport_->rightImage()),
            viewport_->transformedPreview(viewport_->diffImage(), false), &saved)) {
        const QString msg = i18n::tr("图像比较 PDF 已保存：") + QDir::toNativeSeparators(saved);
        statusLabel_->setText(msg);
        ToastWidget::showToast(this, msg);
    }
}

void ImageComparePage::saveDifferenceImage()
{
    const QFileInfo li(comparedLeftPath_);
    QString path = QFileDialog::getSaveFileName(this, i18n::tr("保存 PNG 差异图"), li.dir().filePath(li.completeBaseName() + i18n::tr("_difference.png")), i18n::tr("PNG 图像 (*.png)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".png");
    saveDiffImage(path);
}

void ImageComparePage::saveDiffImage(const QString& path)
{
    QString error;
    if (!imagecompare::saveDifferenceImage(path, viewport_->diffImage(), &error)) {
        statusLabel_->setText(i18n::tr("保存差异图失败：") + error); QMessageBox::critical(this, i18n::tr("保存失败"), error); return;
    }
    setProperty("imageLastDifferenceSavePath", path);
    const QString msg = i18n::tr("PNG 差异图已保存：") + QDir::toNativeSeparators(path);
    statusLabel_->setText(msg);
    ToastWidget::showToast(this, msg);
}
