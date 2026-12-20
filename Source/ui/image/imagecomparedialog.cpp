#include "imagecomparedialog.h"
#include "imagecomparedialog_layout.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "imageblendcanvas.h"
#include "imageflickercontroller.h"
#include "imagemetadatapanel.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

using imagecomparedialog_detail::makeRotationCombo;
using imagecomparedialog_detail::text;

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
      previousRegionButton_(new QPushButton(text("上一处"), this)),
      nextRegionButton_(new QPushButton(text("下一处"), this)),
      saveDifferenceButton_(new QPushButton(text("保存差异图..."), this)),
      swapButton_(new QPushButton(text("交换"), this)),
      flickerController_(new ImageFlickerController(this)),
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
    regionStateLabel_->setObjectName(QStringLiteral("imageRegionState"));
    previewStateLabel_->setObjectName(QStringLiteral("imagePreviewState"));

    for (QPushButton* button : {zoomOutButton_, zoomInButton_, fitButton_, rotateLeftButton_,
                                rotateRightButton_, flipHorizontalButton_, flipVerticalButton_}) {
        button->setProperty("compactAction", true);
        button->setMinimumWidth(64);
    }
    fitButton_->setToolTip(text("适应窗口"));
    rotateLeftButton_->setToolTip(text("视图向左旋转 90°"));
    rotateRightButton_->setToolTip(text("视图向右旋转 90°"));
    flipHorizontalButton_->setToolTip(text("视图水平翻转"));
    flipVerticalButton_->setToolTip(text("视图垂直翻转"));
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
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_, text("左侧图像路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_, text("右侧图像路径"));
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
    flickerModeButton_ = new QPushButton(text("闪烁"), this);
    flickerModeButton_->setObjectName(QStringLiteral("imageFlickerMode"));
    flickerModeButton_->setCheckable(true);
    flickerModeButton_->setProperty("filterPill", true);
    flickerModeButton_->setToolTip(text("自动闪烁对比：按可调间隔交替切换 A 与 B 快速捕捉细微改动"));
    QButtonGroup* viewModeGroup = new QButtonGroup(this);
    viewModeGroup->setExclusive(true);
    viewModeGroup->addButton(differenceModeButton, 0);
    viewModeGroup->addButton(splitModeButton_, 1);
    viewModeGroup->addButton(onionModeButton_, 2);
    viewModeGroup->addButton(flickerModeButton_, 3);
    connect(viewModeGroup, &QButtonGroup::idClicked, this, &ImageCompareDialog::setViewMode);

    autoAlignButton_ = new QPushButton(text("自动对齐"), this);
    autoAlignButton_->setObjectName(QStringLiteral("imageAutoAlignButton"));
    autoAlignButton_->setProperty("compactAction", true);
    autoAlignButton_->setToolTip(text("自动计算最佳像素偏移 (X, Y) 并重新比较"));
    metadataToggleButton_ = new QPushButton(text("元数据"), this);
    metadataToggleButton_->setObjectName(QStringLiteral("imageMetadataToggle"));
    metadataToggleButton_->setCheckable(true);
    metadataToggleButton_->setProperty("compactAction", true);
    metadataToggleButton_->setToolTip(text("展开/收起 EXIF、DPI、色深与色彩空间并排对照面板"));

    controls->addButton(differenceModeButton, ResponsiveCommandBar::Essential);
    controls->addButton(splitModeButton_, ResponsiveCommandBar::Essential);
    controls->addButton(onionModeButton_, ResponsiveCommandBar::Essential);
    controls->addButton(flickerModeButton_, ResponsiveCommandBar::Essential);
    controls->addButton(autoAlignButton_, ResponsiveCommandBar::Secondary, text("自动对齐"));
    controls->addButton(metadataToggleButton_, ResponsiveCommandBar::Secondary, text("元数据"));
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

    QHBoxLayout* transformRow = new QHBoxLayout;
    transformRow->setContentsMargins(0, 0, 0, 0);
    transformRow->setSpacing(6);
    leftRotationCombo_ = makeRotationCombo(QStringLiteral("imageLeftRotation"), sessionAdvancedRow);
    leftFlipHCheck_ = new QCheckBox(text("横翻"), sessionAdvancedRow);
    leftFlipHCheck_->setObjectName(QStringLiteral("imageLeftFlipH"));
    leftFlipVCheck_ = new QCheckBox(text("纵翻"), sessionAdvancedRow);
    leftFlipVCheck_->setObjectName(QStringLiteral("imageLeftFlipV"));
    rightRotationCombo_ = makeRotationCombo(QStringLiteral("imageRightRotation"), sessionAdvancedRow);
    rightFlipHCheck_ = new QCheckBox(text("横翻"), sessionAdvancedRow);
    rightFlipHCheck_->setObjectName(QStringLiteral("imageRightFlipH"));
    rightFlipVCheck_ = new QCheckBox(text("纵翻"), sessionAdvancedRow);
    rightFlipVCheck_->setObjectName(QStringLiteral("imageRightFlipV"));
    resetSideTransformsButton_ = new QPushButton(text("重置单侧变换"), sessionAdvancedRow);
    resetSideTransformsButton_->setObjectName(QStringLiteral("imageResetSideTransforms"));
    resetSideTransformsButton_->setProperty("compactAction", true);
    transformRow->addWidget(new QLabel(text("左侧比对变换"), sessionAdvancedRow));
    transformRow->addWidget(leftRotationCombo_);
    transformRow->addWidget(leftFlipHCheck_);
    transformRow->addWidget(leftFlipVCheck_);
    transformRow->addSpacing(12);
    transformRow->addWidget(new QLabel(text("右侧比对变换"), sessionAdvancedRow));
    transformRow->addWidget(rightRotationCombo_);
    transformRow->addWidget(rightFlipHCheck_);
    transformRow->addWidget(rightFlipVCheck_);
    transformRow->addSpacing(8);
    transformRow->addWidget(resetSideTransformsButton_);
    transformRow->addStretch(1);
    sessionAdvancedRoot->addLayout(transformRow);
    sessionAdvancedRow->setVisible(false);

    connect(diffModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!restoring_ && !comparedLeftPath_.isEmpty() && !comparedRightPath_.isEmpty() && !busy()) startCompare();
    });
    connect(channelCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        refreshPreviews();
    });
    connect(offsetXSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        notifyInputsChanged();
        if (blendCanvas_) blendCanvas_->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value()));
    });
    connect(offsetYSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        notifyInputsChanged();
        if (blendCanvas_) blendCanvas_->setRightOffset(QPoint(offsetXSpin_->value(), offsetYSpin_->value()));
    });
    for (QComboBox* rot : {leftRotationCombo_, rightRotationCombo_}) {
        connect(rot, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
            triggerSideTransformRecompare();
        });
    }
    for (QCheckBox* flip : {leftFlipHCheck_, leftFlipVCheck_, rightFlipHCheck_, rightFlipVCheck_}) {
        connect(flip, &QCheckBox::toggled, this, [this](bool) {
            triggerSideTransformRecompare();
        });
    }
    connect(resetSideTransformsButton_, &QPushButton::clicked, this, [this]() {
        if (busy()) return;
        {
            const QSignalBlocker b1(leftRotationCombo_), b2(rightRotationCombo_),
                b3(leftFlipHCheck_), b4(leftFlipVCheck_), b5(rightFlipHCheck_), b6(rightFlipVCheck_);
            leftRotationCombo_->setCurrentIndex(0);
            rightRotationCombo_->setCurrentIndex(0);
            leftFlipHCheck_->setChecked(false);
            leftFlipVCheck_->setChecked(false);
            rightFlipHCheck_->setChecked(false);
            rightFlipVCheck_->setChecked(false);
        }
        triggerSideTransformRecompare();
    });

    ResponsiveCommandBar* previewControls = new ResponsiveCommandBar(
        QStringLiteral("imagePreviewCommandBar"), this);
    previewControls->addButton(previousRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addButton(nextRegionButton_, ResponsiveCommandBar::Essential);
    previewControls->addButton(zoomOutButton_, ResponsiveCommandBar::Essential, text("缩小"));
    previewControls->addButton(zoomInButton_, ResponsiveCommandBar::Essential, text("放大"));
    previewControls->addButton(fitButton_, ResponsiveCommandBar::Essential, text("适应"));
    previewControls->addButton(rotateLeftButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(rotateRightButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(flipHorizontalButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(flipVerticalButton_, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(saveDifferenceButton_, ResponsiveCommandBar::Secondary, text("保存差异图"));
    previewControls->addWidget(regionStateLabel_, 1);
    previewControls->addWidget(previewStateLabel_, 1);

    const auto wb = imagecomparedialog_detail::buildDifferenceSplitter(
        this, leftImageLabel_, leftScroll_, rightImageLabel_, rightScroll_,
        differenceImageLabel_, differenceScroll_, previewControls,
        [this]() { if (fitToWindow_) refreshPreviews(); });
    QSplitter* splitter = wb.splitter;
    toleranceQuickSlider_ = wb.toleranceSlider;
    toleranceQuickValue_ = wb.toleranceValueLabel;
    zoomQuickSlider_ = wb.zoomSlider;
    zoomQuickValue_ = wb.zoomValueLabel;
    quickFitButton_ = wb.fitButton;
    sizeMismatchBanner_ = wb.sizeMismatchBanner;
    regionSummaryLabel_ = wb.summaryLabel;
    regionList_ = wb.regionList;

    QWidget* blendPane = new QWidget(this);
    blendPane->setObjectName(QStringLiteral("imageBlendPane"));
    QVBoxLayout* blendLayout = new QVBoxLayout(blendPane);
    blendLayout->setContentsMargins(0, 0, 0, 0);
    blendLayout->setSpacing(6);
    blendCanvas_ = new ImageBlendCanvas(blendPane);

    blendSliderBar_ = new QWidget(blendPane);
    QHBoxLayout* sliderRow = new QHBoxLayout(blendSliderBar_);
    sliderRow->setContentsMargins(8, 2, 8, 2);
    sliderRow->setSpacing(8);
    blendSliderLabel_ = new QLabel(text("卷帘位置：50%"), blendSliderBar_);
    blendSliderLabel_->setObjectName(QStringLiteral("imageBlendLabel"));
    blendSlider_ = new QSlider(Qt::Horizontal, blendSliderBar_);
    blendSlider_->setObjectName(QStringLiteral("imageBlendSlider"));
    blendSlider_->setRange(5, 95);
    blendSlider_->setValue(50);
    sliderRow->addWidget(blendSliderLabel_);
    sliderRow->addWidget(blendSlider_, 1);

    flickerBar_ = new QWidget(blendPane);
    flickerBar_->setObjectName(QStringLiteral("imageFlickerBar"));
    QHBoxLayout* flickerRow = new QHBoxLayout(flickerBar_);
    flickerRow->setContentsMargins(8, 2, 8, 2);
    flickerRow->setSpacing(8);
    flickerPlayPauseButton_ = new QPushButton(text("暂停"), flickerBar_);
    flickerPlayPauseButton_->setObjectName(QStringLiteral("imageFlickerPlayPause"));
    flickerPlayPauseButton_->setProperty("compactAction", true);
    flickerStepButton_ = new QPushButton(text("单步切换 A/B"), flickerBar_);
    flickerStepButton_->setObjectName(QStringLiteral("imageFlickerStep"));
    flickerStepButton_->setProperty("compactAction", true);
    flickerIntervalSpin_ = new QSpinBox(flickerBar_);
    flickerIntervalSpin_->setObjectName(QStringLiteral("imageFlickerInterval"));
    flickerIntervalSpin_->setRange(150, 2000);
    flickerIntervalSpin_->setSingleStep(50);
    flickerIntervalSpin_->setValue(500);
    flickerIntervalSpin_->setSuffix(text(" ms"));
    flickerStateLabel_ = new QLabel(text("当前显示：A"), flickerBar_);
    flickerStateLabel_->setObjectName(QStringLiteral("imageFlickerState"));
    flickerRow->addWidget(flickerPlayPauseButton_);
    flickerRow->addWidget(flickerStepButton_);
    flickerRow->addWidget(new QLabel(text("闪烁间隔"), flickerBar_));
    flickerRow->addWidget(flickerIntervalSpin_);
    flickerRow->addWidget(flickerStateLabel_);
    flickerRow->addStretch(1);
    flickerBar_->setVisible(false);

    blendLayout->addWidget(blendCanvas_, 1);
    blendLayout->addWidget(blendSliderBar_);
    blendLayout->addWidget(flickerBar_);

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
    connect(flickerPlayPauseButton_, &QPushButton::clicked, this, [this]() {
        flickerController_->togglePlaying();
    });
    connect(flickerStepButton_, &QPushButton::clicked, this, [this]() {
        flickerController_->stepOnce();
    });
    connect(flickerIntervalSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int ms) {
        flickerController_->setIntervalMs(ms);
        notifyInputsChanged();
    });
    connect(flickerController_, &ImageFlickerController::showingSideChanged, this, [this](bool showRight) {
        if (blendCanvas_) blendCanvas_->setFlickerShowRight(showRight);
        setProperty("imageFlickerShowingRight", showRight);
        updateFlickerControls();
    });
    connect(flickerController_, &ImageFlickerController::stateChanged, this, [this]() {
        updateFlickerControls();
    });

    viewportStack_ = new QStackedWidget(this);
    viewportStack_->setObjectName(QStringLiteral("imageViewportStack"));
    viewportStack_->addWidget(splitter);
    viewportStack_->addWidget(blendPane);
    viewportStack_->setCurrentIndex(0);
    setProperty("imageViewMode", 0);
    setProperty("imageFlickerShowingRight", false);

    metadataPanel_ = new ImageMetadataPanel(this);
    metadataPanel_->setVisible(false);

    imageMetadataRow->setVisible(false);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(2);
    sessionContentLayout->addWidget(viewportStack_, 1);
    sessionContentLayout->addWidget(imageMetadataRow);
    sessionContentLayout->addWidget(metadataPanel_);
    sessionContentLayout->addWidget(previewControls);

    QWidget* pixelBar = new QWidget(sessionContent);
    pixelBar->setObjectName(QStringLiteral("imagePixelBar"));
    pixelBar->setFixedHeight(20);
    QHBoxLayout* pixelLayout = new QHBoxLayout(pixelBar);
    pixelLayout->setContentsMargins(8, 1, 8, 1);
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
    blendCanvas_->setLeaveHandler([this]() { resetPixelInfo(); });
    blendCanvas_->setZoomStepHandler([this](int step) {
        if (step > 0) zoomIn();
        else zoomOut();
    });
    for (QScrollArea* area : {leftScroll_, rightScroll_, differenceScroll_}) {
        area->viewport()->installEventFilter(this);
    }

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathsWidget, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);
    connectPreviewScrollSync();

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
    const auto copyImageAction = [this](const char* label, const QImage* img, const char* doneMsg) {
        auto* act = new QAction(text(label), this);
        connect(act, &QAction::triggered, this, [this, img, doneMsg]() {
            if (!img->isNull()) {
                QApplication::clipboard()->setImage(transformedPreview(*img));
                statusLabel_->setText(text(doneMsg));
            }
        });
        return act;
    };
    shellCommands.edit = {{QString(), nullptr, buttonAction(text("自动对齐偏移"), autoAlignButton_)},
                          {QString(), nullptr, buttonAction(text("向左旋转"), rotateLeftButton_)},
                          {QString(), nullptr, buttonAction(text("向右旋转"), rotateRightButton_)},
                          {QString(), nullptr, buttonAction(text("水平翻转"), flipHorizontalButton_)},
                          {QString(), nullptr, buttonAction(text("垂直翻转"), flipVerticalButton_)},
                          {QString(), nullptr, copyImageAction("复制左侧图像到剪贴板", &leftPreviewImage_, "已复制左侧图像到剪贴板。")},
                          {QString(), nullptr, copyImageAction("复制右侧图像到剪贴板", &rightPreviewImage_, "已复制右侧图像到剪贴板。")},
                          {QString(), nullptr, copyImageAction("复制差异图到剪贴板", &differencePreviewImage_, "已复制差异图到剪贴板。")}};
    shellCommands.search = {{QString(), nullptr, buttonAction(text("上一处"), previousRegionButton_)},
                            {QString(), nullptr, buttonAction(text("下一处"), nextRegionButton_)}};
    shellCommands.view = {{QString(), nullptr, buttonAction(text("放大"), zoomInButton_)},
                          {QString(), nullptr, buttonAction(text("缩小"), zoomOutButton_)},
                          {QString(), nullptr, buttonAction(text("适合窗口"), fitButton_)},
                          {QString(), nullptr, buttonAction(text("元数据与 EXIF 对照"), metadataToggleButton_)}};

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
    auto* liveRecompareTimer = new QTimer(this);
    liveRecompareTimer->setSingleShot(true);
    liveRecompareTimer->setInterval(180);
    connect(liveRecompareTimer, &QTimer::timeout, this, [this]() {
        if (!busy() && !restoring_ && !leftPreviewImage_.isNull()
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    });
    const auto scheduleLiveRecompare = [this, liveRecompareTimer]() {
        notifyInputsChanged();
        if (!busy() && !restoring_ && !leftPreviewImage_.isNull()
            && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            liveRecompareTimer->start();
        }
    };
    connect(toleranceSpin_, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this, scheduleLiveRecompare](int value) {
        if (toleranceQuickSlider_) {
            const QSignalBlocker b(toleranceQuickSlider_);
            toleranceQuickSlider_->setValue(value);
        }
        if (toleranceQuickValue_) {
            toleranceQuickValue_->setText(QStringLiteral("%1 / 255").arg(value));
        }
        scheduleLiveRecompare();
    });
    if (toleranceQuickSlider_) {
        connect(toleranceQuickSlider_, &QSlider::valueChanged, this, [this](int value) {
            if (toleranceQuickValue_) {
                toleranceQuickValue_->setText(QStringLiteral("%1 / 255").arg(value));
            }
            if (toleranceSpin_ && toleranceSpin_->value() != value) {
                toleranceSpin_->setValue(value);
            }
        });
    }
    if (zoomQuickSlider_) {
        connect(zoomQuickSlider_, &QSlider::valueChanged, this, [this](int value) {
            fitToWindow_ = false;
            zoomPercent_ = value;
            refreshPreviews();
        });
    }
    if (quickFitButton_) {
        connect(quickFitButton_, &QPushButton::clicked, this, &ImageCompareDialog::fitPreviews);
    }
    if (regionList_) {
        connect(regionList_, &QListWidget::currentRowChanged, this, [this](int row) {
            if (row < 0 || row >= differenceRegions_.size() || row == currentRegionIndex_) return;
            currentRegionIndex_ = row;
            refreshPreviews();
            centerCurrentRegion();
        });
    }
    connect(alphaCheck_, &QCheckBox::toggled, this, [scheduleLiveRecompare](bool) {
        scheduleLiveRecompare();
    });
    connect(ignoreColorCheck_, &QCheckBox::toggled, this, [this, scheduleLiveRecompare]() {
        scheduleLiveRecompare();
        if (lastInspectedPos_.x() >= 0) inspectPixel(lastInspectedPos_.x(), lastInspectedPos_.y());
    });
    connect(ignoreTolSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, scheduleLiveRecompare]() {
        scheduleLiveRecompare();
        if (lastInspectedPos_.x() >= 0) inspectPixel(lastInspectedPos_.x(), lastInspectedPos_.y());
    });
    connect(ignoreColorBtn_, &QPushButton::clicked, this, &ImageCompareDialog::pickIgnoreColor);
    connect(leftButton_, &QPushButton::clicked, this, &ImageCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &ImageCompareDialog::browseRight);
    connect(startButton_, &QPushButton::clicked, this, &ImageCompareDialog::startCompare);
    connect(cancelButton_, &QPushButton::clicked, this, &ImageCompareDialog::cancelCompare);
    connect(autoAlignButton_, &QPushButton::clicked, this, &ImageCompareDialog::runAutoAlign);
    connect(metadataToggleButton_, &QPushButton::toggled, this,
            [this, imageMetadataRow](bool checked) {
        imageMetadataRow->setVisible(checked);
        setMetadataPanelVisible(checked);
    });
    connect(zoomInButton_, &QPushButton::clicked, this, &ImageCompareDialog::zoomIn);
    connect(zoomOutButton_, &QPushButton::clicked, this, &ImageCompareDialog::zoomOut);
    connect(fitButton_, &QPushButton::clicked, this, &ImageCompareDialog::fitPreviews);
    connect(rotateLeftButton_, &QPushButton::clicked, this, &ImageCompareDialog::rotateLeft);
    connect(rotateRightButton_, &QPushButton::clicked, this, &ImageCompareDialog::rotateRight);
    connect(flipHorizontalButton_, &QPushButton::clicked, this, &ImageCompareDialog::flipHorizontal);
    connect(flipVerticalButton_, &QPushButton::clicked, this, &ImageCompareDialog::flipVertical);
    connect(previousRegionButton_, &QPushButton::clicked, this, &ImageCompareDialog::previousDifferenceRegion);
    connect(nextRegionButton_, &QPushButton::clicked, this, &ImageCompareDialog::nextDifferenceRegion);
    connect(saveDifferenceButton_, &QPushButton::clicked, this, &ImageCompareDialog::saveDifferenceImage);
    connect(swapButton_, &QPushButton::clicked, this, &ImageCompareDialog::swapSides);
    connect(advancedButton, &QToolButton::toggled, this,
            [advancedButton, sessionAdvancedRow](bool checked) {
        sessionAdvancedRow->setVisible(checked);
        advancedButton->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    workflowux::configureExport(saveDifferenceButton_, text("原始 PNG 差异图，不包含黄色导航框"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_,
                                         previousRegionButton_, nextRegionButton_);
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                differenceModeButton, advancedButton, swapButton_, startButton_,
                                cancelButton_, toleranceSpin_, alphaCheck_,
                                previousRegionButton_, nextRegionButton_, saveDifferenceButton_,
                                differenceScroll_});
    updatePreviewState();
    updateRegionState();
    updateFlickerControls();
    setPreview(false);
    setRunning(false);
    resizeTimer_ = new QTimer(this);
    resizeTimer_->setSingleShot(true);
    resizeTimer_->setInterval(0);
    connect(resizeTimer_, &QTimer::timeout, this, [this]() {
        if (fitToWindow_ && !leftPreviewImage_.isNull()) refreshPreviews();
    });
}

ImageCompareDialog::~ImageCompareDialog()
{
    if (flickerController_) {
        flickerController_->setActive(false);
    }
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}
