#include "imagecomparepage.h"
#include "imageworkbenchlayout.h"

#include "apptheme.h"
#include "colorswatchwidget.h"
#include "emptystateoverlay.h"
#include "formatregistry.h"
#include "formatutils.h"
#include "imageblendcanvas.h"
#include "imageflickercontroller.h"
#include "imagemetadatapanel.h"
#include "imagenavigatoroverlay.h"
#include "imageregioncontroller.h"
#include "imagesessionstate.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include "applecolordialog.h"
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
      leftButton_(new QPushButton(i18n::tr("浏览..."), this)),
      rightButton_(new QPushButton(i18n::tr("浏览..."), this)),
      toleranceSpin_(new QSpinBox(this)),
      alphaCheck_(new ToggleSwitch(i18n::tr("比较 Alpha 通道"), this)),
      startButton_(new QPushButton(i18n::tr("开始图像比较"), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)),
      leftMetadataLabel_(new QLabel(i18n::tr("等待比较"), this)),
      rightMetadataLabel_(new QLabel(i18n::tr("等待比较"), this)),
      leftImageLabel_(new QLabel(this)),
      rightImageLabel_(new QLabel(this)),
      differenceImageLabel_(new QLabel(this)),
      leftScroll_(new QScrollArea(this)),
      rightScroll_(new QScrollArea(this)),
      differenceScroll_(new QScrollArea(this)),
      zoomInButton_(new QPushButton(i18n::tr("放大"), this)),
      zoomOutButton_(new QPushButton(i18n::tr("缩小"), this)),
      fitButton_(new QPushButton(i18n::tr("适应"), this)),
      rotateLeftButton_(new QPushButton(i18n::tr("向左旋转 90°"), this)),
      rotateRightButton_(new QPushButton(i18n::tr("向右旋转 90°"), this)),
      flipHorizontalButton_(new QPushButton(i18n::tr("水平翻转"), this)),
      flipVerticalButton_(new QPushButton(i18n::tr("垂直翻转"), this)),
      previousRegionButton_(new QPushButton(i18n::tr("上一处"), this)),
      nextRegionButton_(new QPushButton(i18n::tr("下一处"), this)),
      saveDifferenceButton_(new QPushButton(i18n::tr("保存差异图..."), this)),
      swapButton_(new QPushButton(i18n::tr("交换"), this)),
      startAction_(new QAction(i18n::tr("重新比较"), this)),
      cancelAction_(new QAction(i18n::tr("取消"), this)),
      leftBrowseAction_(new QAction(i18n::tr("选择左侧图像..."), this)),
      rightBrowseAction_(new QAction(i18n::tr("选择右侧图像..."), this)),
      saveDifferenceAction_(new QAction(i18n::tr("保存差异图..."), this)),
      printPreviewAction_(new QAction(i18n::tr("打印预览..."), this)),
      exportPdfAction_(new QAction(i18n::tr("导出 PDF..."), this))
{
    auto* statusBar = new workflowux::ShellStatus(i18n::tr("请选择左右两个图像文件。"), this);
    progressBar_ = statusBar->progressBar();
    statusLabel_ = statusBar->messageLabel();
    auto* regionStateLabel = new QLabel(this);
    auto* previewStateLabel = new QLabel(this);
    regionStateLabel->setObjectName(QStringLiteral("imageRegionState"));
    previewStateLabel->setObjectName(QStringLiteral("imagePreviewState"));

    qRegisterMetaType<imagecompare::ImageCompareResult>("imagecompare::ImageCompareResult");
    setWindowTitle(i18n::tr("图像像素比较"));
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
    leftImageLabel_->setAccessibleName(i18n::tr("左侧图像预览"));
    rightImageLabel_->setAccessibleName(i18n::tr("右侧图像预览"));
    differenceImageLabel_->setAccessibleName(i18n::tr("原始差异图预览"));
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
    fitButton_->setToolTip(i18n::tr("适应窗口"));
    rotateLeftButton_->setToolTip(i18n::tr("视图向左旋转 90°"));
    rotateRightButton_->setToolTip(i18n::tr("视图向右旋转 90°"));
    flipHorizontalButton_->setToolTip(i18n::tr("视图水平翻转"));
    flipVerticalButton_->setToolTip(i18n::tr("视图垂直翻转"));
    previousRegionButton_->setToolTip(i18n::tr("循环定位到上一个差异区域"));
    nextRegionButton_->setToolTip(i18n::tr("循环定位到下一个差异区域"));
    saveDifferenceButton_->setToolTip(i18n::tr("保存未叠加导航框的 PNG 差异图"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    toleranceSpin_->setRange(0, 255);
    toleranceSpin_->setValue(0);
    toleranceSpin_->setSuffix(i18n::tr(" / 255"));
    alphaCheck_->setChecked(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);

    auto* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    auto* leftBadge = new QLabel(i18n::tr("A"), this);
    auto* rightBadge = new QLabel(i18n::tr("B"), this);
    leftBadge->setObjectName(QStringLiteral("imageLeftPathSideBadge"));
    rightBadge->setObjectName(QStringLiteral("imageRightPathSideBadge"));
    leftBadge->setToolTip(i18n::tr("左侧图像 A"));
    rightBadge->setToolTip(i18n::tr("右侧图像 B"));
    leftBadge->setObjectName(QStringLiteral("imageLeftPathSideBadge"));
    rightBadge->setObjectName(QStringLiteral("imageRightPathSideBadge"));
    workflowux::configurePathField(leftBadge, leftEdit_, leftButton_, i18n::tr("左侧图像路径"));
    workflowux::configurePathField(rightBadge, rightEdit_, rightButton_, i18n::tr("右侧图像路径"));
    paths->addWidget(leftBadge, 0, 0); paths->addWidget(leftEdit_, 0, 1); paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightBadge, 0, 3); paths->addWidget(rightEdit_, 0, 4); paths->addWidget(rightButton_, 0, 5);
    paths->setColumnStretch(1, 1); paths->setColumnStretch(4, 1);
    auto* pathsWidget = new QWidget(this);
    pathsWidget->setLayout(paths);

    auto* advancedButton = new QToolButton(this);
    advancedButton->setObjectName(QStringLiteral("imageAdvancedToggle"));
    advancedButton->setCheckable(true);
    workflowux::setDisclosureButton(advancedButton, false, i18n::tr("规则"));

    auto* controls = new ResponsiveCommandBar(QStringLiteral("imageCommandBar"), this);
    auto* diffModeBtn = new QPushButton(i18n::tr("差异图"), this);
    diffModeBtn->setObjectName(QStringLiteral("imageDifferenceMode"));
    diffModeBtn->setCheckable(true); diffModeBtn->setChecked(true); diffModeBtn->setProperty("filterPill", true);
    auto* splitModeBtn = new QPushButton(i18n::tr("卷帘"), this);
    splitModeBtn->setObjectName(QStringLiteral("imageSplitMode"));
    splitModeBtn->setCheckable(true); splitModeBtn->setProperty("filterPill", true);
    splitModeBtn->setToolTip(i18n::tr("卷帘滑块对比：左右拖动分隔线实时对比原图 A 与 B"));
    auto* onionModeBtn = new QPushButton(i18n::tr("洋葱皮"), this);
    onionModeBtn->setObjectName(QStringLiteral("imageOnionMode"));
    onionModeBtn->setCheckable(true); onionModeBtn->setProperty("filterPill", true);
    onionModeBtn->setToolTip(i18n::tr("洋葱皮叠透对比：调节透明度叠加查看像素偏差"));
    auto* flickerModeBtn = new QPushButton(i18n::tr("闪烁"), this);
    flickerModeBtn->setObjectName(QStringLiteral("imageFlickerMode"));
    flickerModeBtn->setCheckable(true); flickerModeBtn->setProperty("filterPill", true);
    flickerModeBtn->setToolTip(i18n::tr("自动闪烁对比：按可调间隔交替切换 A 与 B 快速捕捉细微改动"));
    auto* viewGroup = new QButtonGroup(this);
    viewGroup->setExclusive(true);
    viewGroup->addButton(diffModeBtn, 0); viewGroup->addButton(splitModeBtn, 1);
    viewGroup->addButton(onionModeBtn, 2); viewGroup->addButton(flickerModeBtn, 3);
    connect(viewGroup, &QButtonGroup::idClicked, viewport_, &ImageViewportController::setViewMode);

    autoAlignButton_ = new QPushButton(i18n::tr("自动对齐"), this);
    autoAlignButton_->setObjectName(QStringLiteral("imageAutoAlignButton"));
    autoAlignButton_->setIcon(apptheme::icon(apptheme::IconId::Format));
    autoAlignButton_->setIconSize(QSize(14, 14));
    autoAlignButton_->setProperty("compactAction", true);
    autoAlignButton_->setToolTip(i18n::tr("自动计算最佳像素偏移 (X, Y) 并重新比较"));
    metadataToggleButton_ = new QPushButton(i18n::tr("元数据"), this);
    metadataToggleButton_->setObjectName(QStringLiteral("imageMetadataToggle"));
    metadataToggleButton_->setIcon(apptheme::icon(apptheme::IconId::Info));
    metadataToggleButton_->setIconSize(QSize(14, 14));
    metadataToggleButton_->setCheckable(true);
    metadataToggleButton_->setProperty("compactAction", true);
    metadataToggleButton_->setToolTip(i18n::tr("展开/收起 EXIF、DPI、色深与色彩空间并排对照面板"));
    startButton_->setText(i18n::tr("重新比较"));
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
    controls->addButton(autoAlignButton_, ResponsiveCommandBar::Secondary, i18n::tr("自动对齐"));
    controls->addButton(metadataToggleButton_, ResponsiveCommandBar::Secondary, i18n::tr("元数据"));
    controls->addButton(advancedButton, ResponsiveCommandBar::Secondary, i18n::tr("规则"));
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(swapButton_, ResponsiveCommandBar::Essential, i18n::tr("交换"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(startButton_, cancelButton_, false);

    auto* advRow = new QWidget(this);
    advRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    advRow->setVisible(false);

    ignoreColorCheck_ = new ToggleSwitch(i18n::tr("忽略颜色"), this);
    ignoreColorCheck_->setObjectName(QStringLiteral("imageIgnoreColorCheck"));
    ignoreColorCheck_->setToolTip(i18n::tr("忽略匹配指定颜色的像素，不计入差异统计与差异区域"));
    ignoreColorBtn_ = new QPushButton(this);
    ignoreColorBtn_->setObjectName(QStringLiteral("imageIgnoreColorButton"));
    ignoreColorBtn_->setProperty("compactAction", true);
    ignoreColorBtn_->setToolTip(i18n::tr("点击选择忽略颜色；也可在图像预览区右键拾取当前像素颜色"));
    ignoreTolSpin_ = new QSpinBox(this);
    ignoreTolSpin_->setObjectName(QStringLiteral("imageIgnoreTolerance"));
    ignoreTolSpin_->setRange(0, 255); ignoreTolSpin_->setSuffix(i18n::tr(" / 255"));
    updateIgnoreColorBtn();
    diffModeCombo_ = new QComboBox(this); diffModeCombo_->setObjectName(QStringLiteral("imageDiffModeCombo"));
    diffModeCombo_->addItems({i18n::tr("差异高亮"), i18n::tr("差异强度热图"), i18n::tr("像素异或对比")});
    channelCombo_ = new QComboBox(this); channelCombo_->setObjectName(QStringLiteral("imageChannelCombo"));
    channelCombo_->addItems({i18n::tr("RGBA 全通道"), i18n::tr("仅 R 通道"), i18n::tr("仅 G 通道"), i18n::tr("仅 B 通道"), i18n::tr("仅 Alpha 通道")});
    perceptualToggle_ = new ToggleSwitch(i18n::tr("感知容差"), this);
    perceptualToggle_->setObjectName(QStringLiteral("imagePerceptualTolerance"));
    perceptualToggle_->setToolTip(i18n::tr("启用感知色差与 1px 抗锯齿边缘降噪，减少压缩或亚像素渲染噪点误报"));

    offsetXSpin_ = new QSpinBox(this); offsetXSpin_->setObjectName(QStringLiteral("imageOffsetX")); offsetXSpin_->setRange(-4096, 4096); offsetXSpin_->setSuffix(i18n::tr(" px"));
    offsetYSpin_ = new QSpinBox(this); offsetYSpin_->setObjectName(QStringLiteral("imageOffsetY")); offsetYSpin_->setRange(-4096, 4096); offsetYSpin_->setSuffix(i18n::tr(" px"));
    auto makeNudge = [this](const QString& lbl, int dx, int dy) {
        auto* btn = new QPushButton(lbl, this); btn->setProperty("compactAction", true);
        connect(btn, &QPushButton::clicked, this, [this, dx, dy]() {
            if (dx == 0 && dy == 0) { offsetXSpin_->setValue(0); offsetYSpin_->setValue(0); }
            else { offsetXSpin_->setValue(offsetXSpin_->value() + dx); offsetYSpin_->setValue(offsetYSpin_->value() + dy); }
        });
        offsetNudgeButtons_.append(btn);
        return btn;
    };

    leftRotationCombo_ = makeRotationCombo(QStringLiteral("imageLeftRotation"), this);
    leftFlipHCheck_ = new ToggleSwitch(i18n::tr("横翻"), this); leftFlipHCheck_->setObjectName(QStringLiteral("imageLeftFlipH"));
    leftFlipVCheck_ = new ToggleSwitch(i18n::tr("纵翻"), this); leftFlipVCheck_->setObjectName(QStringLiteral("imageLeftFlipV"));
    rightRotationCombo_ = makeRotationCombo(QStringLiteral("imageRightRotation"), this);
    rightFlipHCheck_ = new ToggleSwitch(i18n::tr("横翻"), this); rightFlipHCheck_->setObjectName(QStringLiteral("imageRightFlipH"));
    rightFlipVCheck_ = new ToggleSwitch(i18n::tr("纵翻"), this); rightFlipVCheck_->setObjectName(QStringLiteral("imageRightFlipV"));
    resetSideTransformsButton_ = new QPushButton(i18n::tr("重置单侧变换"), this);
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
    rulesDialog_ = new SessionRulesDialog(i18n::tr("图像比较规则"), this);
    rulesDialog_->setObjectName(QStringLiteral("imageRulesDialog"));
    auto* t1 = new QWidget(rulesDialog_);
    auto* t1Lay = new QVBoxLayout(t1); t1Lay->setContentsMargins(0, 0, 0, 0); t1Lay->setSpacing(10);
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("容差与差异通道"), {
        makeRuleRow({new QLabel(i18n::tr("通道容差")), toleranceSpin_, perceptualToggle_, alphaCheck_}),
        makeRuleRow({new QLabel(i18n::tr("差异模式")), diffModeCombo_, new QLabel(i18n::tr("比较通道")), channelCombo_})
    }, t1));
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("忽略特定颜色"), {
        makeRuleRow({ignoreColorCheck_, ignoreColorBtn_, new QLabel(i18n::tr("忽略容差")), ignoreTolSpin_})
    }, t1));
    rulesDialog_->addTab(i18n::tr("容差与通道"), t1);

    auto* t2 = new QWidget(rulesDialog_);
    auto* t2Lay = new QVBoxLayout(t2); t2Lay->setContentsMargins(0, 0, 0, 0); t2Lay->setSpacing(10);
    t2Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("右侧像素偏移对齐"), {
        makeRuleRow({new QLabel(i18n::tr("X 偏移")), offsetXSpin_, makeNudge(i18n::tr("-10"), -10, 0), makeNudge(i18n::tr("-1"), -1, 0), makeNudge(i18n::tr("+1"), 1, 0), makeNudge(i18n::tr("+10"), 10, 0)}),
        makeRuleRow({new QLabel(i18n::tr("Y 偏移")), offsetYSpin_, makeNudge(i18n::tr("-10"), 0, -10), makeNudge(i18n::tr("-1"), 0, -1), makeNudge(i18n::tr("+1"), 0, 1), makeNudge(i18n::tr("+10"), 0, 10), makeNudge(i18n::tr("归零"), 0, 0)})
    }, t2));
    rulesDialog_->addTab(i18n::tr("对齐偏移"), t2);

    auto* t3 = new QWidget(rulesDialog_);
    auto* t3Lay = new QVBoxLayout(t3); t3Lay->setContentsMargins(0, 0, 0, 0); t3Lay->setSpacing(10);
    t3Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("单侧比对变换"), {
        makeRuleRow({new QLabel(i18n::tr("左侧变换")), leftRotationCombo_, leftFlipHCheck_, leftFlipVCheck_}),
        makeRuleRow({new QLabel(i18n::tr("右侧变换")), rightRotationCombo_, rightFlipHCheck_, rightFlipVCheck_}),
        makeRuleRow({resetSideTransformsButton_})
    }, t3));
    rulesDialog_->addTab(i18n::tr("单侧旋转翻转"), t3);

    auto* previewControls = new ResponsiveCommandBar(QStringLiteral("imagePreviewCommandBar"), this);
    previewControls->setProperty("flatActionBar", true);
    previewControls->addButton(previousRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addButton(nextRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addSeparator(ResponsiveCommandBar::Essential);
    previewControls->addButton(zoomOutButton_, ResponsiveCommandBar::Essential, i18n::tr("缩小"));
    previewControls->addButton(zoomInButton_, ResponsiveCommandBar::Essential, i18n::tr("放大"));
    previewControls->addButton(fitButton_, ResponsiveCommandBar::Essential, i18n::tr("适应"));
    previewControls->addButton(rotateLeftButton_, ResponsiveCommandBar::OverflowOnly);
    previewControls->addButton(rotateRightButton_, ResponsiveCommandBar::OverflowOnly);
    previewControls->addButton(flipHorizontalButton_, ResponsiveCommandBar::OverflowOnly);
    previewControls->addButton(flipVerticalButton_, ResponsiveCommandBar::OverflowOnly);
    previewControls->addSeparator(ResponsiveCommandBar::Secondary);
    previewControls->addButton(saveDifferenceButton_, ResponsiveCommandBar::Secondary, i18n::tr("保存差异图"));
    previewControls->addWidget(regionStateLabel, 1); previewControls->addWidget(previewStateLabel, 1);

    regionController_ = new ImageRegionController(this);
    regionController_->setMeasuredRectProvider([this]() { return viewport_ ? viewport_->measuredRegion() : QRect(); });
    regionController_->setEnableMeasureModeHandler([this](bool en) { setMeasureMode(en); });
    connect(regionController_, &ImageRegionController::statusHint, this, [this](const QString& m) { if (statusLabel_) statusLabel_->setText(m); });
    connect(regionController_, &ImageRegionController::regionConfigChanged, this, [this](bool recompareNow) {
        if (viewport_) viewport_->refreshPreviews();
        notifyInputsChanged();
        if (recompareNow && !busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    });
    viewport_->setRegionController(regionController_);
    const auto wb = imagecomparepage_detail::buildDifferenceSplitter(
        this, leftImageLabel_, leftScroll_, rightImageLabel_, rightScroll_,
        differenceImageLabel_, differenceScroll_, previewControls,
        [this]() { if (viewport_->fitToWindow()) viewport_->refreshPreviews(); },
        regionController_->createSidebarWidget(this),
        leftMetadataLabel_, rightMetadataLabel_);
    diffPane_ = wb.diffPane;
    diffTitleLabel_ = wb.diffTitleLabel;
    toleranceQuickSlider_ = wb.toleranceSlider; toleranceQuickValue_ = wb.toleranceValueLabel;
    perceptualQuickToggle_ = wb.perceptualQuickToggle;
    zoomQuickSlider_ = wb.zoomSlider; zoomQuickValue_ = wb.zoomValueLabel;
    quickFitButton_ = wb.fitButton; sizeMismatchBanner_ = wb.sizeMismatchBanner;
    legendLabel_ = wb.legendLabel;
    regionSummaryLabel_ = wb.summaryLabel; regionList_ = wb.regionList;
    updateDiffPaneTitle();

    auto* blendPane = new QWidget(this); blendPane->setObjectName(QStringLiteral("imageBlendPane"));
    auto* blendLayout = new QVBoxLayout(blendPane); blendLayout->setContentsMargins(0, 0, 0, 0); blendLayout->setSpacing(6);
    auto* blendCanvas = new ImageBlendCanvas(blendPane);
    auto* blendSliderBar = new QWidget(blendPane);
    auto* sliderRow = new QHBoxLayout(blendSliderBar); sliderRow->setContentsMargins(8, 2, 8, 2); sliderRow->setSpacing(8);
    auto* blendSliderLabel = new QLabel(i18n::tr("卷帘位置：50%"), blendSliderBar); blendSliderLabel->setObjectName(QStringLiteral("imageBlendLabel"));
    auto* blendSlider = new QSlider(Qt::Horizontal, blendSliderBar); blendSlider->setObjectName(QStringLiteral("imageBlendSlider"));
    blendSlider->setRange(5, 95); blendSlider->setValue(50);
    sliderRow->addWidget(blendSliderLabel); sliderRow->addWidget(blendSlider, 1);

    auto* flickerBar = new QWidget(blendPane); flickerBar->setObjectName(QStringLiteral("imageFlickerBar"));
    auto* flickerRow = new QHBoxLayout(flickerBar); flickerRow->setContentsMargins(8, 2, 8, 2); flickerRow->setSpacing(8);
    auto* flickerPlayPause = new QPushButton(i18n::tr("暂停"), flickerBar); flickerPlayPause->setObjectName(QStringLiteral("imageFlickerPlayPause")); flickerPlayPause->setProperty("compactAction", true);
    auto* flickerStep = new QPushButton(i18n::tr("单步切换 A/B"), flickerBar); flickerStep->setObjectName(QStringLiteral("imageFlickerStep")); flickerStep->setProperty("compactAction", true);
    auto* flickerInterval = new QSpinBox(flickerBar); flickerInterval->setObjectName(QStringLiteral("imageFlickerInterval"));
    flickerInterval->setRange(150, 2000); flickerInterval->setSingleStep(50); flickerInterval->setValue(500); flickerInterval->setSuffix(i18n::tr(" ms"));
    auto* flickerState = new QLabel(i18n::tr("当前显示：A"), flickerBar); flickerState->setObjectName(QStringLiteral("imageFlickerState"));
    flickerRow->addWidget(flickerPlayPause); flickerRow->addWidget(flickerStep);
    flickerRow->addWidget(new QLabel(i18n::tr("闪烁间隔"), flickerBar)); flickerRow->addWidget(flickerInterval);
    flickerRow->addWidget(flickerState); flickerRow->addStretch(1); flickerBar->setVisible(false);
    blendLayout->addWidget(blendCanvas, 1); blendLayout->addWidget(blendSliderBar); blendLayout->addWidget(flickerBar);

    auto* viewportStack = new QStackedWidget(this); viewportStack->setObjectName(QStringLiteral("imageViewportStack"));
    viewportStack->addWidget(wb.workbench); viewportStack->addWidget(blendPane); viewportStack->setCurrentIndex(0);
    setProperty("imageViewMode", 0); setProperty("imageFlickerShowingRight", false);

    metadataPanel_ = new ImageMetadataPanel(this); metadataPanel_->setVisible(false);
    auto* pixelBar = new QWidget(this); pixelBar->setObjectName(QStringLiteral("imagePixelBar")); pixelBar->setMinimumHeight(26);
    auto* pixelLayout = new QHBoxLayout(pixelBar); pixelLayout->setContentsMargins(10, 3, 10, 3); pixelLayout->setSpacing(6);
    auto* leftSwatch = new ColorSwatchWidget(pixelBar); leftSwatch->setObjectName(QStringLiteral("imageLeftPixelSwatch")); leftSwatch->setFixedSize(16, 16); leftSwatch->setCornerRadius(4.0);
    auto* rightSwatch = new ColorSwatchWidget(pixelBar); rightSwatch->setObjectName(QStringLiteral("imageRightPixelSwatch")); rightSwatch->setFixedSize(16, 16); rightSwatch->setCornerRadius(4.0);
    auto* pixelInfo = new QLabel(pixelBar); pixelInfo->setObjectName(QStringLiteral("imagePixelInfo")); pixelInfo->setFont(apptheme::monoFont(8)); pixelInfo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    measureToggleButton_ = new QPushButton(i18n::tr("框选测量"), pixelBar);
    measureToggleButton_->setObjectName(QStringLiteral("imageMeasureToggleBtn"));
    measureToggleButton_->setCheckable(true);
    measureToggleButton_->setProperty("compactAction", true);
    measureToggleButton_->setToolTip(i18n::tr("在画布上拖拽框选区域，实时测量坐标、尺寸、ΔRGB 与 CIE Lab ΔE（也可随时按住 Shift 拖拽）"));
    loupeToggleButton_ = new QPushButton(i18n::tr("放大镜"), pixelBar);
    loupeToggleButton_->setObjectName(QStringLiteral("imageLoupeToggleBtn"));
    loupeToggleButton_->setCheckable(true);
    loupeToggleButton_->setProperty("compactAction", true);
    loupeToggleButton_->setToolTip(i18n::tr("悬停时显示 8× A/B 像素对照放大镜"));
    pixelLayout->addWidget(new QLabel(i18n::tr("A"), pixelBar)); pixelLayout->addWidget(leftSwatch);
    pixelLayout->addWidget(new QLabel(i18n::tr("B"), pixelBar)); pixelLayout->addWidget(rightSwatch);
    pixelLayout->addWidget(pixelInfo, 1);
    pixelLayout->addWidget(measureToggleButton_);
    pixelLayout->addWidget(loupeToggleButton_);

    frameBar_ = new QWidget(this);
    frameBar_->setObjectName(QStringLiteral("imageFrameBar"));
    auto* frameLayout = new QHBoxLayout(frameBar_);
    frameLayout->setContentsMargins(10, 2, 10, 2);
    frameLayout->setSpacing(6);
    prevFrameButton_ = new QPushButton(i18n::tr("上一帧"), frameBar_);
    prevFrameButton_->setObjectName(QStringLiteral("imagePrevFrameButton"));
    prevFrameButton_->setProperty("compactAction", true);
    frameSpin_ = new QSpinBox(frameBar_);
    frameSpin_->setObjectName(QStringLiteral("imageFrameSpin"));
    frameSpin_->setRange(1, 1);
    frameTotalLabel_ = new QLabel(i18n::tr("/ 1 帧"), frameBar_);
    frameTotalLabel_->setObjectName(QStringLiteral("imageFrameTotalLabel"));
    nextFrameButton_ = new QPushButton(i18n::tr("下一帧"), frameBar_);
    nextFrameButton_->setObjectName(QStringLiteral("imageNextFrameButton"));
    nextFrameButton_->setProperty("compactAction", true);
    nextDiffFrameButton_ = new QPushButton(i18n::tr("下一差异帧"), frameBar_);
    nextDiffFrameButton_->setObjectName(QStringLiteral("imageNextDiffFrameButton"));
    nextDiffFrameButton_->setProperty("compactAction", true);
    frameDiffSummaryLabel_ = new QLabel(frameBar_);
    frameDiffSummaryLabel_->setObjectName(QStringLiteral("imageFrameDiffSummaryLabel"));
    frameDiffSummaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    frameLayout->addWidget(new QLabel(i18n::tr("多帧 / 多页"), frameBar_));
    frameLayout->addWidget(prevFrameButton_);
    frameLayout->addWidget(frameSpin_);
    frameLayout->addWidget(frameTotalLabel_);
    frameLayout->addWidget(nextFrameButton_);
    frameLayout->addWidget(nextDiffFrameButton_);
    frameLayout->addWidget(frameDiffSummaryLabel_, 1);
    frameBar_->setVisible(false);

    auto* sessionContent = new QWidget(this); sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* contentLayout = new QVBoxLayout(sessionContent); contentLayout->setContentsMargins(0, 0, 0, 0); contentLayout->setSpacing(2);
    downsampledBanner_ = new QLabel(sessionContent);
    downsampledBanner_->setObjectName(QStringLiteral("imageDownsampledBanner"));
    downsampledBanner_->setProperty("role", QStringLiteral("warningBanner"));
    downsampledBanner_->setWordWrap(true);
    downsampledBanner_->setVisible(false);
    regionPendingBanner_ = new QLabel(sessionContent);
    regionPendingBanner_->setObjectName(QStringLiteral("imageRegionPendingBanner"));
    regionPendingBanner_->setProperty("role", QStringLiteral("warningBanner"));
    regionPendingBanner_->setVisible(false);
    connect(regionController_, &ImageRegionController::pendingDragHintChanged, this, [this](const QString& hint) {
        if (!regionPendingBanner_) return;
        regionPendingBanner_->setText(hint);
        regionPendingBanner_->setVisible(!hint.isEmpty());
    });
    contentLayout->addWidget(downsampledBanner_);
    contentLayout->addWidget(regionPendingBanner_);
    contentLayout->addWidget(frameBar_);
    contentLayout->addWidget(viewportStack, 1);
    contentLayout->addWidget(metadataPanel_); contentLayout->addWidget(previewControls); contentLayout->addWidget(pixelBar);
    emptyOverlay_ = new EmptyStateOverlay(viewportStack);
    emptyOverlay_->setIcon(apptheme::IconId::ImageCompare);
    emptyOverlay_->setTitle(i18n::tr("开始图像比较"));
    emptyOverlay_->setDescription(i18n::tr("拖入两张 PNG / JPG / WebP / GIF / BMP / TIFF / SVG 图像，支持差异热图、逐帧对比、框选测量与放大镜"));
    emptyOverlay_->setAction(i18n::tr("选择左侧图像"), [this]() { browseLeft(); });
    emptyOverlay_->attachTo(viewportStack);
    navigatorOverlay_ = new ImageNavigatorOverlay(diffPane_ ? diffPane_ : static_cast<QWidget*>(viewportStack));
    if (diffPane_) diffPane_->installEventFilter(this);
    loupeOverlay_ = new ImageLoupeOverlay(viewportStack);

    ImageViewportController::Widgets vw{
        this, leftImageLabel_, rightImageLabel_, differenceImageLabel_,
        leftScroll_, rightScroll_, differenceScroll_, diffPane_, channelCombo_, offsetXSpin_, offsetYSpin_,
        viewportStack, blendCanvas, blendSliderBar, blendSlider, blendSliderLabel,
        flickerBar, flickerPlayPause, flickerState, flickerController_,
        leftSwatch, rightSwatch, pixelInfo, regionStateLabel, previewStateLabel,
        zoomQuickSlider_, zoomQuickValue_, regionList_, navigatorOverlay_, loupeOverlay_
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
        auto* a = new QAction(i18n::tr(lbl), this);
        connect(a, &QAction::triggered, this, [this, which, msg]() {
            const QImage& img = which ? viewport_->rightImage() : viewport_->leftImage();
            if (!img.isNull()) {
                QApplication::clipboard()->setImage(viewport_->transformedPreview(img));
                const QString m = i18n::tr(msg);
                statusLabel_->setText(m);
                ToastWidget::showToast(this, m);
            }
        });
        return a;
    };
    auto* copyDiffAct = new QAction(i18n::tr("复制差异图到剪贴板"), this);
    connect(copyDiffAct, &QAction::triggered, this, [this]() {
        if (!viewport_->diffImage().isNull()) {
            QApplication::clipboard()->setImage(viewport_->transformedPreview(viewport_->diffImage(), false));
            const QString m = i18n::tr("已复制差异图到剪贴板。");
            statusLabel_->setText(m);
            ToastWidget::showToast(this, m);
        }
    });
    cmds.edit = {{QString(), nullptr, btnAct(i18n::tr("自动对齐偏移"), autoAlignButton_)}, {QString(), nullptr, btnAct(i18n::tr("向左旋转"), rotateLeftButton_)},
                 {QString(), nullptr, btnAct(i18n::tr("向右旋转"), rotateRightButton_)}, {QString(), nullptr, btnAct(i18n::tr("水平翻转"), flipHorizontalButton_)},
                 {QString(), nullptr, btnAct(i18n::tr("垂直翻转"), flipVerticalButton_)},
                 {QString(), nullptr, copyAct(i18n::trNoop("复制左侧图像到剪贴板"), false, i18n::trNoop("已复制左侧图像到剪贴板。"))},
                 {QString(), nullptr, copyAct(i18n::trNoop("复制右侧图像到剪贴板"), true, i18n::trNoop("已复制右侧图像到剪贴板。"))},
                 {QString(), nullptr, copyDiffAct}};
    QAction* leftSidebarAct = workflowux::registerOptionalPanel(
        this, wb.leftControlsPanel, i18n::tr("实时控制侧栏"),
        QStringLiteral("image/showLeftControlPanel"), false,
        wb.leftSidebarToggle, wb.collapseLeftButton);
    QAction* rightSidebarAct = workflowux::registerOptionalPanel(
        this, wb.rightInspectorPanel, i18n::tr("差异摘要与区域侧栏"),
        QStringLiteral("image/showRightRegionPanel"), false,
        wb.rightSidebarToggle, wb.collapseRightButton);
    QAction* metaPanelAct = workflowux::registerOptionalPanel(
        this, metadataPanel_, i18n::tr("元数据与 EXIF 对照"),
        QStringLiteral("image/showMetadataPanel"), false,
        metadataToggleButton_);
    for (QAction* panelAct : {leftSidebarAct, rightSidebarAct, metaPanelAct}) {
        if (!panelAct) continue;
        connect(panelAct, &QAction::toggled, this, [this](bool) {
            QTimer::singleShot(0, this, [this]() {
                if (viewport_ && viewport_->fitToWindow()) viewport_->refreshPreviews();
            });
        });
    }
    cmds.search = {{QString(), nullptr, btnAct(i18n::tr("上一处"), previousRegionButton_)}, {QString(), nullptr, btnAct(i18n::tr("下一处"), nextRegionButton_)}};
    cmds.view = {{QString(), nullptr, btnAct(i18n::tr("放大"), zoomInButton_)}, {QString(), nullptr, btnAct(i18n::tr("缩小"), zoomOutButton_)},
                 {QString(), nullptr, btnAct(i18n::tr("适合窗口"), fitButton_)},
                 {QString(), nullptr, leftSidebarAct}, {QString(), nullptr, rightSidebarAct},
                 {QString(), nullptr, metaPanelAct}};
    auto* layout = new QVBoxLayout(this); layout->setContentsMargins(0, 0, 0, 0); layout->setSpacing(0);
    workflowux::installSessionShell(static_cast<QVBoxLayout*>(shell->layout()), shell, i18n::tr("图像像素比较"), cmds, menus);
    layout->addWidget(shell, 1);

    connect(startAction_, &QAction::triggered, this, &ImageComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &ImageComparePage::cancelCompare);
    connect(leftBrowseAction_, &QAction::triggered, this, &ImageComparePage::browseLeft);
    connect(rightBrowseAction_, &QAction::triggered, this, &ImageComparePage::browseRight);
    connect(saveDifferenceAction_, &QAction::triggered, saveDifferenceButton_, &QPushButton::click);
    connect(printPreviewAction_, &QAction::triggered, this, &ImageComparePage::printPreview);
    connect(exportPdfAction_, &QAction::triggered, this, &ImageComparePage::promptExportPdf);
    connect(blendSlider, &QSlider::valueChanged, this, [this, blendCanvas, blendSliderLabel](int val) {
        blendCanvas->setRatio(val);
        blendSliderLabel->setText(viewport_->viewMode() == 1 ? i18n::tr("卷帘位置：%1%").arg(val) : i18n::tr("洋葱皮透明度：%1%").arg(val));
    });
    blendCanvas->setRatioChangedHandler([blendSlider, blendSliderLabel](int val) {
        const QSignalBlocker b(blendSlider); blendSlider->setValue(val);
        blendSliderLabel->setText(i18n::tr("卷帘位置：%1%").arg(val));
    });
    connect(flickerPlayPause, &QPushButton::clicked, flickerController_, &ImageFlickerController::togglePlaying);
    connect(flickerStep, &QPushButton::clicked, flickerController_, &ImageFlickerController::stepOnce);
    connect(flickerInterval, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int ms) { flickerController_->setIntervalMs(ms); notifyInputsChanged(); });
    connect(flickerController_, &ImageFlickerController::showingSideChanged, this, [this, blendCanvas](bool showRight) {
        blendCanvas->setFlickerShowRight(showRight); setProperty("imageFlickerShowingRight", showRight); viewport_->updateFlickerControls();
    });
    connect(flickerController_, &ImageFlickerController::stateChanged, viewport_, &ImageViewportController::updateFlickerControls);
    auto* liveTimer = new QTimer(this); liveTimer->setSingleShot(true); liveTimer->setInterval(180);
    connect(liveTimer, &QTimer::timeout, this, [this]() {
        if (!busy() && !restoring_ && !(rulesDialog_ && rulesDialog_->isEditing())
            && !viewport_->leftImage().isNull() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare();
    });
    auto schedLive = [this, liveTimer]() {
        notifyInputsChanged();
        if (rulesDialog_ && rulesDialog_->isEditing()) return;
        if (!busy() && !restoring_ && !viewport_->leftImage().isNull() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) liveTimer->start();
    };
    connect(diffModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        updateDiffPaneTitle();
        if (rulesDialog_ && rulesDialog_->isEditing()) return;
        if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) startCompare();
    });
    connect(channelCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        notifyInputsChanged();
        if (rulesDialog_ && rulesDialog_->isEditing()) return;
        viewport_->refreshPreviews();
        if (viewport_->lastInspectedPos().x() >= 0) {
            viewport_->inspectPixel(viewport_->lastInspectedPos().x(), viewport_->lastInspectedPos().y());
        }
        if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) {
            startCompare();
        }
    });
    connect(offsetXSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, blendCanvas, schedLive](int) {
        blendCanvas->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value()));
        schedLive();
    });
    connect(offsetYSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, blendCanvas, schedLive](int) {
        blendCanvas->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value()));
        schedLive();
    });
    for (QComboBox* rot : {leftRotationCombo_, rightRotationCombo_}) connect(rot, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { triggerSideTransformRecompare(); });
    for (QCheckBox* fl : {leftFlipHCheck_, leftFlipVCheck_, rightFlipHCheck_, rightFlipVCheck_}) connect(fl, &QCheckBox::toggled, this, [this](bool) { triggerSideTransformRecompare(); });
    connect(resetSideTransformsButton_, &QPushButton::clicked, this, [this]() {
        if (busy()) return;
        const QSignalBlocker b1(leftRotationCombo_), b2(rightRotationCombo_), b3(leftFlipHCheck_), b4(leftFlipVCheck_), b5(rightFlipHCheck_), b6(rightFlipVCheck_);
        leftRotationCombo_->setCurrentIndex(0); rightRotationCombo_->setCurrentIndex(0);
        leftFlipHCheck_->setChecked(false); leftFlipVCheck_->setChecked(false); rightFlipHCheck_->setChecked(false); rightFlipVCheck_->setChecked(false);
        triggerSideTransformRecompare();
    });
    if (rulesDialog_) {
        rulesDialog_->setApplyHandler([this]() {
            updateDiffPaneTitle();
            if (!busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
                startCompare();
            } else if (viewport_) {
                viewport_->refreshPreviews();
            }
        });
    }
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
            if (zoomQuickValue_) zoomQuickValue_->setText(i18n::tr("%1%").arg(v));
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
    connect(zoomInButton_, &QPushButton::clicked, viewport_, &ImageViewportController::zoomIn);
    connect(zoomOutButton_, &QPushButton::clicked, viewport_, &ImageViewportController::zoomOut);
    connect(fitButton_, &QPushButton::clicked, viewport_, &ImageViewportController::fitPreviews);
    connect(measureToggleButton_, &QPushButton::toggled, this, &ImageComparePage::setMeasureMode);
    connect(loupeToggleButton_, &QPushButton::toggled, this, &ImageComparePage::setLoupeEnabled);
    connect(prevFrameButton_, &QPushButton::clicked, this, [this]() { selectFrame(comparedPageIndex_ - 1); });
    connect(nextFrameButton_, &QPushButton::clicked, this, [this]() { selectFrame(comparedPageIndex_ + 1); });
    connect(nextDiffFrameButton_, &QPushButton::clicked, this, &ImageComparePage::nextDifferingFrame);
    connect(frameSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int oneBased) {
        if (!restoring_ && oneBased - 1 != comparedPageIndex_) selectFrame(oneBased - 1);
    });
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
    workflowux::configureExport(saveDifferenceButton_, i18n::tr("原始 PNG 差异图，不包含黄色导航框"));
    workflowux::installStandardShortcuts(
        this, startButton_, cancelButton_, previousRegionButton_, nextRegionButton_,
        [this]() {
            if (regionController_ && regionController_->pendingDragAction() != ImageRegionController::PendingDragAction::None) {
                regionController_->cancelPendingDrag();
                return true;
            }
            return false;
        });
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
    if (watched == diffPane_ && event && event->type() == QEvent::Resize
        && navigatorOverlay_ && navigatorOverlay_->isVisible()) {
        navigatorOverlay_->repositionInParent();
    }
    if (viewport_ && viewport_->handleEventFilter(watched, event)) return true;
    return QWidget::eventFilter(watched, event);
}

void ImageComparePage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (navigatorOverlay_ && navigatorOverlay_->isVisible()) {
        navigatorOverlay_->repositionInParent();
    }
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
bool ImageComparePage::rejectBusyDrop() { if (!busy()) return false; setDropStatus(i18n::tr("图片比较正在运行，请等待任务结束后再替换输入。")); return true; }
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
        setDropStatus(i18n::tr("请拖入一个或两个本地图片文件。")); return;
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
    statusLabel_->setText(i18n::tr("正在加载单侧图像：%1...").arg(QFileInfo(path).fileName()));
    QPointer<ImageComparePage> self(this);
    const bool started = runner_->startSingleSidePreview(path, [self, rightSide, path](bool canceled, bool ok, const QImage& img,
                                                                  const imagecompare::ImageMetadata& sideMeta,
                                                                  const QString& csFallback) {
        if (!self) return;
        self->setRunning(false);
        if (canceled) { self->statusLabel_->setText(i18n::tr("单侧图像预览已取消。")); return; }
        if (self->inputPath(rightSide) != path.trimmed()) return;
        if (!ok || img.isNull()) { self->statusLabel_->setText(i18n::tr("无法解码单侧图像：") + QFileInfo(path).fileName()); return; }
        self->comparedLeftPath_ = rightSide ? QString() : path; self->comparedRightPath_ = rightSide ? path : QString();
        self->leftMetadata_ = rightSide ? imagecompare::ImageMetadata() : sideMeta;
        self->rightMetadata_ = rightSide ? sideMeta : imagecompare::ImageMetadata();
        if (self->metadataPanel_) self->metadataPanel_->setMetadata(self->leftMetadata_, self->rightMetadata_, rightSide ? QString() : csFallback, rightSide ? csFallback : QString());
        const QSize trueSz(sideMeta.width > 0 ? sideMeta.width : img.width(), sideMeta.height > 0 ? sideMeta.height : img.height());
        self->viewport_->setImages(rightSide ? QImage() : img, rightSide ? img : QImage(), QImage(),
                                   rightSide ? QSize() : trueSz, rightSide ? trueSz : QSize(), trueSz, QPoint(0, 0), {}, 0, 0);
        self->comparedPageIndex_ = 0; self->totalPageCount_ = qMax(1, sideMeta.pageCount);
        const QString meta = i18n::tr("%1 × %2；%3").arg(trueSz.width()).arg(trueSz.height()).arg(QFileInfo(path).fileName());
        self->leftMetadataLabel_->setText(rightSide ? i18n::tr("左侧：空") : (i18n::tr("左侧：") + meta));
        self->rightMetadataLabel_->setText(rightSide ? (i18n::tr("右侧：") + meta) : i18n::tr("右侧：空"));
        self->setPreview(true); self->viewport_->refreshPreviews();
        if (self->downsampledBanner_) {
            constexpr quint64 kPreviewHintPixelThreshold = 16ull * 1024ull * 1024ull;
            const quint64 px = static_cast<quint64>(qMax(0, trueSz.width())) * static_cast<quint64>(qMax(0, trueSz.height()));
            const bool isUltra = px > kPreviewHintPixelThreshold;
            self->downsampledBanner_->setVisible(isUltra);
            if (isUltra) {
                self->downsampledBanner_->setText(
                    i18n::tr("超清原图（%1 MP > 16 MP）：画布已自动降采样以保持流畅缩放与低内存。")
                        .arg(static_cast<double>(px) / 1000000.0, 0, 'f', 1));
            }
        }
        self->statusLabel_->setText(i18n::tr("单侧图像预览：%1（另一侧为空）").arg(QFileInfo(path).fileName()));
    });
    if (!started) {
        setRunning(false);
    }
}

QJsonObject ImageComparePage::sessionState() const
{
    ImageSessionState s;
    s.leftPath = leftEdit_->text();
    s.rightPath = rightEdit_->text();
    s.tolerance = toleranceSpin_->value();
    s.compareAlpha = alphaCheck_->isChecked();
    s.ignoreColorEnabled = ignoreColorCheck_->isChecked();
    s.ignoreColor = ignoreColor_;
    s.ignoreTolerance = ignoreTolSpin_->value();
    s.offsetX = offsetXSpin_->value();
    s.offsetY = offsetYSpin_->value();
    s.diffMode = diffModeCombo_->currentIndex();
    s.channel = channelCombo_->currentIndex();
    s.perceptualTolerance = perceptualToggle_ && perceptualToggle_->isChecked();
    s.zoomPercent = viewport_->zoomPercent();
    s.fitToWindow = viewport_->fitToWindow();
    s.leftRotation = comboRotationDegrees(leftRotationCombo_);
    s.rightRotation = comboRotationDegrees(rightRotationCombo_);
    s.leftFlipH = leftFlipHCheck_->isChecked();
    s.leftFlipV = leftFlipVCheck_->isChecked();
    s.rightFlipH = rightFlipHCheck_->isChecked();
    s.rightFlipV = rightFlipVCheck_->isChecked();
    s.flickerIntervalMs = flickerController_->intervalMs();
    return s.toJson();
}

bool ImageComparePage::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) { if (error) *error = i18n::tr("图片任务仍在运行，请等待结束后再恢复会话。"); return false; }
    restoring_ = true;
    const ImageSessionState s = ImageSessionState::fromJson(state);
    leftEdit_->setText(s.leftPath);
    rightEdit_->setText(s.rightPath);
    toleranceSpin_->setValue(s.tolerance);
    alphaCheck_->setChecked(s.compareAlpha);
    ignoreColorCheck_->setChecked(s.ignoreColorEnabled);
    ignoreColor_ = s.ignoreColor;
    ignoreTolSpin_->setValue(s.ignoreTolerance);
    offsetXSpin_->setValue(s.offsetX);
    offsetYSpin_->setValue(s.offsetY);
    if (s.diffMode >= 0 && s.diffMode < diffModeCombo_->count()) diffModeCombo_->setCurrentIndex(s.diffMode);
    updateDiffPaneTitle();
    if (s.channel >= 0 && s.channel < channelCombo_->count()) channelCombo_->setCurrentIndex(s.channel);
    if (perceptualToggle_) perceptualToggle_->setChecked(s.perceptualTolerance);
    if (perceptualQuickToggle_) perceptualQuickToggle_->setChecked(s.perceptualTolerance);
    setComboRotationDegrees(leftRotationCombo_, s.leftRotation);
    setComboRotationDegrees(rightRotationCombo_, s.rightRotation);
    leftFlipHCheck_->setChecked(s.leftFlipH);
    leftFlipVCheck_->setChecked(s.leftFlipV);
    rightFlipHCheck_->setChecked(s.rightFlipH);
    rightFlipVCheck_->setChecked(s.rightFlipV);
    setFlickerIntervalMs(s.flickerIntervalMs);
    viewport_->setZoomPercent(s.zoomPercent);
    viewport_->setFitToWindow(s.fitToWindow);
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
    opts.pageIndex = requestedPageIndex_;
    if (regionController_) regionController_->applyToOptions(&opts);
    return opts;
}

void ImageComparePage::setCompareRoi(const QRect& r, bool re) { if (regionController_) regionController_->setRoi(r, re); }
void ImageComparePage::addIgnoreMask(const QRect& r, bool re) { if (regionController_) regionController_->addIgnoreMask(r, re); }
void ImageComparePage::clearRegionMasks(bool re) { if (regionController_) regionController_->clearRegions(re); }
void ImageComparePage::setScaleToFitMismatch(bool en, bool re) { if (regionController_) regionController_->setScaleToFitMismatch(en, re); }
bool ImageComparePage::isScaleToFitMismatch() const { return regionController_ && regionController_->scaleToFitMismatch(); }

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
void ImageComparePage::pickIgnoreColor() { if (busy()) return; const QColor c = AppleColorDialog::getColor(ignoreColor_, this, i18n::tr("选择忽略颜色"), true); if (c.isValid()) setIgnoreColor(c, true); }
void ImageComparePage::setSideTransform(bool r, int deg, bool fh, bool fv, bool re) { if (busy()) return; QComboBox* rc = r ? rightRotationCombo_ : leftRotationCombo_; QCheckBox* fhb = r ? rightFlipHCheck_ : leftFlipHCheck_; QCheckBox* fvb = r ? rightFlipVCheck_ : leftFlipVCheck_; { const QSignalBlocker b1(rc), b2(fhb), b3(fvb); setComboRotationDegrees(rc, deg); fhb->setChecked(fh); fvb->setChecked(fv); } notifyInputsChanged(); if (re && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) startCompare(); }
void ImageComparePage::setFlickerIntervalMs(int ms) { const int cl = qBound(150, ms, 2000); if (auto* s = findChild<QSpinBox*>(QStringLiteral("imageFlickerInterval"))) { const QSignalBlocker b(s); s->setValue(cl); } flickerController_->setIntervalMs(cl); notifyInputsChanged(); }
void ImageComparePage::setMetadataPanelVisible(bool v) { if (metadataPanel_) metadataPanel_->setVisible(v); if (metadataToggleButton_ && metadataToggleButton_->isChecked() != v) { const QSignalBlocker b(metadataToggleButton_); metadataToggleButton_->setChecked(v); } }
void ImageComparePage::browseLeft() { const QString p = workflowux::browseOpenFile(this, i18n::tr("选择左侧图像"), leftEdit_->text(), rightEdit_->text(), QStringLiteral("image"), formatregistry::fileDialogFilter(QStringLiteral("picture"))); if (!p.isEmpty()) { leftEdit_->setText(p); if (!rightEdit_->text().trimmed().isEmpty()) startCompare(); } }
void ImageComparePage::browseRight() { const QString p = workflowux::browseOpenFile(this, i18n::tr("选择右侧图像"), rightEdit_->text(), leftEdit_->text(), QStringLiteral("image"), formatregistry::fileDialogFilter(QStringLiteral("picture"))); if (!p.isEmpty()) { rightEdit_->setText(p); if (!leftEdit_->text().trimmed().isEmpty()) startCompare(); } }
