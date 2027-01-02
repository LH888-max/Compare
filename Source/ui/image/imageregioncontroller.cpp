#include "imageregioncontroller.h"

#include "apptheme.h"
#include "apptheme_tokens.h"
#include "i18n.h"
#include "toggleswitch.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

ImageRegionController::ImageRegionController(QObject* parent)
    : QObject(parent)
{
}

QWidget* ImageRegionController::createSidebarWidget(QWidget* parent)
{
    auto* box = new QWidget(parent);
    box->setObjectName(QStringLiteral("imageRegionControlSection"));
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(0, 4, 0, 0);
    lay->setSpacing(5);

    auto* divider = new QFrame(box);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Plain);
    lay->addWidget(divider);

    auto* header = new QLabel(i18n::tr("区域与异尺寸"), box);
    header->setProperty("paneHeader", true);
    lay->addWidget(header);

    scaleToFitToggle_ = new ToggleSwitch(i18n::tr("异尺寸缩放对齐"), box);
    scaleToFitToggle_->setObjectName(QStringLiteral("imageScaleToFitToggle"));
    scaleToFitToggle_->setToolTip(i18n::tr("当左右图像分辨率不一致时，自动将右侧 B 平滑缩放至左侧 A 尺寸后逐像素对比"));
    connect(scaleToFitToggle_, &QCheckBox::toggled, this, [this](bool checked) {
        setScaleToFitMismatch(checked, true);
    });
    lay->addWidget(scaleToFitToggle_);

    auto* btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(0, 0, 0, 0);
    btnRow->setSpacing(4);

    setRoiBtn_ = new QPushButton(i18n::tr("仅比选区"), box);
    setRoiBtn_->setObjectName(QStringLiteral("imageSetRoiButton"));
    setRoiBtn_->setProperty("compactAction", true);
    setRoiBtn_->setToolTip(i18n::tr("仅比较选中区域：将当前框选区域设为唯一对比范围；如尚未框选，将在画布上框选后自动生效"));
    connect(setRoiBtn_, &QPushButton::clicked, this, [this]() {
        const QRect measured = measuredRectProvider_ ? measuredRectProvider_() : QRect();
        if (measured.isValid() && !measured.isEmpty()) {
            pendingDragAction_ = PendingDragAction::None;
            setRoi(measured, true);
        } else {
            pendingDragAction_ = PendingDragAction::SetRoi;
            if (enableMeasureModeHandler_) enableMeasureModeHandler_(true);
            const QString msg = i18n::tr("请在画布上拖动框选要对比的区域（按 Esc 取消）");
            emit pendingDragHintChanged(msg);
            emit statusHint(msg);
        }
    });

    addMaskBtn_ = new QPushButton(i18n::tr("忽略遮罩"), box);
    addMaskBtn_->setObjectName(QStringLiteral("imageAddIgnoreMaskButton"));
    addMaskBtn_->setProperty("compactAction", true);
    addMaskBtn_->setToolTip(i18n::tr("添加忽略遮罩（时间戳/水印等）：如尚未框选，将在画布上框选后自动添加"));
    connect(addMaskBtn_, &QPushButton::clicked, this, [this]() {
        const QRect measured = measuredRectProvider_ ? measuredRectProvider_() : QRect();
        if (measured.isValid() && !measured.isEmpty()) {
            pendingDragAction_ = PendingDragAction::None;
            addIgnoreMask(measured, true);
        } else {
            pendingDragAction_ = PendingDragAction::AddIgnoreMask;
            if (enableMeasureModeHandler_) enableMeasureModeHandler_(true);
            const QString msg = i18n::tr("请在画布上拖动框选要忽略的遮罩区域（按 Esc 取消）");
            emit pendingDragHintChanged(msg);
            emit statusHint(msg);
        }
    });

    btnRow->addWidget(setRoiBtn_, 1);
    btnRow->addWidget(addMaskBtn_, 1);
    lay->addLayout(btnRow);

    clearRegionsBtn_ = new QPushButton(i18n::tr("清除区域与遮罩"), box);
    clearRegionsBtn_->setObjectName(QStringLiteral("imageClearRegionsButton"));
    clearRegionsBtn_->setProperty("compactAction", true);
    clearRegionsBtn_->setEnabled(false);
    clearRegionsBtn_->setVisible(false);
    connect(clearRegionsBtn_, &QPushButton::clicked, this, [this]() {
        pendingDragAction_ = PendingDragAction::None;
        clearRegions(true);
    });
    lay->addWidget(clearRegionsBtn_);

    regionItemsHost_ = new QWidget(box);
    regionItemsHost_->setObjectName(QStringLiteral("imageRegionItemsList"));
    auto* itemsLay = new QVBoxLayout(regionItemsHost_);
    itemsLay->setContentsMargins(0, 0, 0, 0);
    itemsLay->setSpacing(3);
    regionItemsHost_->setVisible(false);
    lay->addWidget(regionItemsHost_);

    summaryLabel_ = new QLabel(box);
    summaryLabel_->setObjectName(QStringLiteral("imageRegionFilterSummary"));
    summaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    summaryLabel_->setWordWrap(true);
    lay->addWidget(summaryLabel_);

    updateSummaryUi();
    return box;
}

void ImageRegionController::applyToOptions(imagecompare::ImageCompareOptions* options) const
{
    if (!options) return;
    options->roiRect = roiRect_;
    options->ignoreMasks = ignoreMasks_;
    options->scaleToFitMismatch = scaleToFitMismatch_;
}

void ImageRegionController::setRoi(const QRect& rect, bool emitRecompare)
{
    const QRect norm = rect.normalized();
    roiRect_ = (norm.isValid() && !norm.isEmpty()) ? norm : QRect();
    pendingDragAction_ = PendingDragAction::None;
    emit pendingDragHintChanged(QString());
    updateSummaryUi();
    emit regionConfigChanged(emitRecompare);
}

void ImageRegionController::clearRoi(bool emitRecompare)
{
    if (roiRect_.isEmpty()) return;
    roiRect_ = QRect();
    updateSummaryUi();
    emit regionConfigChanged(emitRecompare);
}

void ImageRegionController::addIgnoreMask(const QRect& rect, bool emitRecompare)
{
    const QRect norm = rect.normalized();
    if (!norm.isValid() || norm.isEmpty()) return;
    if (ignoreMasks_.size() >= 32) {
        emit statusHint(i18n::tr("忽略遮罩数量已达 32 处上限，请先清除后再添加。"));
        return;
    }
    ignoreMasks_.append(norm);
    pendingDragAction_ = PendingDragAction::None;
    emit pendingDragHintChanged(QString());
    updateSummaryUi();
    emit regionConfigChanged(emitRecompare);
}

void ImageRegionController::removeIgnoreMask(int index, bool emitRecompare)
{
    if (index < 0 || index >= ignoreMasks_.size()) return;
    ignoreMasks_.removeAt(index);
    updateSummaryUi();
    emit regionConfigChanged(emitRecompare);
}

void ImageRegionController::clearRegions(bool emitRecompare)
{
    const bool had = hasAnyRegionFilter();
    roiRect_ = QRect();
    ignoreMasks_.clear();
    pendingDragAction_ = PendingDragAction::None;
    emit pendingDragHintChanged(QString());
    updateSummaryUi();
    if (had) {
        emit regionConfigChanged(emitRecompare);
    }
}

void ImageRegionController::cancelPendingDrag()
{
    if (pendingDragAction_ == PendingDragAction::None) return;
    pendingDragAction_ = PendingDragAction::None;
    if (enableMeasureModeHandler_) enableMeasureModeHandler_(false);
    emit pendingDragHintChanged(QString());
}

void ImageRegionController::setScaleToFitMismatch(bool enabled, bool emitRecompare)
{
    if (scaleToFitMismatch_ == enabled) return;
    scaleToFitMismatch_ = enabled;
    if (scaleToFitToggle_ && scaleToFitToggle_->isChecked() != enabled) {
        const QSignalBlocker b(scaleToFitToggle_);
        scaleToFitToggle_->setChecked(enabled);
    }
    updateSummaryUi();
    emit regionConfigChanged(emitRecompare);
}

void ImageRegionController::onViewportRegionDragged(const QRect& rect)
{
    if (pendingDragAction_ == PendingDragAction::None || !rect.isValid() || rect.isEmpty()) {
        return;
    }
    const PendingDragAction action = pendingDragAction_;
    pendingDragAction_ = PendingDragAction::None;
    emit pendingDragHintChanged(QString());
    if (enableMeasureModeHandler_) enableMeasureModeHandler_(false);
    if (action == PendingDragAction::SetRoi) {
        setRoi(rect, true);
    } else if (action == PendingDragAction::AddIgnoreMask) {
        addIgnoreMask(rect, true);
    }
}

void ImageRegionController::setBusy(bool busy)
{
    if (scaleToFitToggle_) scaleToFitToggle_->setEnabled(!busy);
    if (setRoiBtn_) setRoiBtn_->setEnabled(!busy);
    if (addMaskBtn_) addMaskBtn_->setEnabled(!busy);
    if (clearRegionsBtn_) clearRegionsBtn_->setEnabled(!busy && hasAnyRegionFilter());
}

void ImageRegionController::rebuildRegionItemsList()
{
    if (!regionItemsHost_) return;
    auto* lay = qobject_cast<QVBoxLayout*>(regionItemsHost_->layout());
    if (!lay) return;
    while (std::unique_ptr<QLayoutItem> item{lay->takeAt(0)}) {
        if (QWidget* w = item->widget()) w->deleteLater();
    }
    const auto addChip = [&](const QString& labelText, const QString& delTip, std::function<void()> onDelete) {
        auto* row = new QWidget(regionItemsHost_);
        auto* rl = new QHBoxLayout(row);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->setSpacing(4);
        auto* lbl = new QLabel(labelText, row);
        lbl->setProperty("role", QStringLiteral("mutedHint"));
        lbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        lbl->setToolTip(labelText);
        auto* del = new QToolButton(row);
        del->setAutoRaise(true);
        del->setProperty("compactAction", true);
        del->setIcon(apptheme::icon(apptheme::IconId::Cancel));
        del->setIconSize(QSize(11, 11));
        del->setToolTip(delTip);
        del->setAccessibleName(delTip);
        connect(del, &QToolButton::clicked, this, [onDelete = std::move(onDelete)]() { onDelete(); });
        rl->addWidget(lbl, 1);
        rl->addWidget(del);
        lay->addWidget(row);
    };
    if (!roiRect_.isEmpty()) {
        addChip(i18n::tr("选区 (%1,%2) %3×%4")
                    .arg(roiRect_.x()).arg(roiRect_.y()).arg(roiRect_.width()).arg(roiRect_.height()),
                i18n::tr("移除选区限制"),
                [this]() { clearRoi(true); });
    }
    for (int i = 0; i < ignoreMasks_.size(); ++i) {
        const QRect& m = ignoreMasks_.at(i);
        addChip(i18n::tr("遮罩 #%1 (%2,%3) %4×%5")
                    .arg(i + 1).arg(m.x()).arg(m.y()).arg(m.width()).arg(m.height()),
                i18n::tr("删除忽略遮罩 #%1").arg(i + 1),
                [this, i]() { removeIgnoreMask(i, true); });
    }
    regionItemsHost_->setVisible(hasAnyRegionFilter());
}

void ImageRegionController::updateSummaryUi()
{
    const bool hasFilter = hasAnyRegionFilter();
    if (clearRegionsBtn_) {
        clearRegionsBtn_->setEnabled(hasFilter);
        clearRegionsBtn_->setVisible(hasFilter);
    }
    rebuildRegionItemsList();
    if (!summaryLabel_) return;
    QStringList parts;
    if (!roiRect_.isEmpty()) {
        parts << i18n::tr("仅对比 (%1,%2) %3×%4")
                     .arg(roiRect_.x()).arg(roiRect_.y())
                     .arg(roiRect_.width()).arg(roiRect_.height());
    }
    if (!ignoreMasks_.isEmpty()) {
        parts << i18n::tr("忽略遮罩 %1 处").arg(ignoreMasks_.size());
    }
    if (scaleToFitMismatch_) {
        parts << i18n::tr("异尺寸缩放已开启");
    }
    summaryLabel_->setText(parts.isEmpty() ? i18n::tr("当前：全图对比") : parts.join(QStringLiteral("\n")));
}

void ImageRegionController::paintOverlays(QPainter* painter,
                                          const QSizeF& dispSize,
                                          const QSize& transFull,
                                          const QPoint& paneOriginInCanvas,
                                          const std::function<QRect(const QRect&)>& transformRegion,
                                          bool dark) const
{
    if (!painter || dispSize.isEmpty() || transFull.isEmpty() || !transformRegion) return;
    const auto toDispRect = [&](const QRect& imgRect) -> QRectF {
        const QRect reg = transformRegion(imgRect.translated(-paneOriginInCanvas));
        if (reg.isEmpty()) return QRectF();
        QRectF box(reg.x() * dispSize.width() / transFull.width(),
                   reg.y() * dispSize.height() / transFull.height(),
                   qMax(2.0, reg.width() * dispSize.width() / transFull.width()),
                   qMax(2.0, reg.height() * dispSize.height() / transFull.height()));
        return box.intersected(QRectF(0.0, 0.0, dispSize.width(), dispSize.height()));
    };

    const apptheme::Tokens tk = apptheme::tokens(dark);
    if (!roiRect_.isEmpty()) {
        const QRectF roiBox = toDispRect(roiRect_);
        if (roiBox.width() >= 1.0 && roiBox.height() >= 1.0) {
            painter->save();
            // Dim outside ROI
            const QColor dim(0, 0, 0, dark ? 115 : 80);
            const QRectF full(0.0, 0.0, dispSize.width(), dispSize.height());
            painter->fillRect(QRectF(full.left(), full.top(), full.width(), roiBox.top() - full.top()), dim);
            painter->fillRect(QRectF(full.left(), roiBox.bottom(), full.width(), full.bottom() - roiBox.bottom()), dim);
            painter->fillRect(QRectF(full.left(), roiBox.top(), roiBox.left() - full.left(), roiBox.height()), dim);
            painter->fillRect(QRectF(roiBox.right(), roiBox.top(), full.right() - roiBox.right(), roiBox.height()), dim);
            painter->setPen(QPen(tk.accent, 2.0, Qt::SolidLine));
            painter->drawRect(roiBox.adjusted(0.5, 0.5, -0.5, -0.5));
            painter->restore();
        }
    }

    if (!ignoreMasks_.isEmpty()) {
        painter->save();
        QColor fill = tk.warning;
        fill.setAlpha(dark ? 54 : 42);
        const QBrush hatch = apptheme::missingHatchBrush(dark);
        const QPen pen(tk.warning, 1.5, Qt::DashLine);
        for (const QRect& m : ignoreMasks_) {
            const QRectF mBox = toDispRect(m);
            if (mBox.width() >= 1.0 && mBox.height() >= 1.0) {
                painter->fillRect(mBox, fill);
                painter->fillRect(mBox, hatch);
                painter->setPen(pen);
                painter->drawRect(mBox.adjusted(0.5, 0.5, -0.5, -0.5));
            }
        }
        painter->restore();
    }
}
