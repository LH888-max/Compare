#include "imagecomparepage.h"
#include "imageworkbenchlayout.h"

#include "apptheme.h"
#include "colorswatchwidget.h"
#include "emptystateoverlay.h"
#include "formatregistry.h"
#include "imageblendcanvas.h"
#include "imageflickercontroller.h"
#include "imagemetadatapanel.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

using imagecomparepage_detail::makeRotationCombo;
using imagecomparepage_detail::text;

namespace {
int comboRotationDegrees(const QComboBox* combo) { return combo ? combo->currentData().toInt() : 0; }
void setComboRotationDegrees(QComboBox* combo, int deg)
{
    if (!combo) return;
    const int idx = combo->findData(((deg % 360) + 360) % 360);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
}
} // namespace

ImageComparePage::ImageComparePage(const QString& leftPath,
                                       const QString& rightPath,
                                       QWidget* parent,
                                       const workflowux::AppMenus& menus)
    : QWidget(parent),
      runner_(new ImageCompareRunner(this)),
      viewport_(new ImageViewportController(this)),
      flickerController_(new ImageFlickerController(this)),
      leftEdit_(new QLineEdit(leftPath, this)),
      rightEdit_(new QLineEdit(rightPath, this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      toleranceSpin_(new QSpinBox(this)),
      alphaCheck_(new ToggleSwitch(text("比较 Alpha 通道"), this)),
      startButton_(new QPushButton(text("开始图像比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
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
      previousRegionButton_(new QPushButton(text("上一处"), this)),
      nextRegionButton_(new QPushButton(text("下一处"), this)),
      saveDifferenceButton_(new QPushButton(text("保存差异图..."), this)),
      swapButton_(new QPushButton(text("交换"), this)),
      startAction_(new QAction(text("重新比较"), this)),
      cancelAction_(new QAction(text("取消"), this)),
      leftBrowseAction_(new QAction(text("选择左侧图像..."), this)),
      rightBrowseAction_(new QAction(text("选择右侧图像..."), this)),
      saveDifferenceAction_(new QAction(text("保存差异图..."), this)),
      printPreviewAction_(new QAction(text("打印预览..."), this)),
      exportPdfAction_(new QAction(text("导出 PDF..."), this))
{
    auto* statusBar = new workflowux::ShellStatus(text("请选择左右两个图像文件。"), this, false);
    progressBar_ = statusBar->progressBar();
    statusLabel_ = statusBar->messageLabel();
    auto* regionStateLabel = new QLabel(this);
    auto* previewStateLabel = new QLabel(this);
    regionStateLabel->setObjectName(QStringLiteral("imageRegionState"));
    previewStateLabel->setObjectName(QStringLiteral("imagePreviewState"));

    qRegisterMetaType<imagecompare::ImageCompareResult>("imagecompare::ImageCompareResult");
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
    printPreviewAction_->setObjectName(QStringLiteral("imagePrintPreviewAction"));
    exportPdfAction_->setObjectName(QStringLiteral("imageExportPdfAction"));

    for (QPushButton* b : {zoomOutButton_, zoomInButton_, fitButton_, rotateLeftButton_, rotateRightButton_, flipHorizontalButton_, flipVerticalButton_}) {
        b->setProperty("compactAction", true);
        b->setMinimumWidth(64);
    }
    for (QPushButton* b : {previousRegionButton_, nextRegionButton_, saveDifferenceButton_, swapButton_}) {
        b->setProperty("compactAction", true);
    }
    previousRegionButton_->setMinimumWidth(76);
    nextRegionButton_->setMinimumWidth(76);
    fitButton_->setToolTip(text("适应窗口"));
    rotateLeftButton_->setToolTip(text("视图向左旋转 90°"));
    rotateRightButton_->setToolTip(text("视图向右旋转 90°"));
    flipHorizontalButton_->setToolTip(text("视图水平翻转"));
    flipVerticalButton_->setToolTip(text("视图垂直翻转"));
    previousRegionButton_->setToolTip(text("循环定位到上一个差异区域"));
    nextRegionButton_->setToolTip(text("循环定位到下一个差异区域"));
    saveDifferenceButton_->setToolTip(text("保存未叠加导航框的 PNG 差异图"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    toleranceSpin_->setRange(0, 255);
    toleranceSpin_->setValue(0);
    toleranceSpin_->setSuffix(text(" / 255"));
    alphaCheck_->setChecked(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);

    auto* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    auto* leftBadge = new QLabel(text("A"), this);
    auto* rightBadge = new QLabel(text("B"), this);
    leftBadge->setObjectName(QStringLiteral("imageLeftPathSideBadge"));
    rightBadge->setObjectName(QStringLiteral("imageRightPathSideBadge"));
    leftBadge->setToolTip(text("左侧图像 A"));
    rightBadge->setToolTip(text("右侧图像 B"));
    leftBadge->setObjectName(QStringLiteral("imageLeftPathSideBadge"));
    rightBadge->setObjectName(QStringLiteral("imageRightPathSideBadge"));
    workflowux::configurePathField(leftBadge, leftEdit_, leftButton_, text("左侧图像路径"));
    workflowux::configurePathField(rightBadge, rightEdit_, rightButton_, text("右侧图像路径"));
    paths->addWidget(leftBadge, 0, 0); paths->addWidget(leftEdit_, 0, 1); paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightBadge, 0, 3); paths->addWidget(rightEdit_, 0, 4); paths->addWidget(rightButton_, 0, 5);
    paths->setColumnStretch(1, 1); paths->setColumnStretch(4, 1);
    auto* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    auto* metaRow = new QHBoxLayout;
    metaRow->setContentsMargins(0, 0, 0, 0);
    metaRow->setSpacing(12);
    metaRow->addWidget(leftMetadataLabel_, 1);
    metaRow->addWidget(rightMetadataLabel_, 1);
    auto* imageMetadataRow = new QWidget(this);
    imageMetadataRow->setObjectName(QStringLiteral("imageMetadataRow"));
    imageMetadataRow->setLayout(metaRow);
    imageMetadataRow->setVisible(false);

    auto* advancedButton = new QToolButton(this);
    advancedButton->setObjectName(QStringLiteral("imageAdvancedToggle"));
    advancedButton->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton, false, text("比较规则"));

    auto* controls = new ResponsiveCommandBar(QStringLiteral("imageCommandBar"), this);
    auto* diffModeBtn = new QPushButton(text("差异图"), this);
    diffModeBtn->setObjectName(QStringLiteral("imageDifferenceMode"));
    diffModeBtn->setCheckable(true); diffModeBtn->setChecked(true); diffModeBtn->setProperty("filterPill", true);
    auto* splitModeBtn = new QPushButton(text("卷帘"), this);
    splitModeBtn->setObjectName(QStringLiteral("imageSplitMode"));
    splitModeBtn->setCheckable(true); splitModeBtn->setProperty("filterPill", true);
    splitModeBtn->setToolTip(text("卷帘滑块对比：左右拖动分隔线实时对比原图 A 与 B"));
    auto* onionModeBtn = new QPushButton(text("洋葱皮"), this);
    onionModeBtn->setObjectName(QStringLiteral("imageOnionMode"));
    onionModeBtn->setCheckable(true); onionModeBtn->setProperty("filterPill", true);
    onionModeBtn->setToolTip(text("洋葱皮叠透对比：调节透明度叠加查看像素偏差"));
    auto* flickerModeBtn = new QPushButton(text("闪烁"), this);
    flickerModeBtn->setObjectName(QStringLiteral("imageFlickerMode"));
    flickerModeBtn->setCheckable(true); flickerModeBtn->setProperty("filterPill", true);
    flickerModeBtn->setToolTip(text("自动闪烁对比：按可调间隔交替切换 A 与 B 快速捕捉细微改动"));
    auto* viewGroup = new QButtonGroup(this);
    viewGroup->setExclusive(true);
    viewGroup->addButton(diffModeBtn, 0); viewGroup->addButton(splitModeBtn, 1);
    viewGroup->addButton(onionModeBtn, 2); viewGroup->addButton(flickerModeBtn, 3);
    connect(viewGroup, &QButtonGroup::idClicked, viewport_, &ImageViewportController::setViewMode);

    autoAlignButton_ = new QPushButton(text("自动对齐"), this);
    autoAlignButton_->setObjectName(QStringLiteral("imageAutoAlignButton"));
    autoAlignButton_->setIcon(apptheme::icon(apptheme::IconId::Format));
    autoAlignButton_->setIconSize(QSize(14, 14));
    autoAlignButton_->setProperty("compactAction", true);
    autoAlignButton_->setToolTip(text("自动计算最佳像素偏移 (X, Y) 并重新比较"));
    metadataToggleButton_ = new QPushButton(text("元数据"), this);
    metadataToggleButton_->setObjectName(QStringLiteral("imageMetadataToggle"));
    metadataToggleButton_->setIcon(apptheme::icon(apptheme::IconId::Info));
    metadataToggleButton_->setIconSize(QSize(14, 14));
    metadataToggleButton_->setCheckable(true);
    metadataToggleButton_->setProperty("compactAction", true);
    metadataToggleButton_->setToolTip(text("展开/收起 EXIF、DPI、色深与色彩空间并排对照面板"));
    startButton_->setText(text("重新比较"));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    cancelButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    previousRegionButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    nextRegionButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    saveDifferenceButton_->setIcon(apptheme::icon(apptheme::IconId::Save));
    zoomOutButton_->setIcon(apptheme::icon(apptheme::IconId::ZoomOut));
    zoomInButton_->setIcon(apptheme::icon(apptheme::IconId::ZoomIn));
    fitButton_->setIcon(apptheme::icon(apptheme::IconId::FitView));
    rotateLeftButton_->setIcon(apptheme::icon(apptheme::IconId::RotateLeft));
    rotateRightButton_->setIcon(apptheme::icon(apptheme::IconId::RotateRight));
    flipHorizontalButton_->setIcon(apptheme::icon(apptheme::IconId::FlipHorizontal));
    flipVerticalButton_->setIcon(apptheme::icon(apptheme::IconId::FlipVertical));
    for (QPushButton* ib : {startButton_, cancelButton_, swapButton_,
                            previousRegionButton_, nextRegionButton_, saveDifferenceButton_,
                            zoomOutButton_, zoomInButton_, fitButton_,
                            rotateLeftButton_, rotateRightButton_,
                            flipHorizontalButton_, flipVerticalButton_}) {
        ib->setIconSize(QSize(14, 14));
    }
    auto* modeSeg = new SegmentedGroup(this);
    modeSeg->setObjectName(QStringLiteral("imageViewModeSegment"));
    modeSeg->setButtons({diffModeBtn, splitModeBtn, onionModeBtn, flickerModeBtn});
    controls->addWidget(modeSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(autoAlignButton_, ResponsiveCommandBar::Secondary, text("自动对齐"));
    controls->addButton(metadataToggleButton_, ResponsiveCommandBar::Secondary, text("元数据"));
    controls->addButton(advancedButton, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Essential, text("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));

    auto* advRow = new QWidget(this);
    advRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    advRow->setVisible(false);

    ignoreColorCheck_ = new ToggleSwitch(text("忽略颜色"), this);
    ignoreColorCheck_->setObjectName(QStringLiteral("imageIgnoreColorCheck"));
    ignoreColorCheck_->setToolTip(text("忽略匹配指定颜色的像素，不计入差异统计与差异区域"));
    ignoreColorBtn_ = new QPushButton(this);
    ignoreColorBtn_->setObjectName(QStringLiteral("imageIgnoreColorButton"));
    ignoreColorBtn_->setProperty("compactAction", true);
    ignoreColorBtn_->setToolTip(text("点击选择忽略颜色；也可在图像预览区右键拾取当前像素颜色"));
    ignoreTolSpin_ = new QSpinBox(this);
    ignoreTolSpin_->setObjectName(QStringLiteral("imageIgnoreTolerance"));
    ignoreTolSpin_->setRange(0, 255); ignoreTolSpin_->setSuffix(text(" / 255"));
    updateIgnoreColorBtn();
    diffModeCombo_ = new QComboBox(this); diffModeCombo_->setObjectName(QStringLiteral("imageDiffModeCombo"));
    diffModeCombo_->addItems({text("差异高亮"), text("强度热图 (Mismatch)"), text("像素异或 (XOR)")});
    channelCombo_ = new QComboBox(this); channelCombo_->setObjectName(QStringLiteral("imageChannelCombo"));
    channelCombo_->addItems({text("RGBA 全通道"), text("仅 R 通道"), text("仅 G 通道"), text("仅 B 通道"), text("仅 Alpha 通道")});
    perceptualToggle_ = new ToggleSwitch(text("感知容差"), this);
    perceptualToggle_->setObjectName(QStringLiteral("imagePerceptualTolerance"));
    perceptualToggle_->setToolTip(text("启用感知色差与 1px 抗锯齿边缘降噪，减少压缩或亚像素渲染噪点误报"));

    offsetXSpin_ = new QSpinBox(this); offsetXSpin_->setObjectName(QStringLiteral("imageOffsetX")); offsetXSpin_->setRange(-4096, 4096); offsetXSpin_->setSuffix(text(" px"));
    offsetYSpin_ = new QSpinBox(this); offsetYSpin_->setObjectName(QStringLiteral("imageOffsetY")); offsetYSpin_->setRange(-4096, 4096); offsetYSpin_->setSuffix(text(" px"));
    auto makeNudge = [this](const QString& lbl, int dx, int dy) {
        auto* btn = new QPushButton(lbl, this); btn->setProperty("compactAction", true);
        connect(btn, &QPushButton::clicked, this, [this, dx, dy]() {
            if (dx == 0 && dy == 0) { offsetXSpin_->setValue(0); offsetYSpin_->setValue(0); }
            else { offsetXSpin_->setValue(offsetXSpin_->value() + dx); offsetYSpin_->setValue(offsetYSpin_->value() + dy); }
            if (!comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) startCompare();
        });
        offsetNudgeButtons_.append(btn);
        return btn;
    };

    leftRotationCombo_ = makeRotationCombo(QStringLiteral("imageLeftRotation"), this);
    leftFlipHCheck_ = new ToggleSwitch(text("横翻"), this); leftFlipHCheck_->setObjectName(QStringLiteral("imageLeftFlipH"));
    leftFlipVCheck_ = new ToggleSwitch(text("纵翻"), this); leftFlipVCheck_->setObjectName(QStringLiteral("imageLeftFlipV"));
    rightRotationCombo_ = makeRotationCombo(QStringLiteral("imageRightRotation"), this);
    rightFlipHCheck_ = new ToggleSwitch(text("横翻"), this); rightFlipHCheck_->setObjectName(QStringLiteral("imageRightFlipH"));
    rightFlipVCheck_ = new ToggleSwitch(text("纵翻"), this); rightFlipVCheck_->setObjectName(QStringLiteral("imageRightFlipV"));
    resetSideTransformsButton_ = new QPushButton(text("重置单侧变换"), this);
    resetSideTransformsButton_->setObjectName(QStringLiteral("imageResetSideTransforms"));
    resetSideTransformsButton_->setProperty("compactAction", true);

    const auto makeRuleRow = [](const QList<QWidget*>& ws) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(8);
        for (QWidget* x : ws) l->addWidget(x);
        l->addStretch(1);
        return w;
    };
    rulesDialog_ = new SessionRulesDialog(text("图像比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("imageRulesDialog"));
    auto* t1 = new QWidget(rulesDialog_);
    auto* t1Lay = new QVBoxLayout(t1); t1Lay->setContentsMargins(0, 0, 0, 0); t1Lay->setSpacing(10);
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(text("容差与差异通道"), {
        makeRuleRow({new QLabel(text("通道容差")), toleranceSpin_, perceptualToggle_, alphaCheck_}),
        makeRuleRow({new QLabel(text("差异模式")), diffModeCombo_, new QLabel(text("比较通道")), channelCombo_})
    }, t1));
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(text("忽略特定颜色"), {
        makeRuleRow({ignoreColorCheck_, ignoreColorBtn_, new QLabel(text("忽略容差")), ignoreTolSpin_})
    }, t1));
    rulesDialog_->addTab(text("容差与通道"), t1);

    auto* t2 = new QWidget(rulesDialog_);
    auto* t2Lay = new QVBoxLayout(t2); t2Lay->setContentsMargins(0, 0, 0, 0); t2Lay->setSpacing(10);
    t2Lay->addWidget(SessionRulesDialog::createGroupCard(text("右侧像素偏移对齐"), {
        makeRuleRow({new QLabel(text("X 偏移")), offsetXSpin_, makeNudge(text("-10"), -10, 0), makeNudge(text("-1"), -1, 0), makeNudge(text("+1"), 1, 0), makeNudge(text("+10"), 10, 0)}),
        makeRuleRow({new QLabel(text("Y 偏移")), offsetYSpin_, makeNudge(text("-10"), 0, -10), makeNudge(text("-1"), 0, -1), makeNudge(text("+1"), 0, 1), makeNudge(text("+10"), 0, 10), makeNudge(text("归零"), 0, 0)})
    }, t2));
    rulesDialog_->addTab(text("对齐偏移"), t2);

    auto* t3 = new QWidget(rulesDialog_);
    auto* t3Lay = new QVBoxLayout(t3); t3Lay->setContentsMargins(0, 0, 0, 0); t3Lay->setSpacing(10);
    t3Lay->addWidget(SessionRulesDialog::createGroupCard(text("单侧比对变换"), {
        makeRuleRow({new QLabel(text("左侧变换")), leftRotationCombo_, leftFlipHCheck_, leftFlipVCheck_}),
        makeRuleRow({new QLabel(text("右侧变换")), rightRotationCombo_, rightFlipHCheck_, rightFlipVCheck_}),
        makeRuleRow({resetSideTransformsButton_})
    }, t3));
    rulesDialog_->addTab(text("单侧旋转翻转"), t3);

    auto* previewControls = new ResponsiveCommandBar(QStringLiteral("imagePreviewCommandBar"), this);
    previewControls->setProperty("flatActionBar", true);
    previewControls->addButton(previousRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addButton(nextRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addSeparator(ResponsiveCommandBar::Essential);
    previewControls->addButton(zoomOutButton_, ResponsiveCommandBar::Essential, text("缩小"));
    previewControls->addButton(zoomInButton_, ResponsiveCommandBar::Essential, text("放大"));
    previewControls->addButton(fitButton_, ResponsiveCommandBar::Essential, text("适应"));
    previewControls->addSeparator(ResponsiveCommandBar::WideOnly);
    previewControls->addButton(rotateLeftButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(rotateRightButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(flipHorizontalButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(flipVerticalButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addSeparator(ResponsiveCommandBar::Secondary);
    previewControls->addButton(saveDifferenceButton_, ResponsiveCommandBar::Secondary, text("保存差异图"));
    previewControls->addWidget(regionStateLabel, 1); previewControls->addWidget(previewStateLabel, 1);

    const auto wb = imagecomparepage_detail::buildDifferenceSplitter(
        this, leftImageLabel_, leftScroll_, rightImageLabel_, rightScroll_,
        differenceImageLabel_, differenceScroll_, previewControls,
        [this]() { if (viewport_->fitToWindow()) viewport_->refreshPreviews(); });
    toleranceQuickSlider_ = wb.toleranceSlider; toleranceQuickValue_ = wb.toleranceValueLabel;
    perceptualQuickToggle_ = wb.perceptualQuickToggle;
    zoomQuickSlider_ = wb.zoomSlider; zoomQuickValue_ = wb.zoomValueLabel;
    quickFitButton_ = wb.fitButton; sizeMismatchBanner_ = wb.sizeMismatchBanner;
    legendLabel_ = wb.legendLabel;
    regionSummaryLabel_ = wb.summaryLabel; regionList_ = wb.regionList;

    auto* blendPane = new QWidget(this); blendPane->setObjectName(QStringLiteral("imageBlendPane"));
    auto* blendLayout = new QVBoxLayout(blendPane); blendLayout->setContentsMargins(0, 0, 0, 0); blendLayout->setSpacing(6);
    auto* blendCanvas = new ImageBlendCanvas(blendPane);
    auto* blendSliderBar = new QWidget(blendPane);
    auto* sliderRow = new QHBoxLayout(blendSliderBar); sliderRow->setContentsMargins(8, 2, 8, 2); sliderRow->setSpacing(8);
    auto* blendSliderLabel = new QLabel(text("卷帘位置：50%"), blendSliderBar); blendSliderLabel->setObjectName(QStringLiteral("imageBlendLabel"));
    auto* blendSlider = new QSlider(Qt::Horizontal, blendSliderBar); blendSlider->setObjectName(QStringLiteral("imageBlendSlider"));
    blendSlider->setRange(5, 95); blendSlider->setValue(50);
    sliderRow->addWidget(blendSliderLabel); sliderRow->addWidget(blendSlider, 1);

    auto* flickerBar = new QWidget(blendPane); flickerBar->setObjectName(QStringLiteral("imageFlickerBar"));
    auto* flickerRow = new QHBoxLayout(flickerBar); flickerRow->setContentsMargins(8, 2, 8, 2); flickerRow->setSpacing(8);
    auto* flickerPlayPause = new QPushButton(text("暂停"), flickerBar); flickerPlayPause->setObjectName(QStringLiteral("imageFlickerPlayPause")); flickerPlayPause->setProperty("compactAction", true);
    auto* flickerStep = new QPushButton(text("单步切换 A/B"), flickerBar); flickerStep->setObjectName(QStringLiteral("imageFlickerStep")); flickerStep->setProperty("compactAction", true);
    auto* flickerInterval = new QSpinBox(flickerBar); flickerInterval->setObjectName(QStringLiteral("imageFlickerInterval"));
    flickerInterval->setRange(150, 2000); flickerInterval->setSingleStep(50); flickerInterval->setValue(500); flickerInterval->setSuffix(text(" ms"));
    auto* flickerState = new QLabel(text("当前显示：A"), flickerBar); flickerState->setObjectName(QStringLiteral("imageFlickerState"));
    flickerRow->addWidget(flickerPlayPause); flickerRow->addWidget(flickerStep);
    flickerRow->addWidget(new QLabel(text("闪烁间隔"), flickerBar)); flickerRow->addWidget(flickerInterval);
    flickerRow->addWidget(flickerState); flickerRow->addStretch(1); flickerBar->setVisible(false);
    blendLayout->addWidget(blendCanvas, 1); blendLayout->addWidget(blendSliderBar); blendLayout->addWidget(flickerBar);

    auto* viewportStack = new QStackedWidget(this); viewportStack->setObjectName(QStringLiteral("imageViewportStack"));
    viewportStack->addWidget(wb.splitter); viewportStack->addWidget(blendPane); viewportStack->setCurrentIndex(0);
    setProperty("imageViewMode", 0); setProperty("imageFlickerShowingRight", false);

    metadataPanel_ = new ImageMetadataPanel(this); metadataPanel_->setVisible(false);
    auto* pixelBar = new QWidget(this); pixelBar->setObjectName(QStringLiteral("imagePixelBar")); pixelBar->setMinimumHeight(26);
    auto* pixelLayout = new QHBoxLayout(pixelBar); pixelLayout->setContentsMargins(10, 3, 10, 3); pixelLayout->setSpacing(6);
    auto* leftSwatch = new ColorSwatchWidget(pixelBar); leftSwatch->setObjectName(QStringLiteral("imageLeftPixelSwatch")); leftSwatch->setFixedSize(16, 16); leftSwatch->setCornerRadius(4.0);
    auto* rightSwatch = new ColorSwatchWidget(pixelBar); rightSwatch->setObjectName(QStringLiteral("imageRightPixelSwatch")); rightSwatch->setFixedSize(16, 16); rightSwatch->setCornerRadius(4.0);
    auto* pixelInfo = new QLabel(pixelBar); pixelInfo->setObjectName(QStringLiteral("imagePixelInfo")); pixelInfo->setFont(apptheme::monoFont(8)); pixelInfo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    pixelLayout->addWidget(new QLabel(text("A"), pixelBar)); pixelLayout->addWidget(leftSwatch);
    pixelLayout->addWidget(new QLabel(text("B"), pixelBar)); pixelLayout->addWidget(rightSwatch); pixelLayout->addWidget(pixelInfo, 1);

    auto* sessionContent = new QWidget(this); sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* contentLayout = new QVBoxLayout(sessionContent); contentLayout->setContentsMargins(0, 0, 0, 0); contentLayout->setSpacing(2);
    contentLayout->addWidget(viewportStack, 1); contentLayout->addWidget(imageMetadataRow);
    contentLayout->addWidget(metadataPanel_); contentLayout->addWidget(previewControls); contentLayout->addWidget(pixelBar);
    emptyOverlay_ = new EmptyStateOverlay(viewportStack);
    emptyOverlay_->setIcon(apptheme::IconId::ImageCompare);
    emptyOverlay_->setTitle(text("开始图像比较"));
    emptyOverlay_->setDescription(text("拖入两张 PNG / JPG / WebP / BMP / TIFF / SVG 图像，支持差异热图、卷帘、洋葱皮与闪烁比对"));
    emptyOverlay_->setAction(text("选择左侧图像"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(viewportStack);

    ImageViewportController::Widgets vw{
        this, leftImageLabel_, rightImageLabel_, differenceImageLabel_,
        leftScroll_, rightScroll_, differenceScroll_, channelCombo_, offsetXSpin_, offsetYSpin_,
        viewportStack, blendCanvas, blendSliderBar, blendSlider, blendSliderLabel,
        flickerBar, flickerPlayPause, flickerState, flickerController_,
        leftSwatch, rightSwatch, pixelInfo, regionStateLabel, previewStateLabel,
        zoomQuickSlider_, zoomQuickValue_, regionList_
    };
    viewport_->setWidgets(vw);
    viewport_->setOptionsProvider([this]() { return currentOptions(); });
    viewport_->setBusyProvider([this]() { return busy(); });
    viewport_->setIgnoreColorHandler([this](const QColor& c) {
        setIgnoreColor(c, true);
        if (canRecompare() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    });
    viewport_->resetPixelInfo();
    viewport_->connectScrollSync();
    for (QLabel* lbl : {leftImageLabel_, rightImageLabel_, differenceImageLabel_}) { lbl->setMouseTracking(true); lbl->installEventFilter(this); }
    for (QScrollArea* sa : {leftScroll_, rightScroll_, differenceScroll_}) sa->viewport()->installEventFilter(this);

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(advRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, statusBar, this);
    workflowux::SessionShellCommands cmds;
    cmds.session = {{QString(), nullptr, startAction_}, {QString(), nullptr, cancelAction_}};
    cmds.file = {{QString(), nullptr, leftBrowseAction_}, {QString(), nullptr, rightBrowseAction_},
                 {QString(), nullptr, saveDifferenceAction_}, {QString(), nullptr, printPreviewAction_},
                 {QString(), nullptr, exportPdfAction_}};
    auto btnAct = [this](const QString& lbl, QPushButton* b) { auto* a = new QAction(lbl, this); connect(a, &QAction::triggered, b, &QPushButton::click); return a; };
    auto copyAct = [this](const char* lbl, bool which, const char* msg) {
        auto* a = new QAction(text(lbl), this);
        connect(a, &QAction::triggered, this, [this, which, msg]() {
            const QImage& img = which ? viewport_->rightImage() : viewport_->leftImage();
            if (!img.isNull()) { QApplication::clipboard()->setImage(viewport_->transformedPreview(img)); statusLabel_->setText(text(msg)); }
        });
        return a;
    };
    auto* copyDiffAct = new QAction(text("复制差异图到剪贴板"), this);
    connect(copyDiffAct, &QAction::triggered, this, [this]() {
        if (!viewport_->diffImage().isNull()) { QApplication::clipboard()->setImage(viewport_->transformedPreview(viewport_->diffImage(), false)); statusLabel_->setText(text("已复制差异图到剪贴板。")); }
    });
    cmds.edit = {{QString(), nullptr, btnAct(text("自动对齐偏移"), autoAlignButton_)}, {QString(), nullptr, btnAct(text("向左旋转"), rotateLeftButton_)},
                 {QString(), nullptr, btnAct(text("向右旋转"), rotateRightButton_)}, {QString(), nullptr, btnAct(text("水平翻转"), flipHorizontalButton_)},
                 {QString(), nullptr, btnAct(text("垂直翻转"), flipVerticalButton_)},
                 {QString(), nullptr, copyAct("复制左侧图像到剪贴板", false, "已复制左侧图像到剪贴板。")},
                 {QString(), nullptr, copyAct("复制右侧图像到剪贴板", true, "已复制右侧图像到剪贴板。")},
                 {QString(), nullptr, copyDiffAct}};
    cmds.search = {{QString(), nullptr, btnAct(text("上一处"), previousRegionButton_)}, {QString(), nullptr, btnAct(text("下一处"), nextRegionButton_)}};
    cmds.view = {{QString(), nullptr, btnAct(text("放大"), zoomInButton_)}, {QString(), nullptr, btnAct(text("缩小"), zoomOutButton_)},
                 {QString(), nullptr, btnAct(text("适合窗口"), fitButton_)}, {QString(), nullptr, btnAct(text("元数据与 EXIF 对照"), metadataToggleButton_)}};
    auto* layout = new QVBoxLayout(this); layout->setContentsMargins(0, 0, 0, 0); layout->setSpacing(0);
    workflowux::installSessionShell(static_cast<QVBoxLayout*>(shell->layout()), shell, text("图像像素比较"), cmds, menus);
    layout->addWidget(shell, 1); statusLabel_->setWordWrap(true);

    connect(startAction_, &QAction::triggered, this, &ImageComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &ImageComparePage::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &ImageComparePage::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &ImageComparePage::browseRight);
    connect(saveDifferenceAction_, &QAction::triggered, saveDifferenceButton_, &QPushButton::click);
    connect(printPreviewAction_, &QAction::triggered, this, &ImageComparePage::printPreview);
    connect(exportPdfAction_, &QAction::triggered, this, &ImageComparePage::promptExportPdf);
    connect(blendSlider, &QSlider::valueChanged, this, [this, blendCanvas, blendSliderLabel](int val) {
        blendCanvas->setRatio(val);
        blendSliderLabel->setText(viewport_->viewMode() == 1 ? text("卷帘位置：%1%").arg(val) : text("洋葱皮透明度：%1%").arg(val));
    });
    blendCanvas->setRatioChangedHandler([blendSlider, blendSliderLabel](int val) {
        const QSignalBlocker b(blendSlider); blendSlider->setValue(val);
        blendSliderLabel->setText(text("卷帘位置：%1%").arg(val));
    });
    connect(flickerPlayPause, &QPushButton::clicked, flickerController_, &ImageFlickerController::togglePlaying);
    connect(flickerStep, &QPushButton::clicked, flickerController_, &ImageFlickerController::stepOnce);
    connect(flickerInterval, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int ms) { flickerController_->setIntervalMs(ms); notifyInputsChanged(); });
    connect(flickerController_, &ImageFlickerController::showingSideChanged, this, [this, blendCanvas](bool showRight) {
        blendCanvas->setFlickerShowRight(showRight); setProperty("imageFlickerShowingRight", showRight); viewport_->updateFlickerControls();
    });
    connect(flickerController_, &ImageFlickerController::stateChanged, viewport_, &ImageViewportController::updateFlickerControls);
    connect(diffModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) startCompare();
    });
    connect(channelCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        notifyInputsChanged();
        viewport_->refreshPreviews();
        if (viewport_->lastInspectedPos().x() >= 0) {
            viewport_->inspectPixel(viewport_->lastInspectedPos().x(), viewport_->lastInspectedPos().y());
        }
        if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) {
            startCompare();
        }
    });
    connect(offsetXSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, blendCanvas](int) { notifyInputsChanged(); blendCanvas->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value())); });
    connect(offsetYSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, blendCanvas](int) { notifyInputsChanged(); blendCanvas->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value())); });
    for (QComboBox* rot : {leftRotationCombo_, rightRotationCombo_}) connect(rot, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { triggerSideTransformRecompare(); });
    for (QCheckBox* fl : {leftFlipHCheck_, leftFlipVCheck_, rightFlipHCheck_, rightFlipVCheck_}) connect(fl, &QCheckBox::toggled, this, [this](bool) { triggerSideTransformRecompare(); });
    connect(resetSideTransformsButton_, &QPushButton::clicked, this, [this]() {
        if (busy()) return;
        const QSignalBlocker b1(leftRotationCombo_), b2(rightRotationCombo_), b3(leftFlipHCheck_), b4(leftFlipVCheck_), b5(rightFlipHCheck_), b6(rightFlipVCheck_);
        leftRotationCombo_->setCurrentIndex(0); rightRotationCombo_->setCurrentIndex(0);
        leftFlipHCheck_->setChecked(false); leftFlipVCheck_->setChecked(false); rightFlipHCheck_->setChecked(false); rightFlipVCheck_->setChecked(false);
        triggerSideTransformRecompare();
    });
    auto* liveTimer = new QTimer(this); liveTimer->setSingleShot(true); liveTimer->setInterval(180);
    connect(liveTimer, &QTimer::timeout, this, [this]() {
        if (!busy() && !restoring_ && !viewport_->leftImage().isNull() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    });
    auto schedLive = [this, liveTimer]() {
        notifyInputsChanged();
        if (!busy() && !restoring_ && !viewport_->leftImage().isNull() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) liveTimer->start();
    };
    connect(toleranceSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, schedLive](int v) {
        if (toleranceQuickSlider_) { const QSignalBlocker b(toleranceQuickSlider_); toleranceQuickSlider_->setValue(v); }
        if (toleranceQuickValue_) toleranceQuickValue_->setText(QStringLiteral("%1 / 255").arg(v));
        schedLive();
    });
    if (toleranceQuickSlider_) connect(toleranceQuickSlider_, &QSlider::valueChanged, this, [this](int v) {
        if (toleranceQuickValue_) toleranceQuickValue_->setText(QStringLiteral("%1 / 255").arg(v));
        if (toleranceSpin_->value() != v) toleranceSpin_->setValue(v);
    });
    zoomDebounceTimer_ = new QTimer(this); zoomDebounceTimer_->setSingleShot(true); zoomDebounceTimer_->setInterval(32);
    connect(zoomDebounceTimer_, &QTimer::timeout, this, [this]() { viewport_->refreshPreviews(); });
    if (zoomQuickSlider_) {
        connect(zoomQuickSlider_, &QSlider::valueChanged, this, [this](int v) {
            viewport_->setFitToWindow(false); viewport_->setZoomPercent(v);
            if (zoomQuickValue_) zoomQuickValue_->setText(text("%1%").arg(v));
            if (zoomQuickSlider_->isSliderDown()) zoomDebounceTimer_->start();
            else { zoomDebounceTimer_->stop(); viewport_->refreshPreviews(); }
        });
        connect(zoomQuickSlider_, &QSlider::sliderReleased, this, [this]() {
            if (zoomDebounceTimer_->isActive()) { zoomDebounceTimer_->stop(); viewport_->refreshPreviews(); }
        });
    }
    if (quickFitButton_) connect(quickFitButton_, &QPushButton::clicked, viewport_, &ImageViewportController::fitPreviews);
    if (regionList_) connect(regionList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= viewport_->regions().size() || row == viewport_->currentRegionIndex()) return;
        viewport_->setCurrentRegionIndex(row); viewport_->refreshPreviews(); viewport_->centerCurrentRegion();
    });
    connect(alphaCheck_, &QCheckBox::toggled, this, [schedLive](bool) { schedLive(); });
    connect(perceptualToggle_, &QCheckBox::toggled, this, [this, schedLive](bool checked) {
        if (perceptualQuickToggle_ && perceptualQuickToggle_->isChecked() != checked) {
            const QSignalBlocker b(perceptualQuickToggle_);
            perceptualQuickToggle_->setChecked(checked);
        }
        schedLive();
        if (viewport_->lastInspectedPos().x() >= 0) {
            viewport_->inspectPixel(viewport_->lastInspectedPos().x(), viewport_->lastInspectedPos().y());
        }
    });
    if (perceptualQuickToggle_) {
        connect(perceptualQuickToggle_, &QCheckBox::toggled, this, [this](bool checked) {
            if (perceptualToggle_ && perceptualToggle_->isChecked() != checked) {
                perceptualToggle_->setChecked(checked);
            }
        });
    }
    connect(ignoreColorCheck_, &QCheckBox::toggled, this, [this, schedLive]() { schedLive(); if (viewport_->lastInspectedPos().x() >= 0) viewport_->inspectPixel(viewport_->lastInspectedPos().x(), viewport_->lastInspectedPos().y()); });
    connect(ignoreTolSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, schedLive]() { schedLive(); if (viewport_->lastInspectedPos().x() >= 0) viewport_->inspectPixel(viewport_->lastInspectedPos().x(), viewport_->lastInspectedPos().y()); });
    connect(ignoreColorBtn_, &QPushButton::clicked, this, &ImageComparePage::pickIgnoreColor);
    connect(leftEdit_, &QLineEdit::textChanged, this, &ImageComparePage::notifyInputsChanged);
    connect(rightEdit_, &QLineEdit::textChanged, this, &ImageComparePage::notifyInputsChanged);
    for (QLineEdit* e : {leftEdit_, rightEdit_}) connect(e, &QLineEdit::returnPressed, this, [this]() { if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare(); });
    connect(leftButton_, &QPushButton::clicked, this, &ImageComparePage::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ImageComparePage::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ImageComparePage::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ImageComparePage::cancelCompare);
    connect(autoAlignButton_, &QPushButton::clicked, this, &ImageComparePage::runAutoAlign);
    connect(metadataToggleButton_, &QPushButton::toggled, this, [this, imageMetadataRow](bool ch) { imageMetadataRow->setVisible(ch); setMetadataPanelVisible(ch); });
    connect(zoomInButton_, &QPushButton::clicked, viewport_, &ImageViewportController::zoomIn);
    connect(zoomOutButton_, &QPushButton::clicked, viewport_, &ImageViewportController::zoomOut);
    connect(fitButton_, &QPushButton::clicked, viewport_, &ImageViewportController::fitPreviews);
    connect(rotateLeftButton_, &QPushButton::clicked, viewport_, &ImageViewportController::rotateLeft);
    connect(rotateRightButton_, &QPushButton::clicked, viewport_, &ImageViewportController::rotateRight);
    connect(flipHorizontalButton_, &QPushButton::clicked, viewport_, &ImageViewportController::flipHorizontalToggle);
    connect(flipVerticalButton_, &QPushButton::clicked, viewport_, &ImageViewportController::flipVerticalToggle);
    connect(previousRegionButton_, &QPushButton::clicked, viewport_, &ImageViewportController::previousRegion);
    connect(nextRegionButton_, &QPushButton::clicked, viewport_, &ImageViewportController::nextRegion);
    connect(saveDifferenceButton_, &QPushButton::clicked, this, &ImageComparePage::saveDifferenceImage);
    connect(swapButton_, &QPushButton::clicked, this, &ImageComparePage::swapSides);
    connect(advancedButton, &QToolButton::toggled, this, [this, advancedButton](bool ch) {
        workflowux::setDisclosureButton(advancedButton, ch);
        if (!rulesDialog_) return;
        if (ch) rulesDialog_->openRules();
        else if (rulesDialog_->isVisible()) rulesDialog_->reject();
    });
    connect(rulesDialog_, &QDialog::finished, this, [advancedButton](int) {
        if (advancedButton && advancedButton->isChecked()) advancedButton->setChecked(false);
    });

    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    workflowux::configureExport(saveDifferenceButton_, text("原始 PNG 差异图，不包含黄色导航框"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_, previousRegionButton_, nextRegionButton_);
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_, diffModeBtn, advancedButton,
                                swapButton_, startButton_, cancelButton_, toleranceSpin_, alphaCheck_,
                                previousRegionButton_, nextRegionButton_, saveDifferenceButton_, differenceScroll_});
    viewport_->updatePreviewState(); viewport_->updateRegionState(); viewport_->updateFlickerControls();
    setPreview(false); setRunning(false);
    resizeTimer_ = new QTimer(this); resizeTimer_->setSingleShot(true); resizeTimer_->setInterval(50);
    connect(resizeTimer_, &QTimer::timeout, this, [this]() { if (viewport_->fitToWindow() && !viewport_->leftImage().isNull()) viewport_->refreshPreviews(); });
}

ImageComparePage::~ImageComparePage()
{
    if (resizeTimer_) resizeTimer_->stop();
    if (zoomDebounceTimer_) zoomDebounceTimer_->stop();
    if (flickerController_) flickerController_->setActive(false);
    if (runner_) runner_->cancelAndWait();
}

bool ImageComparePage::eventFilter(QObject* watched, QEvent* event)
{
    if (viewport_ && viewport_->handleEventFilter(watched, event)) return true;
    return QWidget::eventFilter(watched, event);
}

void ImageComparePage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (!viewport_->fitToWindow() || viewport_->leftImage().isNull() || !resizeTimer_) return;
    resizeTimer_->start();
}

bool ImageComparePage::busy() const { return runner_ && runner_->isBusy(); }
void ImageComparePage::notifyInputsChanged() { if (!restoring_) emit inputsChanged(); }
bool ImageComparePage::canRecompare() const { return !busy(); }
void ImageComparePage::recompare() { if (canRecompare()) startCompare(); }
QString ImageComparePage::inputPath(bool rightSide) const { return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed(); }
void ImageComparePage::setInputPath(bool rightSide, const QString& path) { if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path); }
void ImageComparePage::setDropStatus(const QString& message) { statusLabel_->setText(message); }
bool ImageComparePage::rejectBusyDrop() { if (!busy()) return false; setDropStatus(text("图片比较正在运行，请等待任务结束后再替换输入。")); return true; }
std::optional<bool> ImageComparePage::dropSide(const QPoint& globalPos) const { return workflowux::resolveDropSide(this, globalPos, {leftScroll_, leftImageLabel_, leftEdit_, leftButton_}, {rightScroll_, rightImageLabel_, rightEdit_, rightButton_}); }
void ImageComparePage::runCompare() { startCompare(); }
void ImageComparePage::inspectPixel(int x, int y) { viewport_->inspectPixel(x, y); }
void ImageComparePage::stepFlicker() { if (flickerController_) flickerController_->stepOnce(); }
void ImageComparePage::setFlickerPlaying(bool playing) { if (flickerController_) flickerController_->setPlaying(playing); }
bool ImageComparePage::canPrint() const { return !busy() && (!viewport_->leftImage().isNull() || !viewport_->rightImage().isNull() || !viewport_->diffImage().isNull()); }

bool ImageComparePage::openWorkflowPair(const QString& leftPath, const QString& rightPath, bool autoStart)
{
    if (busy()) return false;
    setInputPath(false, leftPath); setInputPath(true, rightPath);
    if (autoStart) recompare();
    return true;
}

bool ImageComparePage::handleDropPaths(const QStringList& paths, QWidget* target, const QPointF& position, std::optional<bool> forcedSide)
{
    if (rejectBusyDrop()) return true;
    std::optional<bool> side = forcedSide;
    if (!side && target && position.x() >= 0 && position.y() >= 0) side = dropSide(target->mapToGlobal(position.toPoint()));
    dropFiles(paths, side);
    return true;
}

void ImageComparePage::bindHostSignals(QObject* receiver, const std::function<void()>& onInputsChanged, const std::function<void()>& onBusyChanged, const std::function<void()>&)
{
    if (!receiver) return;
    if (onInputsChanged) connect(this, &ImageComparePage::inputsChanged, receiver, [onInputsChanged]() { onInputsChanged(); });
    if (onBusyChanged) connect(this, &ImageComparePage::busyChanged, receiver, [onBusyChanged]() { onBusyChanged(); });
}

void ImageComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 || !std::all_of(paths.cbegin(), paths.cend(), [](const QString& p) { return QFileInfo(p).isFile(); })) {
        setDropStatus(text("请拖入一个或两个本地图片文件。")); return;
    }
    if (paths.size() == 2) { setInputPath(false, paths.first()); setInputPath(true, paths.last()); }
    else setInputPath(side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty()), paths.first());
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

bool ImageComparePage::previewWorkflowSingleSide(bool rightSide, const QString& path) { previewSingleSide(rightSide, path); return true; }

void ImageComparePage::previewSingleSide(bool rightSide, const QString& path)
{
    if (busy() || path.isEmpty()) return;
    setInputPath(rightSide, path); setInputPath(!rightSide, QString());
    setRunning(true);
    statusLabel_->setText(text("正在加载单侧图像：%1...").arg(QFileInfo(path).fileName()));
    QPointer<ImageComparePage> self(this);
    const bool started = runner_->startSingleSidePreview(path, [self, rightSide, path](bool canceled, bool ok, const QImage& img,
                                                                  const imagecompare::ImageMetadata& sideMeta,
                                                                  const QString& csFallback) {
        if (!self) return;
        self->setRunning(false);
        if (canceled) { self->statusLabel_->setText(text("单侧图像预览已取消。")); return; }
        if (self->inputPath(rightSide) != path.trimmed()) return;
        if (!ok || img.isNull()) { self->statusLabel_->setText(text("无法解码单侧图像：") + QFileInfo(path).fileName()); return; }
        self->comparedLeftPath_ = rightSide ? QString() : path; self->comparedRightPath_ = rightSide ? path : QString();
        self->leftMetadata_ = rightSide ? imagecompare::ImageMetadata() : sideMeta;
        self->rightMetadata_ = rightSide ? sideMeta : imagecompare::ImageMetadata();
        if (self->metadataPanel_) self->metadataPanel_->setMetadata(self->leftMetadata_, self->rightMetadata_, rightSide ? QString() : csFallback, rightSide ? csFallback : QString());
        const QSize trueSz(sideMeta.width > 0 ? sideMeta.width : img.width(), sideMeta.height > 0 ? sideMeta.height : img.height());
        self->viewport_->setImages(rightSide ? QImage() : img, rightSide ? img : QImage(), QImage(),
                                   rightSide ? QSize() : trueSz, rightSide ? trueSz : QSize(), trueSz, QPoint(0, 0), {}, 0, 0);
        self->comparedPageIndex_ = 0; self->totalPageCount_ = qMax(1, sideMeta.pageCount);
        const QString meta = text("%1 × %2；%3").arg(trueSz.width()).arg(trueSz.height()).arg(QFileInfo(path).fileName());
        self->leftMetadataLabel_->setText(rightSide ? text("左侧：空") : (text("左侧：") + meta));
        self->rightMetadataLabel_->setText(rightSide ? (text("右侧：") + meta) : text("右侧：空"));
        self->setPreview(true); self->viewport_->refreshPreviews();
        self->statusLabel_->setText(text("单侧图像预览：%1（另一侧为空）").arg(QFileInfo(path).fileName()));
    });
    if (!started) {
        setRunning(false);
    }
}

QJsonObject ImageComparePage::sessionState() const
{
    return {{QStringLiteral("imageLeftPath"), leftEdit_->text()}, {QStringLiteral("imageRightPath"), rightEdit_->text()},
            {QStringLiteral("imageTolerance"), toleranceSpin_->value()}, {QStringLiteral("imageCompareAlpha"), alphaCheck_->isChecked()},
            {QStringLiteral("imageIgnoreColorEnabled"), ignoreColorCheck_->isChecked()}, {QStringLiteral("imageIgnoreColor"), ignoreColor_.name(QColor::HexArgb)},
            {QStringLiteral("imageIgnoreTolerance"), ignoreTolSpin_->value()}, {QStringLiteral("imageOffsetX"), offsetXSpin_->value()},
            {QStringLiteral("imageOffsetY"), offsetYSpin_->value()}, {QStringLiteral("imageDiffMode"), diffModeCombo_->currentIndex()},
            {QStringLiteral("imageChannel"), channelCombo_->currentIndex()}, {QStringLiteral("imagePerceptualTolerance"), perceptualToggle_ && perceptualToggle_->isChecked()},
            {QStringLiteral("imageZoomPercent"), viewport_->zoomPercent()},
            {QStringLiteral("imageFitToWindow"), viewport_->fitToWindow()}, {QStringLiteral("imageLeftRotation"), comboRotationDegrees(leftRotationCombo_)},
            {QStringLiteral("imageRightRotation"), comboRotationDegrees(rightRotationCombo_)}, {QStringLiteral("imageLeftFlipH"), leftFlipHCheck_->isChecked()},
            {QStringLiteral("imageLeftFlipV"), leftFlipVCheck_->isChecked()}, {QStringLiteral("imageRightFlipH"), rightFlipHCheck_->isChecked()},
            {QStringLiteral("imageRightFlipV"), rightFlipVCheck_->isChecked()}, {QStringLiteral("imageFlickerIntervalMs"), flickerController_->intervalMs()}};
}

bool ImageComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) { if (error) *error = text("图片任务仍在运行，请等待结束后再恢复会话。"); return false; }
    restoring_ = true;
    leftEdit_->setText(state.value(QStringLiteral("imageLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("imageRightPath")).toString());
    toleranceSpin_->setValue(state.value(QStringLiteral("imageTolerance")).toInt());
    alphaCheck_->setChecked(state.value(QStringLiteral("imageCompareAlpha")).toBool(true));
    ignoreColorCheck_->setChecked(state.value(QStringLiteral("imageIgnoreColorEnabled")).toBool(false));
    const QColor c(state.value(QStringLiteral("imageIgnoreColor")).toString(QStringLiteral("#ffff00ff")));
    ignoreColor_ = c.isValid() ? c : QColor(255, 0, 255, 255);
    ignoreTolSpin_->setValue(state.value(QStringLiteral("imageIgnoreTolerance")).toInt(0));
    offsetXSpin_->setValue(state.value(QStringLiteral("imageOffsetX")).toInt(0));
    offsetYSpin_->setValue(state.value(QStringLiteral("imageOffsetY")).toInt(0));
    const int dm = state.value(QStringLiteral("imageDiffMode")).toInt(0); if (dm >= 0 && dm < diffModeCombo_->count()) diffModeCombo_->setCurrentIndex(dm);
    const int ch = state.value(QStringLiteral("imageChannel")).toInt(0); if (ch >= 0 && ch < channelCombo_->count()) channelCombo_->setCurrentIndex(ch);
    const bool perc = state.value(QStringLiteral("imagePerceptualTolerance")).toBool(false);
    if (perceptualToggle_) perceptualToggle_->setChecked(perc);
    if (perceptualQuickToggle_) perceptualQuickToggle_->setChecked(perc);
    setComboRotationDegrees(leftRotationCombo_, state.value(QStringLiteral("imageLeftRotation")).toInt(0));
    setComboRotationDegrees(rightRotationCombo_, state.value(QStringLiteral("imageRightRotation")).toInt(0));
    leftFlipHCheck_->setChecked(state.value(QStringLiteral("imageLeftFlipH")).toBool(false));
    leftFlipVCheck_->setChecked(state.value(QStringLiteral("imageLeftFlipV")).toBool(false));
    rightFlipHCheck_->setChecked(state.value(QStringLiteral("imageRightFlipH")).toBool(false));
    rightFlipVCheck_->setChecked(state.value(QStringLiteral("imageRightFlipV")).toBool(false));
    setFlickerIntervalMs(state.value(QStringLiteral("imageFlickerIntervalMs")).toInt(500));
    viewport_->setZoomPercent(qBound(25, state.value(QStringLiteral("imageZoomPercent")).toInt(100), 800));
    viewport_->setFitToWindow(state.value(QStringLiteral("imageFitToWindow")).toBool(true));
    viewport_->refreshBlendCanvas(); updateIgnoreColorBtn(); viewport_->updatePreviewState(); viewport_->updateFlickerControls();
    restoring_ = false;
    return true;
}

imagecompare::ImageCompareOptions ImageComparePage::currentOptions() const
{
    imagecompare::ImageCompareOptions opts;
    opts.channelTolerance = toleranceSpin_->value();
    opts.includeAlpha = alphaCheck_->isChecked();
    opts.createDifferenceImage = true;
    opts.ignoreColorEnabled = ignoreColorCheck_ && ignoreColorCheck_->isChecked();
    opts.ignoreColor = ignoreColor_.rgba();
    opts.ignoreTolerance = ignoreTolSpin_ ? ignoreTolSpin_->value() : 0;
    opts.offsetX = offsetXSpin_ ? offsetXSpin_->value() : 0;
    opts.offsetY = offsetYSpin_ ? offsetYSpin_->value() : 0;
    opts.diffMode = static_cast<imagecompare::DiffMode>(diffModeCombo_ ? diffModeCombo_->currentIndex() : 0);
    opts.channelMask = static_cast<imagecompare::ChannelMask>(channelCombo_ ? channelCombo_->currentIndex() : 0);
    opts.perceptualTolerance = perceptualToggle_ && perceptualToggle_->isChecked();
    opts.leftRotationDeg = comboRotationDegrees(leftRotationCombo_);
    opts.rightRotationDeg = comboRotationDegrees(rightRotationCombo_);
    opts.leftFlipH = leftFlipHCheck_ && leftFlipHCheck_->isChecked();
    opts.leftFlipV = leftFlipVCheck_ && leftFlipVCheck_->isChecked();
    opts.rightFlipH = rightFlipHCheck_ && rightFlipHCheck_->isChecked();
    opts.rightFlipV = rightFlipVCheck_ && rightFlipVCheck_->isChecked();
    return opts;
}

void ImageComparePage::applyPreferences()
{
    workflowux::refreshPagePreferences(this);
    imagecomparepage_detail::updateLegendText(legendLabel_);
    updateIgnoreColorBtn();
    if (viewport_) viewport_->refreshPreviews();
}

void ImageComparePage::updateIgnoreColorBtn()
{
    if (!ignoreColorBtn_) return;
    const qreal dpr = qApp ? qMax<qreal>(1.0, qApp->devicePixelRatio()) : 1.0;
    const int px = qMax(12, qRound(12.0 * dpr));
    QPixmap sw(px, px);
    sw.setDevicePixelRatio(dpr);
    sw.fill(ignoreColor_);
    QPainter p(&sw);
    p.setPen(apptheme::tokens(apptheme::isDark()).borderStrong);
    p.drawRect(0, 0, 11, 11);
    ignoreColorBtn_->setIcon(QIcon(sw));
    ignoreColorBtn_->setText(ignoreColor_.name(QColor::HexRgb).toUpper());
}
void ImageComparePage::setIgnoreColor(const QColor& c, bool en) { if (!c.isValid()) return; ignoreColor_ = c; ignoreColorCheck_->setChecked(en); updateIgnoreColorBtn(); notifyInputsChanged(); if (viewport_->lastInspectedPos().x() >= 0) viewport_->inspectPixel(viewport_->lastInspectedPos().x(), viewport_->lastInspectedPos().y()); }
void ImageComparePage::pickIgnoreColor() { if (busy()) return; const QColor c = QColorDialog::getColor(ignoreColor_, this, text("选择忽略颜色"), QColorDialog::ShowAlphaChannel); if (c.isValid()) setIgnoreColor(c, true); }
void ImageComparePage::setSideTransform(bool r, int deg, bool fh, bool fv, bool re) { if (busy()) return; QComboBox* rc = r ? rightRotationCombo_ : leftRotationCombo_; QCheckBox* fhb = r ? rightFlipHCheck_ : leftFlipHCheck_; QCheckBox* fvb = r ? rightFlipVCheck_ : leftFlipVCheck_; { const QSignalBlocker b1(rc), b2(fhb), b3(fvb); setComboRotationDegrees(rc, deg); fhb->setChecked(fh); fvb->setChecked(fv); } notifyInputsChanged(); if (re && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare(); }
void ImageComparePage::triggerSideTransformRecompare() { notifyInputsChanged(); if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) startCompare(); }
void ImageComparePage::setFlickerIntervalMs(int ms) { const int cl = qBound(150, ms, 2000); if (auto* s = findChild<QSpinBox*>(QStringLiteral("imageFlickerInterval"))) { const QSignalBlocker b(s); s->setValue(cl); } flickerController_->setIntervalMs(cl); notifyInputsChanged(); }
void ImageComparePage::setMetadataPanelVisible(bool v) { if (metadataPanel_) metadataPanel_->setVisible(v); if (metadataToggleButton_ && metadataToggleButton_->isChecked() != v) { const QSignalBlocker b(metadataToggleButton_); metadataToggleButton_->setChecked(v); } }
void ImageComparePage::browseLeft() { const QString p = workflowux::browseOpenFile(this, text("选择左侧图像"), leftEdit_->text(), rightEdit_->text(), QStringLiteral("image"), formatregistry::fileDialogFilter(QStringLiteral("picture"))); if (!p.isEmpty()) { leftEdit_->setText(p); if (!rightEdit_->text().trimmed().isEmpty()) startCompare(); } }
void ImageComparePage::browseRight() { const QString p = workflowux::browseOpenFile(this, text("选择右侧图像"), rightEdit_->text(), leftEdit_->text(), QStringLiteral("image"), formatregistry::fileDialogFilter(QStringLiteral("picture"))); if (!p.isEmpty()) { rightEdit_->setText(p); if (!leftEdit_->text().trimmed().isEmpty()) startCompare(); } }

void ImageComparePage::runAutoAlign()
{
    if (busy()) return;
    const QString lp = leftEdit_->text().trimmed(), rp = rightEdit_->text().trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { QMessageBox::warning(this, text("缺少图像"), text("请选择左右两个图像文件后再自动对齐。")); return; }
    progressBar_->setValue(0); statusLabel_->setText(text("正在计算最佳像素偏移对齐..."));
    const QPointer<ImageComparePage> self(this);
    runner_->startAutoAlign(lp, rp, currentOptions(), [self](bool canceled, bool ok, const QString& err, int ox, int oy, double conf) {
        if (!self) return;
        self->setRunning(false);
        if (canceled) { self->statusLabel_->setText(text("已取消自动像素对齐。")); return; }
        if (!ok) { self->statusLabel_->setText(text("自动对齐失败：") + err); return; }
        self->offsetXSpin_->setValue(ox); self->offsetYSpin_->setValue(oy);
        self->setProperty("imageLastAutoAlignOffset", QPoint(ox, oy));
        self->statusLabel_->setText((ox == 0 && oy == 0) ? text("图像已对齐（偏移 0, 0 px），正在更新比较结果...")
            : text("自动对齐完成：偏移 (%1, %2) px（置信度 %3%），正在重新比较...").arg(ox).arg(oy).arg(qRound(conf * 100.0)));
        self->startCompare();
    });
    setRunning(true);
}

void ImageComparePage::startCompare()
{
    if (busy()) return;
    const QString lp = leftEdit_->text().trimmed(), rp = rightEdit_->text().trimmed();
    if (lp.isEmpty() || rp.isEmpty()) { QMessageBox::warning(this, text("缺少图像"), text("请选择左右两个图像文件。")); return; }
    const bool sameFiles = (lp == comparedLeftPath_ && rp == comparedRightPath_ && !viewport_->leftImage().isNull());
    setProperty("bfcSameFileRecompare", sameFiles);
    setProperty("bfcSavedRegionIdx", sameFiles ? viewport_->currentRegionIndex() : -1);
    comparedLeftPath_ = lp; comparedRightPath_ = rp;
    if (!sameFiles) { viewport_->clearImages(); setPreview(false); }
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在解码并比较图像..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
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

void ImageComparePage::cancelCompare() { if (!busy()) return; runner_->cancel(); cancelButton_->setEnabled(false); cancelAction_->setEnabled(false); statusLabel_->setText(text("正在取消图像比较...")); }
void ImageComparePage::updateProgress(int rowsTotal, int rowsProcessed) { progressBar_->setValue(rowsTotal <= 0 ? 0 : qMin(999, rowsProcessed * 1000 / rowsTotal)); statusLabel_->setText(text("正在比较像素行：%1 / %2").arg(rowsProcessed).arg(rowsTotal)); }

void ImageComparePage::comparisonCompleted(const ImageCompareRunner::ComparePayload& payload)
{
    const auto& r = payload.result;
    progressBar_->setValue(1000);
    leftMetadata_ = payload.leftMeta; rightMetadata_ = payload.rightMeta;
    if (metadataPanel_) metadataPanel_->setMetadata(leftMetadata_, rightMetadata_, payload.leftCsFallback, payload.rightCsFallback);
    leftMetadataLabel_->setText(text("%1 × %2；%3 字节").arg(r.widthA).arg(r.heightA).arg(leftMetadata_.fileSize));
    rightMetadataLabel_->setText(text("%1 × %2；%3 字节").arg(r.widthB).arg(r.heightB).arg(rightMetadata_.fileSize));
    const int effX = (r.widthA > 0 && r.widthB > 0) ? offsetXSpin_->value() : 0;
    const int effY = (r.widthA > 0 && r.widthB > 0) ? offsetYSpin_->value() : 0;
    const QSize fullCanvas = !r.differenceImage.isNull() ? r.differenceImage.size()
        : QSize(qMax(r.widthA, effX + r.widthB) - r.canvasOriginX, qMax(r.heightA, effY + r.heightB) - r.canvasOriginY);
    comparedPageIndex_ = r.comparedPageIndex; totalPageCount_ = qMax(1, qMax(r.pageCountA, r.pageCountB));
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
        sizeMismatchBanner_->setVisible(mm);
        if (mm) sizeMismatchBanner_->setText(text("尺寸不一致：A %1×%2 ≠ B %3×%4").arg(r.widthA).arg(r.heightA).arg(r.widthB).arg(r.heightB));
    }
    if (regionSummaryLabel_) {
        const QString chTag = (channelCombo_ && channelCombo_->currentIndex() > 0)
            ? text("\n通道：%1").arg(channelCombo_->currentText()) : QString();
        const QString percTag = (perceptualToggle_ && perceptualToggle_->isChecked())
            ? text("\n模式：感知容差") : QString();
        regionSummaryLabel_->setText(text("A：%1×%2  B：%3×%4\n差异像素：%5（%6%）\n最大通道差：%7\n差异区域：%8 个%9%10")
            .arg(r.widthA).arg(r.heightA).arg(r.widthB).arg(r.heightB).arg(r.differingPixels)
            .arg(r.totalPixels > 0 ? r.differingPercent : 0.0, 0, 'f', 2).arg(r.maxChannelDifference).arg(r.differenceRegions.size())
            .arg(chTag, percTag));
    }
    if (regionList_) {
        const QSignalBlocker b(regionList_); regionList_->clear();
        const int lim = qMin(r.differenceRegions.size(), 200);
        for (int i = 0; i < lim; ++i) {
            const QRect& rr = r.differenceRegions.at(i);
            regionList_->addItem(text("#%1  (%2,%3)  %4×%5").arg(i + 1).arg(rr.x()).arg(rr.y()).arg(rr.width()).arg(rr.height()));
        }
        if (r.differenceRegions.size() > lim) { auto* more = new QListWidgetItem(text("... 其余 %1 个区域已省略").arg(r.differenceRegions.size() - lim), regionList_); more->setFlags(Qt::NoItemFlags); }
        if (viewport_->currentRegionIndex() >= 0 && viewport_->currentRegionIndex() < lim) regionList_->setCurrentRow(viewport_->currentRegionIndex());
    }
    viewport_->refreshPreviews(); viewport_->centerCurrentRegion(); setPreview(true);
    setProperty("imageIgnoredPixels", static_cast<qulonglong>(r.ignoredPixels));
    setProperty("imageDifferingPixels", static_cast<qulonglong>(r.differingPixels));
    setProperty("imageComparedPageIndex", r.comparedPageIndex);
    setProperty("imageDifferingPageCount", r.differingPageCount);
    viewport_->resetPixelInfo();
    const QString bounds = r.differenceBounds.isNull() ? text("无") : text("(%1,%2) %3×%4").arg(r.differenceBounds.x()).arg(r.differenceBounds.y()).arg(r.differenceBounds.width()).arg(r.differenceBounds.height());
    const QString chExtra = (channelCombo_ && channelCombo_->currentIndex() > 0)
        ? text("；%1").arg(channelCombo_->currentText()) : QString();
    const QString percExtra = (perceptualToggle_ && perceptualToggle_->isChecked())
        ? text("；感知容差") : QString();
    const QString extra = (r.totalPixels > 0 ? text("（%1%）").arg(r.differingPercent, 0, 'f', 2) : QString())
        + chExtra + percExtra
        + (r.ignoredPixels > 0 ? text("；已忽略像素 %1").arg(r.ignoredPixels) : QString())
        + (totalPageCount_ > 1 ? text("；第 %1/%2 页（共 %3 页差异）").arg(r.comparedPageIndex + 1).arg(totalPageCount_).arg(r.differingPageCount) : QString());
    statusLabel_->setText(text("图像比较完成：A %1×%2，B %3×%4；差异像素 %5 / %6%9；最大通道差 %7；差异边界 %8。")
        .arg(r.widthA).arg(r.heightA).arg(r.widthB).arg(r.heightB).arg(r.differingPixels).arg(r.totalPixels).arg(r.maxChannelDifference).arg(bounds, extra));
}

void ImageComparePage::comparisonCanceled() { statusLabel_->setText(text("图像比较已取消。")); }
void ImageComparePage::comparisonFailed(const QString& err) { statusLabel_->setText(text("图像比较失败：") + err); workflowux::setRetryState(startButton_, text("重新比较"), true); }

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
    cancelButton_->setEnabled(r); startAction_->setEnabled(!r); cancelAction_->setEnabled(r);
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
    if (!canPrint()) { if (error) *error = text("当前没有可导出的图像比较结果。"); return false; }
    return ImageCompareRunner::exportPdfReport(path, comparedLeftPath_, comparedRightPath_, statusLabel_->text(),
        viewport_->transformedPreview(viewport_->leftImage()), viewport_->transformedPreview(viewport_->rightImage()),
        viewport_->transformedPreview(viewport_->diffImage(), false), error);
}
void ImageComparePage::printPreview()
{
    if (!canPrint()) { statusLabel_->setText(text("请先完成图像比较再进行打印预览。")); return; }
    ImageCompareRunner::printPreview(this, comparedLeftPath_, comparedRightPath_, statusLabel_->text(),
        viewport_->transformedPreview(viewport_->leftImage()), viewport_->transformedPreview(viewport_->rightImage()),
        viewport_->transformedPreview(viewport_->diffImage(), false));
}
void ImageComparePage::promptExportPdf()
{
    if (!canPrint()) { statusLabel_->setText(text("请先完成图像比较再导出 PDF。")); return; }
    QString saved;
    if (ImageCompareRunner::promptExportPdf(this, comparedLeftPath_, comparedRightPath_, statusLabel_->text(),
            viewport_->transformedPreview(viewport_->leftImage()), viewport_->transformedPreview(viewport_->rightImage()),
            viewport_->transformedPreview(viewport_->diffImage(), false), &saved)) {
        statusLabel_->setText(text("图像比较 PDF 已保存：") + QDir::toNativeSeparators(saved));
    }
}
void ImageComparePage::saveDifferenceImage()
{
    const QFileInfo li(comparedLeftPath_);
    QString path = QFileDialog::getSaveFileName(this, text("保存 PNG 差异图"), li.dir().filePath(li.completeBaseName() + text("_difference.png")), text("PNG 图像 (*.png)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".png");
    saveDiffImage(path);
}
void ImageComparePage::saveDiffImage(const QString& path)
{
    QString error;
    if (!imagecompare::saveDifferenceImage(path, viewport_->diffImage(), &error)) {
        statusLabel_->setText(text("保存差异图失败：") + error); QMessageBox::critical(this, text("保存失败"), error); return;
    }
    setProperty("imageLastDifferenceSavePath", path);
    statusLabel_->setText(text("PNG 差异图已保存：") + QDir::toNativeSeparators(path));
}
