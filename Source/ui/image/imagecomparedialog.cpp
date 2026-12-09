#include "imagecomparedialog.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "formatregistry.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTransform>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

void drawCheckerboard(QPainter* painter, const QRect& rect, bool dark)
{
    const QColor c1 = dark ? QColor(39, 43, 53) : QColor(241, 245, 249);
    const QColor c2 = dark ? QColor(30, 34, 43) : QColor(226, 232, 240);
    const int tile = 8;
    painter->fillRect(rect, c1);
    for (int y = rect.top(); y <= rect.bottom(); y += tile) {
        const int row = (y - rect.top()) / tile;
        for (int x = rect.left(); x <= rect.right(); x += tile) {
            const int col = (x - rect.left()) / tile;
            if (((row + col) & 1) != 0) {
                painter->fillRect(
                    QRect(x, y,
                          qMin(tile, rect.right() - x + 1),
                          qMin(tile, rect.bottom() - y + 1)),
                    c2);
            }
        }
    }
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

QWidget* imagePane(const QString& title,
                   QLabel* label,
                   QScrollArea* scroll,
                   QWidget* parent)
{
    QFrame* pane = new QFrame(parent);
    pane->setProperty("surfacePane", true);
    QVBoxLayout* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(4);
    QLabel* header = new QLabel(title, pane);
    header->setProperty("paneHeader", true);
    scroll->setWidgetResizable(false);
    scroll->setAlignment(Qt::AlignCenter);
    label->setAlignment(Qt::AlignCenter);
    label->resize(280, 280);
    scroll->setWidget(label);
    layout->addWidget(header);
    layout->addWidget(scroll);
    return pane;
}

} // namespace

class ImageBlendCanvas : public QWidget {
public:
    explicit ImageBlendCanvas(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("imageInteractiveCanvas"));
        setMinimumSize(240, 180);
        setMouseTracking(true);
    }

    void setImages(const QImage& left, const QImage& right)
    {
        left_ = left;
        right_ = right;
        update();
    }

    void setZoom(bool fit, int percent)
    {
        fitToWindow_ = fit;
        zoomPercent_ = qBound(25, percent, 800);
        if (fitToWindow_) panOffset_ = QPoint(0, 0);
        update();
    }

    void setRightOffset(const QPoint& offset)
    {
        if (rightOffset_ == offset) return;
        rightOffset_ = offset;
        update();
    }

    void setZoomStepHandler(const std::function<void(int)>& handler)
    {
        zoomStep_ = handler;
    }

    void setMode(int mode)
    {
        mode_ = mode;
        setCursor(mode_ == 1 ? Qt::SplitHCursor : Qt::ArrowCursor);
        update();
    }

    void setRatio(int percent)
    {
        const int clamped = qBound(mode_ == 1 ? 5 : 0, percent, mode_ == 1 ? 95 : 100);
        if (ratio_ == clamped) return;
        ratio_ = clamped;
        update();
    }

    int ratio() const { return ratio_; }

    void setRatioChangedHandler(const std::function<void(int)>& handler)
    {
        ratioChanged_ = handler;
    }

    void setHoverHandler(const std::function<void(const QPoint&, const QSize&)>& handler)
    {
        hoverChanged_ = handler;
    }

    void setLeaveHandler(const std::function<void()>& handler)
    {
        hoverLeft_ = handler;
    }

protected:
    void wheelEvent(QWheelEvent* event) override
    {
        if (event->modifiers().testFlag(Qt::ControlModifier) && zoomStep_) {
            const int dy = event->angleDelta().y();
            if (dy != 0) {
                zoomStep_(dy > 0 ? 1 : -1);
                event->accept();
                return;
            }
        }
        QWidget::wheelEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            const QRect splitRef = canvasRect_.isValid() ? canvasRect_ : targetRect_;
            if (mode_ == 1 && splitRef.width() > 0) {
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
            if (mode_ == 1) {
                dragging_ = true;
                updateSplitFromX(qRound(event->position().x()));
                event->accept();
                return;
            }
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (panning_) {
            const QPoint cur = event->position().toPoint();
            panOffset_ += (cur - panStart_);
            panStart_ = cur;
            update();
            event->accept();
            return;
        }
        if (mode_ == 1 && dragging_) {
            updateSplitFromX(qRound(event->position().x()));
            event->accept();
            return;
        }
        emitHoverAt(event->position().toPoint());
        QWidget::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        if (hoverLeft_) hoverLeft_();
        QWidget::leaveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (panning_ && event->button() == Qt::LeftButton) {
            panning_ = false;
            setCursor(mode_ == 1 ? Qt::SplitHCursor : Qt::ArrowCursor);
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

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
        const apptheme::Tokens tk = apptheme::tokens(dark);
        painter.fillRect(rect(), tk.sunken);

        if (left_.isNull() && right_.isNull()) {
            painter.setPen(tk.textMuted);
            painter.drawText(rect(), Qt::AlignCenter, text("比较后可在此使用卷帘滑块或洋葱皮叠加对比"));
            return;
        }

        const QSize baseSize = !left_.isNull() ? left_.size() : right_.size();
        const QSize avail = size() - QSize(24, 24);
        if (avail.width() <= 0 || avail.height() <= 0 || baseSize.isEmpty()) return;
        const QSize scaled = fitToWindow_
            ? baseSize.scaled(avail, Qt::KeepAspectRatio)
            : QSize(qMax(1, baseSize.width() * zoomPercent_ / 100),
                    qMax(1, baseSize.height() * zoomPercent_ / 100));
        targetRect_ = QRect(
            (width() - scaled.width()) / 2 + panOffset_.x(),
            (height() - scaled.height()) / 2 + panOffset_.y(),
            scaled.width(),
            scaled.height());
        const double scaleX = static_cast<double>(targetRect_.width()) / baseSize.width();
        const double scaleY = static_cast<double>(targetRect_.height()) / baseSize.height();
        const QRect rightRect = targetRect_.translated(
            qRound(rightOffset_.x() * scaleX), qRound(rightOffset_.y() * scaleY));
        canvasRect_ = (!left_.isNull() && !right_.isNull())
            ? targetRect_.united(rightRect)
            : (!left_.isNull() ? targetRect_ : rightRect);

        drawCheckerboard(&painter, canvasRect_, dark);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

        if (mode_ == 1) {
            const int splitX = canvasRect_.left() + canvasRect_.width() * ratio_ / 100;
            if (!left_.isNull()) {
                painter.save();
                painter.setClipRect(QRect(canvasRect_.left(), canvasRect_.top(),
                                          splitX - canvasRect_.left(), canvasRect_.height()));
                painter.drawImage(targetRect_, left_);
                painter.restore();
            }
            if (!right_.isNull()) {
                painter.save();
                painter.setClipRect(QRect(splitX, canvasRect_.top(),
                                          canvasRect_.right() - splitX + 1, canvasRect_.height()));
                painter.drawImage(rightRect, right_);
                painter.restore();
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

            const auto drawBadge = [&](const QRect& r, const QString& label) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(15, 23, 42, 175));
                painter.drawRoundedRect(r, 4, 4);
                painter.setPen(Qt::white);
                painter.drawText(r, Qt::AlignCenter, label);
            };
            drawBadge(QRect(canvasRect_.left() + 8, canvasRect_.top() + 8, 26, 18),
                      QStringLiteral("A"));
            drawBadge(QRect(canvasRect_.right() - 34, canvasRect_.top() + 8, 26, 18),
                      QStringLiteral("B"));
        } else {
            if (!left_.isNull()) {
                painter.drawImage(targetRect_, left_);
            }
            if (!right_.isNull()) {
                painter.save();
                painter.setOpacity(static_cast<qreal>(ratio_) / 100.0);
                painter.drawImage(rightRect, right_);
                painter.restore();
            }
        }
        painter.setPen(tk.border);
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(canvasRect_);
    }

private:
    void updateSplitFromX(int x)
    {
        const QRect splitRef = canvasRect_.isValid() ? canvasRect_ : targetRect_;
        if (splitRef.width() <= 0) return;
        const int pct = qBound(5, (x - splitRef.left()) * 100 / splitRef.width(), 95);
        if (pct == ratio_) return;
        ratio_ = pct;
        if (ratioChanged_) ratioChanged_(ratio_);
        update();
    }

    void emitHoverAt(const QPoint& pos)
    {
        if (!hoverChanged_ || targetRect_.width() <= 0 || targetRect_.height() <= 0) {
            return;
        }
        if (!targetRect_.contains(pos)) {
            if (hoverLeft_) hoverLeft_();
            return;
        }
        const QSize baseSize = !left_.isNull() ? left_.size() : right_.size();
        if (baseSize.isEmpty()) return;
        const int tx = qBound(0,
            (pos.x() - targetRect_.left()) * baseSize.width() / targetRect_.width(),
            baseSize.width() - 1);
        const int ty = qBound(0,
            (pos.y() - targetRect_.top()) * baseSize.height() / targetRect_.height(),
            baseSize.height() - 1);
        hoverChanged_(QPoint(tx, ty), baseSize);
    }

    QImage left_;
    QImage right_;
    QRect targetRect_;
    QRect canvasRect_;
    std::function<void(int)> ratioChanged_;
    std::function<void(const QPoint&, const QSize&)> hoverChanged_;
    std::function<void()> hoverLeft_;
    std::function<void(int)> zoomStep_;
    int mode_ = 1;
    int ratio_ = 50;
    bool dragging_ = false;
    bool panning_ = false;
    bool fitToWindow_ = true;
    int zoomPercent_ = 100;
    QPoint panStart_;
    QPoint panOffset_;
    QPoint rightOffset_;
};

ImageCompareDialog::ImageCompareDialog(const QString& leftPath,
                                       const QString& rightPath,
                                       QWidget* parent,
                                       const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      toleranceSpin_(new QSpinBox(this)),
      alphaCheck_(new QCheckBox(text("比较 Alpha 通道"), this)),
      startButton_(new QPushButton(text("开始图像比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      leftMetadataLabel_(new QLabel(text("等待比较"), this)),
      rightMetadataLabel_(new QLabel(text("等待比较"), this)),
      leftImageLabel_(new QLabel(this)),
      rightImageLabel_(new QLabel(this)),
      differenceImageLabel_(new QLabel(this)),
      leftScroll_(new QScrollArea(this)),
      rightScroll_(new QScrollArea(this)),
      differenceScroll_(new QScrollArea(this)),
      zoomInButton_(new QPushButton(text("放大"), this)),
      zoomOutButton_(new QPushButton(text("缩小"), this)),
      fitButton_(new QPushButton(text("适应"), this)),
      rotateLeftButton_(new QPushButton(text("左转"), this)),
      rotateRightButton_(new QPushButton(text("右转"), this)),
      flipHorizontalButton_(new QPushButton(text("横翻"), this)),
      flipVerticalButton_(new QPushButton(text("纵翻"), this)),
      previousRegionButton_(new QPushButton(text("上一区域"), this)),
      nextRegionButton_(new QPushButton(text("下一区域"), this)),
      saveDifferenceButton_(new QPushButton(text("保存差异图..."), this)),
      swapButton_(new QPushButton(text("交换"), this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧图像..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧图像..."), this)),
      saveDifferenceAction_(new QAction(text("保存差异图..."), this)),
      printPreviewAction_(new QAction(text("打印预览..."), this)),
      exportPdfAction_(new QAction(text("导出 PDF..."), this)),
      regionStateLabel_(new QLabel(this)),
      previewStateLabel_(new QLabel(this)),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      currentRegionIndex_(-1),
      differenceRegionBlockWidth_(0),
      differenceRegionBlockHeight_(0),
      zoomPercent_(100),
      rotationDegrees_(0),
      fitToWindow_(true),
      flipHorizontal_(false),
      flipVertical_(false),
      restoring_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个图像文件。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    connect(startAction_, &QAction::triggered, this, &ImageCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &ImageCompareDialog::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &ImageCompareDialog::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &ImageCompareDialog::browseRight);
    connect(saveDifferenceAction_, &QAction::triggered, saveDifferenceButton_, &QPushButton::click);
    printPreviewAction_->setObjectName(QStringLiteral("imagePrintPreviewAction"));
    exportPdfAction_->setObjectName(QStringLiteral("imageExportPdfAction"));
    connect(printPreviewAction_, &QAction::triggered, this, &ImageCompareDialog::printPreview);
    connect(exportPdfAction_, &QAction::triggered, this, &ImageCompareDialog::promptExportPdf);
    qRegisterMetaType<imagecompare::ImageCompareResult>(
        "imagecompare::ImageCompareResult");
    setWindowTitle(text("图像像素比较"));
    resize(1280, 760);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("imageLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("imageRightPath"));
    leftButton_->setObjectName(QStringLiteral("imageLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("imageRightBrowse"));
    toleranceSpin_->setObjectName(QStringLiteral("imageTolerance"));
    alphaCheck_->setObjectName(QStringLiteral("imageCompareAlpha"));
    startButton_->setObjectName(QStringLiteral("imageStartButton"));
    cancelButton_->setObjectName(QStringLiteral("imageCancelButton"));
    progressBar_->setObjectName(QStringLiteral("imageProgress"));
    statusLabel_->setObjectName(QStringLiteral("imageStatus"));
    leftMetadataLabel_->setObjectName(QStringLiteral("imageLeftMetadata"));
    rightMetadataLabel_->setObjectName(QStringLiteral("imageRightMetadata"));
    leftImageLabel_->setObjectName(QStringLiteral("imageLeftPreview"));
    rightImageLabel_->setObjectName(QStringLiteral("imageRightPreview"));
    differenceImageLabel_->setObjectName(QStringLiteral("imageDifferencePreview"));
    leftImageLabel_->setAccessibleName(text("左侧图像预览"));
    rightImageLabel_->setAccessibleName(text("右侧图像预览"));
    differenceImageLabel_->setAccessibleName(text("原始差异图预览"));
    leftScroll_->setObjectName(QStringLiteral("imageLeftScroll"));
    rightScroll_->setObjectName(QStringLiteral("imageRightScroll"));
    differenceScroll_->setObjectName(QStringLiteral("imageDifferenceScroll"));
    zoomInButton_->setObjectName(QStringLiteral("imageZoomIn"));
    zoomOutButton_->setObjectName(QStringLiteral("imageZoomOut"));
    fitButton_->setObjectName(QStringLiteral("imageFit"));
    rotateLeftButton_->setObjectName(QStringLiteral("imageRotateLeft"));
    rotateRightButton_->setObjectName(QStringLiteral("imageRotateRight"));
    flipHorizontalButton_->setObjectName(QStringLiteral("imageFlipHorizontal"));
    flipVerticalButton_->setObjectName(QStringLiteral("imageFlipVertical"));
    previousRegionButton_->setObjectName(QStringLiteral("imagePreviousRegion"));
    nextRegionButton_->setObjectName(QStringLiteral("imageNextRegion"));
    saveDifferenceButton_->setObjectName(QStringLiteral("imageSaveDifference"));
    swapButton_->setObjectName(QStringLiteral("imageSwap"));
    regionStateLabel_->setObjectName(QStringLiteral("imageRegionState"));
    previewStateLabel_->setObjectName(QStringLiteral("imagePreviewState"));
    const QList<QPushButton*> previewButtons = {
        zoomOutButton_, zoomInButton_, fitButton_, rotateLeftButton_,
        rotateRightButton_, flipHorizontalButton_, flipVerticalButton_
    };
    for (QPushButton* button : previewButtons) {
        button->setProperty("compactAction", true);
        button->setMinimumWidth(64);
    }
    fitButton_->setToolTip(text("适应窗口"));
    rotateLeftButton_->setToolTip(text("向左旋转 90°"));
    rotateRightButton_->setToolTip(text("向右旋转 90°"));
    flipHorizontalButton_->setToolTip(text("水平翻转"));
    flipVerticalButton_->setToolTip(text("垂直翻转"));
    previousRegionButton_->setToolTip(text("循环定位到上一个差异区域"));
    nextRegionButton_->setToolTip(text("循环定位到下一个差异区域"));
    saveDifferenceButton_->setToolTip(text("保存未叠加导航框的 PNG 差异图"));
    previousRegionButton_->setProperty("compactAction", true);
    nextRegionButton_->setProperty("compactAction", true);
    saveDifferenceButton_->setProperty("compactAction", true);
    swapButton_->setProperty("compactAction", true);
    previousRegionButton_->setMinimumWidth(76);
    nextRegionButton_->setMinimumWidth(76);
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);

    toleranceSpin_->setRange(0, 255);
    toleranceSpin_->setValue(0);
    toleranceSpin_->setSuffix(text(" / 255"));
    alphaCheck_->setChecked(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    differenceImageLabel_->setStyleSheet(QString());

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("左侧 A"), this);
    QLabel* rightPathLabel = new QLabel(text("右侧 B"), this);
    leftPathLabel->setObjectName(QStringLiteral("imageLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("imageRightPathSideBadge"));
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧图像路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧图像路径"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightPathLabel, 0, 3);
    paths->addWidget(rightEdit_, 0, 4);
    paths->addWidget(rightButton_, 0, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    QHBoxLayout* metadata = new QHBoxLayout;
    metadata->setContentsMargins(0, 0, 0, 0);
    metadata->setSpacing(12);
    metadata->addWidget(leftMetadataLabel_, 1);
    metadata->addWidget(rightMetadataLabel_, 1);
    QWidget* imageMetadataRow = new QWidget(this);
    imageMetadataRow->setObjectName(QStringLiteral("imageMetadataRow"));
    imageMetadataRow->setLayout(metadata);

    QToolButton* advancedButton = new QToolButton(this);
    advancedButton->setObjectName(QStringLiteral("imageAdvancedToggle"));
    advancedButton->setText(text("比较规则"));
    advancedButton->setProperty("sectionToggle", true);
    advancedButton->setCheckable(true);
    advancedButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedButton->setArrowType(Qt::RightArrow);

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("imageCommandBar"), this);
    QPushButton* differenceModeButton = new QPushButton(text("差异图"), this);
    differenceModeButton->setObjectName(QStringLiteral("imageDifferenceMode"));
    differenceModeButton->setCheckable(true);
    differenceModeButton->setChecked(true);
    differenceModeButton->setProperty("filterPill", true);
    splitModeButton_ = new QPushButton(text("卷帘"), this);
    splitModeButton_->setObjectName(QStringLiteral("imageSplitMode"));
    splitModeButton_->setCheckable(true);
    splitModeButton_->setProperty("filterPill", true);
    splitModeButton_->setToolTip(text("卷帘滑块对比：左右拖动分隔线实时对比原图 A 与 B"));
    onionModeButton_ = new QPushButton(text("洋葱皮"), this);
    onionModeButton_->setObjectName(QStringLiteral("imageOnionMode"));
    onionModeButton_->setCheckable(true);
    onionModeButton_->setProperty("filterPill", true);
    onionModeButton_->setToolTip(text("洋葱皮叠透对比：调节透明度叠加查看像素偏差"));
    QButtonGroup* viewModeGroup = new QButtonGroup(this);
    viewModeGroup->setExclusive(true);
    viewModeGroup->addButton(differenceModeButton, 0);
    viewModeGroup->addButton(splitModeButton_, 1);
    viewModeGroup->addButton(onionModeButton_, 2);
    connect(viewModeGroup, &QButtonGroup::idClicked, this, &ImageCompareDialog::setViewMode);
    controls->addButton(differenceModeButton, ResponsiveCommandBar::Essential);
    controls->addButton(splitModeButton_, ResponsiveCommandBar::Essential);
    controls->addButton(onionModeButton_, ResponsiveCommandBar::Essential);
    controls->addButton(advancedButton, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addButton(swapButton_, ResponsiveCommandBar::Essential, text("交换"));
    startButton_->setText(text("重新比较"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedRoot = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedRoot->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedRoot->setSpacing(4);
    QHBoxLayout* sessionAdvancedLayout = new QHBoxLayout;
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(6);
    ignoreColorCheck_ = new QCheckBox(text("忽略颜色"), sessionAdvancedRow);
    ignoreColorCheck_->setObjectName(QStringLiteral("imageIgnoreColorCheck"));
    ignoreColorCheck_->setToolTip(text("忽略匹配指定颜色的像素，不计入差异统计与差异区域"));
    ignoreColorBtn_ = new QPushButton(sessionAdvancedRow);
    ignoreColorBtn_->setObjectName(QStringLiteral("imageIgnoreColorButton"));
    ignoreColorBtn_->setProperty("compactAction", true);
    ignoreColorBtn_->setToolTip(text("点击选择忽略颜色；也可在图像预览区右键拾取当前像素颜色"));
    ignoreTolSpin_ = new QSpinBox(sessionAdvancedRow);
    ignoreTolSpin_->setObjectName(QStringLiteral("imageIgnoreTolerance"));
    ignoreTolSpin_->setRange(0, 255);
    ignoreTolSpin_->setValue(0);
    ignoreTolSpin_->setSuffix(text(" / 255"));
    ignoreTolSpin_->setToolTip(text("忽略颜色的通道匹配容差（0 为精确匹配）"));
    updateIgnoreColorBtn();
    diffModeCombo_ = new QComboBox(sessionAdvancedRow);
    diffModeCombo_->setObjectName(QStringLiteral("imageDiffModeCombo"));
    diffModeCombo_->addItem(text("差异高亮"));
    diffModeCombo_->addItem(text("强度热图 (Mismatch)"));
    diffModeCombo_->addItem(text("像素异或 (XOR)"));
    channelCombo_ = new QComboBox(sessionAdvancedRow);
    channelCombo_->setObjectName(QStringLiteral("imageChannelCombo"));
    channelCombo_->addItem(text("RGBA 全通道"));
    channelCombo_->addItem(text("仅 R 通道"));
    channelCombo_->addItem(text("仅 G 通道"));
    channelCombo_->addItem(text("仅 B 通道"));
    channelCombo_->addItem(text("仅 Alpha 通道"));
    sessionAdvancedLayout->addWidget(new QLabel(text("通道容差"), sessionAdvancedRow));
    sessionAdvancedLayout->addWidget(toleranceSpin_);
    sessionAdvancedLayout->addWidget(alphaCheck_);
    sessionAdvancedLayout->addWidget(ignoreColorCheck_);
    sessionAdvancedLayout->addWidget(ignoreColorBtn_);
    sessionAdvancedLayout->addWidget(new QLabel(text("忽略容差"), sessionAdvancedRow));
    sessionAdvancedLayout->addWidget(ignoreTolSpin_);
    sessionAdvancedLayout->addWidget(new QLabel(text("差异模式"), sessionAdvancedRow));
    sessionAdvancedLayout->addWidget(diffModeCombo_);
    sessionAdvancedLayout->addWidget(new QLabel(text("显示通道"), sessionAdvancedRow));
    sessionAdvancedLayout->addWidget(channelCombo_);
    sessionAdvancedLayout->addStretch(1);
    sessionAdvancedRoot->addLayout(sessionAdvancedLayout);

    QHBoxLayout* offsetRow = new QHBoxLayout;
    offsetRow->setContentsMargins(0, 0, 0, 0);
    offsetRow->setSpacing(4);
    offsetXSpin_ = new QSpinBox(sessionAdvancedRow);
    offsetXSpin_->setObjectName(QStringLiteral("imageOffsetX"));
    offsetXSpin_->setRange(-4096, 4096);
    offsetXSpin_->setSuffix(text(" px"));
    offsetYSpin_ = new QSpinBox(sessionAdvancedRow);
    offsetYSpin_->setObjectName(QStringLiteral("imageOffsetY"));
    offsetYSpin_->setRange(-4096, 4096);
    offsetYSpin_->setSuffix(text(" px"));
    const auto makeNudge = [this, sessionAdvancedRow](const QString& lbl, int dx, int dy) {
        auto* btn = new QPushButton(lbl, sessionAdvancedRow);
        btn->setProperty("compactAction", true);
        connect(btn, &QPushButton::clicked, this, [this, dx, dy]() {
            if (dx == 0 && dy == 0) {
                offsetXSpin_->setValue(0);
                offsetYSpin_->setValue(0);
            } else {
                offsetXSpin_->setValue(offsetXSpin_->value() + dx);
                offsetYSpin_->setValue(offsetYSpin_->value() + dy);
            }
            if (!comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) {
                startCompare();
            }
        });
        offsetNudgeButtons_.append(btn);
        return btn;
    };
    offsetRow->addWidget(new QLabel(text("右侧像素偏移 X"), sessionAdvancedRow));
    offsetRow->addWidget(offsetXSpin_);
    offsetRow->addWidget(makeNudge(text("-10"), -10, 0));
    offsetRow->addWidget(makeNudge(text("-1"), -1, 0));
    offsetRow->addWidget(makeNudge(text("+1"), 1, 0));
    offsetRow->addWidget(makeNudge(text("+10"), 10, 0));
    offsetRow->addSpacing(8);
    offsetRow->addWidget(new QLabel(text("Y"), sessionAdvancedRow));
    offsetRow->addWidget(offsetYSpin_);
    offsetRow->addWidget(makeNudge(text("-10"), 0, -10));
    offsetRow->addWidget(makeNudge(text("-1"), 0, -1));
    offsetRow->addWidget(makeNudge(text("+1"), 0, 1));
    offsetRow->addWidget(makeNudge(text("+10"), 0, 10));
    offsetRow->addWidget(makeNudge(text("归零"), 0, 0));
    offsetRow->addStretch(1);
    sessionAdvancedRoot->addLayout(offsetRow);
    sessionAdvancedRow->setVisible(false);

    connect(diffModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) startCompare();
    });
    connect(channelCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        refreshPreviews();
    });
    connect(offsetXSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        if (blendCanvas_) blendCanvas_->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value()));
    });
    connect(offsetYSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        if (blendCanvas_) blendCanvas_->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value()));
    });

    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);

    ResponsiveCommandBar* previewControls = new ResponsiveCommandBar(
        QStringLiteral("imagePreviewCommandBar"), this);
    previewControls->addButton(nextRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addButton(previousRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addButton(zoomOutButton_, ResponsiveCommandBar::Essential, text("缩小"));
    previewControls->addButton(zoomInButton_, ResponsiveCommandBar::Essential, text("放大"));
    previewControls->addButton(fitButton_, ResponsiveCommandBar::Essential, text("适应"));
    previewControls->addButton(rotateLeftButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(rotateRightButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(flipHorizontalButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(flipVerticalButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(saveDifferenceButton_, ResponsiveCommandBar::Secondary,
                               text("保存差异图"));
    previewControls->addWidget(regionStateLabel_, 1);
    previewControls->addWidget(previewStateLabel_, 1);

    QSplitter* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(imagePane(text("左侧 A"), leftImageLabel_, leftScroll_, splitter));
    splitter->addWidget(imagePane(text("右侧 B"), rightImageLabel_, rightScroll_, splitter));
    splitter->addWidget(imagePane(text("差异图（红色）"), differenceImageLabel_, differenceScroll_, splitter));
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 1);

    QWidget* blendPane = new QWidget(this);
    blendPane->setObjectName(QStringLiteral("imageBlendPane"));
    QVBoxLayout* blendLayout = new QVBoxLayout(blendPane);
    blendLayout->setContentsMargins(0, 0, 0, 0);
    blendLayout->setSpacing(6);
    blendCanvas_ = new ImageBlendCanvas(blendPane);
    QHBoxLayout* sliderRow = new QHBoxLayout;
    sliderRow->setContentsMargins(8, 2, 8, 2);
    sliderRow->setSpacing(8);
    blendSliderLabel_ = new QLabel(text("卷帘位置：50%"), blendPane);
    blendSliderLabel_->setObjectName(QStringLiteral("imageBlendLabel"));
    blendSlider_ = new QSlider(Qt::Horizontal, blendPane);
    blendSlider_->setObjectName(QStringLiteral("imageBlendSlider"));
    blendSlider_->setRange(5, 95);
    blendSlider_->setValue(50);
    sliderRow->addWidget(blendSliderLabel_);
    sliderRow->addWidget(blendSlider_, 1);
    blendLayout->addWidget(blendCanvas_, 1);
    blendLayout->addLayout(sliderRow);

    connect(blendSlider_, &QSlider::valueChanged, this, [this](int val) {
        if (blendCanvas_) blendCanvas_->setRatio(val);
        if (blendSliderLabel_) {
            blendSliderLabel_->setText(viewMode_ == 1
                ? text("卷帘位置：%1%").arg(val)
                : text("洋葱皮透明度：%1%").arg(val));
        }
    });
    blendCanvas_->setRatioChangedHandler([this](int val) {
        if (blendSlider_) {
            const QSignalBlocker blocker(blendSlider_);
            blendSlider_->setValue(val);
        }
        if (blendSliderLabel_) {
            blendSliderLabel_->setText(text("卷帘位置：%1%").arg(val));
        }
    });

    viewportStack_ = new QStackedWidget(this);
    viewportStack_->setObjectName(QStringLiteral("imageViewportStack"));
    viewportStack_->addWidget(splitter);
    viewportStack_->addWidget(blendPane);
    viewportStack_->setCurrentIndex(0);
    setProperty("imageViewMode", 0);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(4);
    sessionContentLayout->addWidget(previewControls);
    sessionContentLayout->addWidget(viewportStack_, 1);

    QWidget* pixelBar = new QWidget(sessionContent);
    pixelBar->setObjectName(QStringLiteral("imagePixelBar"));
    pixelBar->setFixedHeight(24);
    QHBoxLayout* pixelLayout = new QHBoxLayout(pixelBar);
    pixelLayout->setContentsMargins(8, 2, 8, 2);
    pixelLayout->setSpacing(6);
    leftSwatch_ = new QLabel(pixelBar);
    leftSwatch_->setObjectName(QStringLiteral("imageLeftPixelSwatch"));
    leftSwatch_->setFixedSize(14, 14);
    rightSwatch_ = new QLabel(pixelBar);
    rightSwatch_->setObjectName(QStringLiteral("imageRightPixelSwatch"));
    rightSwatch_->setFixedSize(14, 14);
    pixelInfoLabel_ = new QLabel(pixelBar);
    pixelInfoLabel_->setObjectName(QStringLiteral("imagePixelInfo"));
    pixelInfoLabel_->setFont(apptheme::monoFont(8));
    pixelInfoLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    pixelLayout->addWidget(new QLabel(text("A"), pixelBar));
    pixelLayout->addWidget(leftSwatch_);
    pixelLayout->addWidget(new QLabel(text("B"), pixelBar));
    pixelLayout->addWidget(rightSwatch_);
    pixelLayout->addWidget(pixelInfoLabel_, 1);
    sessionContentLayout->addWidget(pixelBar);
    resetPixelInfo();

    for (QLabel* previewLabel : {leftImageLabel_, rightImageLabel_, differenceImageLabel_}) {
        previewLabel->setMouseTracking(true);
        previewLabel->installEventFilter(this);
    }
    blendCanvas_->setHoverHandler([this](const QPoint& transPos, const QSize&) {
        const QSize origSize = !leftPreviewImage_.isNull()
            ? leftPreviewImage_.size() : rightPreviewImage_.size();
        if (origSize.isEmpty()) return;
        const QPoint orig = inverseTransformPos(transPos, origSize);
        inspectPixel(orig.x(), orig.y());
    });
    blendCanvas_->setLeaveHandler([this]() {
        resetPixelInfo();
    });
    blendCanvas_->setZoomStepHandler([this](int step) {
        if (step > 0) zoomIn();
        else zoomOut();
    });
    for (QScrollArea* area : {leftScroll_, rightScroll_, differenceScroll_}) {
        area->viewport()->installEventFilter(this);
    }

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(imageMetadataRow);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);

    const QList<QScrollArea*> previewScrolls = {
        leftScroll_, rightScroll_, differenceScroll_
    };
    for (QScrollArea* sourceArea : previewScrolls) {
        connect(sourceArea->horizontalScrollBar(), &QScrollBar::valueChanged,
                this, [sourceArea, previewScrolls](int value) {
            for (QScrollArea* targetArea : previewScrolls) {
                if (targetArea == sourceArea) {
                    continue;
                }
                const QSignalBlocker blocker(targetArea->horizontalScrollBar());
                targetArea->horizontalScrollBar()->setValue(value);
            }
        });
        connect(sourceArea->verticalScrollBar(), &QScrollBar::valueChanged,
                this, [sourceArea, previewScrolls](int value) {
            for (QScrollArea* targetArea : previewScrolls) {
                if (targetArea == sourceArea) {
                    continue;
                }
                const QSignalBlocker blocker(targetArea->verticalScrollBar());
                targetArea->verticalScrollBar()->setValue(value);
            }
        });
    }

    workflowux::SessionShellCommands shellCommands;
    shellCommands.session = {{QString(), nullptr, startAction_},
                             {QString(), nullptr, cancelAction_}};
    shellCommands.file = {{QString(), nullptr, leftBrowseAction_},
                          {QString(), nullptr, rightBrowseAction_},
                          {QString(), nullptr, saveDifferenceAction_},
                          {QString(), nullptr, printPreviewAction_},
                          {QString(), nullptr, exportPdfAction_}};
    const auto buttonAction = [this](const QString& label, QPushButton* button) {
        QAction* action = new QAction(label, this);
        connect(action, &QAction::triggered, button, &QPushButton::click);
        return action;
    };
    auto* copyLeftImgAct = new QAction(text("复制左侧图像到剪贴板"), this);
    connect(copyLeftImgAct, &QAction::triggered, this, [this]() {
        if (!leftPreviewImage_.isNull()) {
            QApplication::clipboard()->setImage(transformedPreview(leftPreviewImage_));
            statusLabel_->setText(text("已复制左侧图像到剪贴板。"));
        }
    });
    auto* copyRightImgAct = new QAction(text("复制右侧图像到剪贴板"), this);
    connect(copyRightImgAct, &QAction::triggered, this, [this]() {
        if (!rightPreviewImage_.isNull()) {
            QApplication::clipboard()->setImage(transformedPreview(rightPreviewImage_));
            statusLabel_->setText(text("已复制右侧图像到剪贴板。"));
        }
    });
    auto* copyDiffImgAct = new QAction(text("复制差异图到剪贴板"), this);
    connect(copyDiffImgAct, &QAction::triggered, this, [this]() {
        if (!differencePreviewImage_.isNull()) {
            QApplication::clipboard()->setImage(transformedPreview(differencePreviewImage_));
            statusLabel_->setText(text("已复制差异图到剪贴板。"));
        }
    });
    shellCommands.edit = {{QString(), nullptr, buttonAction(text("向左旋转"), rotateLeftButton_)},
                          {QString(), nullptr, buttonAction(text("向右旋转"), rotateRightButton_)},
                          {QString(), nullptr, buttonAction(text("水平翻转"), flipHorizontalButton_)},
                          {QString(), nullptr, buttonAction(text("垂直翻转"), flipVerticalButton_)},
                          {QString(), nullptr, copyLeftImgAct},
                          {QString(), nullptr, copyRightImgAct},
                          {QString(), nullptr, copyDiffImgAct}};
    shellCommands.search = {{QString(), nullptr, buttonAction(text("上一区域"), previousRegionButton_)},
                            {QString(), nullptr, buttonAction(text("下一区域"), nextRegionButton_)}};
    shellCommands.view = {{QString(), nullptr, buttonAction(text("放大"), zoomInButton_)},
                          {QString(), nullptr, buttonAction(text("缩小"), zoomOutButton_)},
                          {QString(), nullptr, buttonAction(text("适合窗口"), fitButton_)}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell,
        text("图像像素比较"), shellCommands, menus);
    layout->addWidget(shell, 1);
    statusLabel_->setWordWrap(true);

    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    connect(leftEdit_, &QLineEdit::textChanged, this, &ImageCompareDialog::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &ImageCompareDialog::notifyInputsChanged);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(toleranceSpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &ImageCompareDialog::notifyInputsChanged);
    connect(alphaCheck_, &QCheckBox::toggled, this, &ImageCompareDialog::notifyInputsChanged);
    connect(ignoreColorCheck_, &QCheckBox::toggled, this, [this]() {
        notifyInputsChanged();
        if (lastInspectedPos_.x() >= 0) {
            inspectPixel(lastInspectedPos_.x(), lastInspectedPos_.y());
        }
    });
    connect(ignoreTolSpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, [this]() {
        notifyInputsChanged();
        if (lastInspectedPos_.x() >= 0) {
            inspectPixel(lastInspectedPos_.x(), lastInspectedPos_.y());
        }
    });
    connect(ignoreColorBtn_, &QPushButton::clicked, this, &ImageCompareDialog::pickIgnoreColor);
    connect(leftButton_, &QPushButton::clicked, this, &ImageCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ImageCompareDialog::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ImageCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ImageCompareDialog::cancelCompare);
    connect(zoomInButton_, &QPushButton::clicked, this, &ImageCompareDialog::zoomIn);
    connect(zoomOutButton_, &QPushButton::clicked, this, &ImageCompareDialog::zoomOut);
    connect(fitButton_, &QPushButton::clicked, this, &ImageCompareDialog::fitPreviews);
    connect(rotateLeftButton_, &QPushButton::clicked, this, &ImageCompareDialog::rotateLeft);
    connect(rotateRightButton_, &QPushButton::clicked, this, &ImageCompareDialog::rotateRight);
    connect(flipHorizontalButton_, &QPushButton::clicked, this, &ImageCompareDialog::flipHorizontal);
    connect(flipVerticalButton_, &QPushButton::clicked, this, &ImageCompareDialog::flipVertical);
    connect(previousRegionButton_, &QPushButton::clicked,
            this, &ImageCompareDialog::previousDifferenceRegion);
    connect(nextRegionButton_, &QPushButton::clicked,
            this, &ImageCompareDialog::nextDifferenceRegion);
    connect(saveDifferenceButton_, &QPushButton::clicked,
            this, &ImageCompareDialog::saveDifferenceImage);
    connect(swapButton_, &QPushButton::clicked, this, [this]() {
        if (busy()) return;
        const QString left = leftEdit_->text();
        leftEdit_->setText(rightEdit_->text());
        rightEdit_->setText(left);
        const QString leftMetadata = leftMetadataLabel_->text();
        leftMetadataLabel_->setText(rightMetadataLabel_->text());
        rightMetadataLabel_->setText(leftMetadata);
    });
    connect(advancedButton, &QToolButton::toggled, this,
            [advancedButton, sessionAdvancedRow](bool checked) {
        sessionAdvancedRow->setVisible(checked);
        advancedButton->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    workflowux::configureExport(saveDifferenceButton_,
                                text("原始 PNG 差异图，不包含黄色导航框"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_,
                                         previousRegionButton_, nextRegionButton_);
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                differenceModeButton, advancedButton, swapButton_, startButton_,
                                cancelButton_, toleranceSpin_, alphaCheck_,
                                previousRegionButton_, nextRegionButton_, saveDifferenceButton_,
                                differenceScroll_});
    updatePreviewState();
    updateRegionState();
    setPreview(false);
    setRunning(false);
    resizeTimer_ = new QTimer(this);
    resizeTimer_->setSingleShot(true);
    resizeTimer_->setInterval(0);
    connect(resizeTimer_, &QTimer::timeout, this, [this]() {
        if (fitToWindow_ && !leftPreviewImage_.isNull()) {
            refreshPreviews();
        }
    });
}

ImageCompareDialog::~ImageCompareDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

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
            {QStringLiteral("imageFitToWindow"), fitToWindow_}};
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
    zoomPercent_ = qBound(25, state.value(QStringLiteral("imageZoomPercent")).toInt(100), 800);
    fitToWindow_ = state.value(QStringLiteral("imageFitToWindow")).toBool(true);
    if (blendCanvas_) {
        blendCanvas_->setRightOffset(QPoint(offsetXSpin_ ? offsetXSpin_->value() : 0,
                                            offsetYSpin_ ? offsetYSpin_->value() : 0));
        blendCanvas_->setZoom(zoomPercent_, fitToWindow_);
    }
    updateIgnoreColorBtn();
    updatePreviewState();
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
    if (ignoreColorCheck_) {
        ignoreColorCheck_->setChecked(enable);
    }
    updateIgnoreColorBtn();
    notifyInputsChanged();
    if (lastInspectedPos_.x() >= 0) {
        inspectPixel(lastInspectedPos_.x(), lastInspectedPos_.y());
    }
}

void ImageCompareDialog::pickIgnoreColor()
{
    if (busy()) return;
    const QColor chosen = QColorDialog::getColor(
        ignoreColor_, this, text("选择忽略颜色"), QColorDialog::ShowAlphaChannel);
    if (!chosen.isValid()) return;
    setIgnoreColor(chosen, true);
}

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
    if (!fitToWindow_ || leftPreviewImage_.isNull() || !resizeTimer_) {
        return;
    }
    resizeTimer_->start();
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
    QImage img(path);
    if (img.isNull()) {
        statusLabel_->setText(text("无法解码单侧图像：") + QFileInfo(path).fileName());
        return;
    }
    comparedLeftPath_ = rightSide ? QString() : path;
    comparedRightPath_ = rightSide ? path : QString();
    leftPreviewImage_ = rightSide ? QImage() : img;
    rightPreviewImage_ = rightSide ? img : QImage();
    differencePreviewImage_ = QImage();
    differenceRegions_.clear();
    currentRegionIndex_ = -1;
    const QString meta = text("%1 × %2；%3")
        .arg(img.width()).arg(img.height()).arg(QFileInfo(path).fileName());
    leftMetadataLabel_->setText(rightSide ? text("左侧：空") : (text("左侧：") + meta));
    rightMetadataLabel_->setText(rightSide ? (text("右侧：") + meta) : text("右侧：空"));
    setPreview(true);
    refreshPreviews();
    statusLabel_->setText(text("单侧图像预览：%1（另一侧为空）").arg(QFileInfo(path).fileName()));
}

void ImageCompareDialog::startCompare()
{
    if (busy()) {
        return;
    }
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
    auto resultBox = std::make_shared<imagecompare::ImageCompareResult>();
    taskHost_->start(
        [leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = imagecompare::compareImages(
                leftPath, rightPath, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [&report](const imagecompare::ImageProgress& progress) {
                    report(progress.rowsProcessed, progress.rowsTotal, QString());
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成图片比较。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            setRunning(false);
            if (out.canceled || resultBox->canceled) comparisonCanceled();
            else if (!out.ok || !resultBox->ok) comparisonFailed(out.error);
            else comparisonCompleted(*resultBox);
        },
        [this](int rowsProcessed, int rowsTotal, const QString&) {
            updateProgress(rowsTotal, rowsProcessed);
        });
    setRunning(true);
}

void ImageCompareDialog::cancelCompare()
{
    if (!busy()) {
        return;
    }
    taskHost_->requestCancel();
    cancelButton_->setEnabled(false);
    cancelAction_->setEnabled(false);
    statusLabel_->setText(text("正在取消图像比较..."));
}

void ImageCompareDialog::updateProgress(int rowsTotal, int rowsProcessed)
{
    progressBar_->setValue(rowsTotal <= 0
                               ? 0
                               : rowsProcessed * 1000 / rowsTotal);
    statusLabel_->setText(text("正在比较像素行：%1 / %2")
                              .arg(rowsProcessed)
                              .arg(rowsTotal));
}

void ImageCompareDialog::comparisonCompleted(
    const imagecompare::ImageCompareResult& result)
{
    progressBar_->setValue(1000);
    const auto loadPreviewImage = [](const QString& path) -> QImage {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        QSize sz = reader.size();
        if (sz.isValid() && (reader.transformation() & QImageIOHandler::TransformationRotate90)) {
            sz.transpose();
        }
        constexpr quint64 kMaxPreviewPixels = 16ull * 1024ull * 1024ull;
        if (sz.isValid() && static_cast<quint64>(sz.width()) * static_cast<quint64>(sz.height()) > kMaxPreviewPixels) {
            QSize rawSz = reader.size();
            rawSz.scale(4096, 4096, Qt::KeepAspectRatio);
            reader.setScaledSize(rawSz);
        }
        QImage img = reader.read();
        if (!img.isNull()
            && (img.format() == QImage::Format_Indexed8
                || img.format() == QImage::Format_Mono
                || img.format() == QImage::Format_MonoLSB)) {
            img = img.convertToFormat(QImage::Format_ARGB32);
        }
        return img;
    };
    leftPreviewImage_ = loadPreviewImage(comparedLeftPath_);
    rightPreviewImage_ = loadPreviewImage(comparedRightPath_);
    leftMetadataLabel_->setText(
        text("%1 × %2；%3 字节")
            .arg(result.widthA)
            .arg(result.heightA)
            .arg(QFileInfo(comparedLeftPath_).size()));
    rightMetadataLabel_->setText(
        text("%1 × %2；%3 字节")
            .arg(result.widthB)
            .arg(result.heightB)
            .arg(QFileInfo(comparedRightPath_).size()));
    differencePreviewImage_ = result.differenceImage;
    differenceRegions_ = result.differenceRegions;
    currentRegionIndex_ = differenceRegions_.isEmpty() ? -1 : 0;
    differenceRegionBlockWidth_ = result.differenceRegionBlockWidth;
    differenceRegionBlockHeight_ = result.regionHeight;
    refreshPreviews();
    setPreview(true);
    setProperty("imageIgnoredPixels", static_cast<qulonglong>(result.ignoredPixels));
    resetPixelInfo();
    const QString bounds = result.differenceBounds.isNull()
        ? text("无")
        : text("(%1,%2) %3×%4")
              .arg(result.differenceBounds.x())
              .arg(result.differenceBounds.y())
              .arg(result.differenceBounds.width())
              .arg(result.differenceBounds.height());
    const QString ignoredText = result.ignoredPixels > 0
        ? text("；已忽略像素 %1").arg(result.ignoredPixels)
        : QString();
    statusLabel_->setText(
        text("图像比较完成：A %1×%2，B %3×%4；差异像素 %5 / %6%9；最大通道差 %7；差异边界 %8。")
            .arg(result.widthA)
            .arg(result.heightA)
            .arg(result.widthB)
            .arg(result.heightB)
            .arg(result.differingPixels)
            .arg(result.totalPixels)
            .arg(result.maxChannelDifference)
            .arg(bounds)
            .arg(ignoredText));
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
    alphaCheck_->setEnabled(!running);
    if (ignoreColorCheck_) ignoreColorCheck_->setEnabled(!running);
    if (ignoreColorBtn_) ignoreColorBtn_->setEnabled(!running);
    if (ignoreTolSpin_) ignoreTolSpin_->setEnabled(!running);
    if (offsetXSpin_) offsetXSpin_->setEnabled(!running);
    if (offsetYSpin_) offsetYSpin_->setEnabled(!running);
    if (diffModeCombo_) diffModeCombo_->setEnabled(!running);
    if (channelCombo_) channelCombo_->setEnabled(!running);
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

void ImageCompareDialog::refreshPreviews()
{
    showImagePreview(leftImageLabel_, leftScroll_, leftPreviewImage_);
    showImagePreview(rightImageLabel_, rightScroll_, rightPreviewImage_);
    showImagePreview(differenceImageLabel_, differenceScroll_, differencePreviewImage_);
    refreshBlendCanvas();
    updatePreviewState();
    updateRegionState();
    centerCurrentRegion();
}

void ImageCompareDialog::setViewMode(int mode)
{
    viewMode_ = qBound(0, mode, 2);
    setProperty("imageViewMode", viewMode_);
    if (!viewportStack_ || !blendCanvas_ || !blendSlider_) return;
    if (viewMode_ == 0) {
        viewportStack_->setCurrentIndex(0);
        return;
    }
    viewportStack_->setCurrentIndex(1);
    blendCanvas_->setMode(viewMode_);
    const QSignalBlocker blocker(blendSlider_);
    if (viewMode_ == 1) {
        blendSlider_->setRange(5, 95);
        blendSlider_->setValue(qBound(5, blendSlider_->value(), 95));
        blendSliderLabel_->setText(text("卷帘位置：%1%").arg(blendSlider_->value()));
    } else {
        blendSlider_->setRange(0, 100);
        blendSlider_->setValue(50);
        blendSliderLabel_->setText(text("洋葱皮透明度：50%"));
    }
    blendCanvas_->setRatio(blendSlider_->value());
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
    if (image.isNull()) {
        return image;
    }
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
    if (transformed.isEmpty()) {
        return QRect();
    }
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
        rendered = rendered.scaled(available,
                                   Qt::KeepAspectRatio,
                                   Qt::SmoothTransformation);
    } else {
        rendered = rendered.scaled(qMax(1, rendered.width() * zoomPercent_ / 100),
                                   qMax(1, rendered.height() * zoomPercent_ / 100),
                                   Qt::IgnoreAspectRatio,
                                   Qt::SmoothTransformation);
    }
    if (currentRegionIndex_ >= 0 && currentRegionIndex_ < differenceRegions_.size()) {
        const QRect region = transformedRegion(
            differenceRegions_.at(currentRegionIndex_), image.size());
        if (!region.isEmpty() && !transformedSize.isEmpty()) {
            const QRectF renderedRegion(
                region.x() * static_cast<double>(rendered.width()) / transformedSize.width(),
                region.y() * static_cast<double>(rendered.height()) / transformedSize.height(),
                qMax(1.0, region.width() * static_cast<double>(rendered.width())
                              / transformedSize.width()),
                qMax(1.0, region.height() * static_cast<double>(rendered.height())
                              / transformedSize.height()));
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
    const QPixmap pixmap = QPixmap::fromImage(compositeOnCheckerboard(rendered, dark));
    label->setText(QString());
    label->setPixmap(pixmap);
    label->resize(qMax(scroll->viewport()->width(), pixmap.width()),
                  qMax(scroll->viewport()->height(), pixmap.height()));
}

void ImageCompareDialog::zoomIn()
{
    fitToWindow_ = false;
    zoomPercent_ = qMin(400, zoomPercent_ + 25);
    refreshPreviews();
}

void ImageCompareDialog::zoomOut()
{
    fitToWindow_ = false;
    zoomPercent_ = qMax(25, zoomPercent_ - 25);
    refreshPreviews();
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
}

void ImageCompareDialog::rotateRight()
{
    rotationDegrees_ = (rotationDegrees_ + 90) % 360;
    refreshPreviews();
}

void ImageCompareDialog::flipHorizontal()
{
    flipHorizontal_ = !flipHorizontal_;
    refreshPreviews();
}

void ImageCompareDialog::flipVertical()
{
    flipVertical_ = !flipVertical_;
    refreshPreviews();
}

void ImageCompareDialog::previousDifferenceRegion()
{
    if (differenceRegions_.isEmpty()) {
        return;
    }
    currentRegionIndex_ = (currentRegionIndex_ + differenceRegions_.size() - 1)
        % differenceRegions_.size();
    refreshPreviews();
}

void ImageCompareDialog::nextDifferenceRegion()
{
    if (differenceRegions_.isEmpty()) {
        return;
    }
    currentRegionIndex_ = (currentRegionIndex_ + 1) % differenceRegions_.size();
    refreshPreviews();
}

void ImageCompareDialog::saveDifferenceImage()
{
    const QFileInfo leftInfo(comparedLeftPath_);
    QString suggested = leftInfo.dir().filePath(
        leftInfo.completeBaseName() + text("_difference.png"));
    QString path = QFileDialog::getSaveFileName(
        this, text("保存 PNG 差异图"), suggested, text("PNG 图像 (*.png)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".png");
    }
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

void ImageCompareDialog::centerCurrentRegion()
{
    if (currentRegionIndex_ < 0 || currentRegionIndex_ >= differenceRegions_.size()
        || differencePreviewImage_.isNull()
        || differenceImageLabel_->pixmap().isNull()) {
        return;
    }
    const QRect region = transformedRegion(
        differenceRegions_.at(currentRegionIndex_), differencePreviewImage_.size());
    if (region.isEmpty()) {
        return;
    }
    const QSize transformedSize = rotationDegrees_ == 90 || rotationDegrees_ == 270
        ? QSize(differencePreviewImage_.height(), differencePreviewImage_.width())
        : differencePreviewImage_.size();
    const QSize renderedSize = differenceImageLabel_->pixmap().size();
    const int renderedCenterX = qRound(
        region.center().x() * static_cast<double>(renderedSize.width())
            / transformedSize.width());
    const int renderedCenterY = qRound(
        region.center().y() * static_cast<double>(renderedSize.height())
            / transformedSize.height());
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
            ? text("；块 %1×%2")
                  .arg(differenceRegionBlockWidth_)
                  .arg(differenceRegionBlockHeight_)
            : QString();
        regionStateLabel_->setText(
            text("区域 %1 / %2；(%3,%4) %5×%6%7")
                .arg(currentRegionIndex_ + 1)
                .arg(differenceRegions_.size())
                .arg(region.x())
                .arg(region.y())
                .arg(region.width())
                .arg(region.height())
                .arg(compactBlock));
        regionStateLabel_->setToolTip(
            text("差异区域 %1 / %2；原图坐标 (%3,%4) %5×%6；按 %7×%8 像素块归并")
                .arg(currentRegionIndex_ + 1)
                .arg(differenceRegions_.size())
                .arg(region.x())
                .arg(region.y())
                .arg(region.width())
                .arg(region.height())
                .arg(differenceRegionBlockWidth_)
                .arg(differenceRegionBlockHeight_));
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
