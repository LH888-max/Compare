#include "imagecomparedialog.h"

#include "formatregistry.h"
#include "imagecomparethread.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QCheckBox>
#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTransform>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QWidget* imagePane(const QString& title,
                   QLabel* label,
                   QScrollArea* scroll,
                   QWidget* parent)
{
    QGroupBox* group = new QGroupBox(title, parent);
    QVBoxLayout* layout = new QVBoxLayout(group);
    scroll->setWidgetResizable(false);
    scroll->setAlignment(Qt::AlignCenter);
    label->setAlignment(Qt::AlignCenter);
    label->resize(280, 280);
    scroll->setWidget(label);
    layout->addWidget(scroll);
    return group;
}

} // namespace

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
      regionStateLabel_(new QLabel(this)),
      previewStateLabel_(new QLabel(this)),
      thread_(0),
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
        button->setFixedWidth(64);
    }
    fitButton_->setToolTip(text("适应窗口"));
    rotateLeftButton_->setToolTip(text("向左旋转 90°"));
    rotateRightButton_->setToolTip(text("向右旋转 90°"));
    flipHorizontalButton_->setToolTip(text("水平翻转"));
    flipVerticalButton_->setToolTip(text("垂直翻转"));
    previousRegionButton_->setToolTip(text("循环定位到上一个差异区域"));
    nextRegionButton_->setToolTip(text("循环定位到下一个差异区域"));
    saveDifferenceButton_->setToolTip(text("原子保存未叠加导航框的 PNG 差异图"));
    previousRegionButton_->setProperty("compactAction", true);
    nextRegionButton_->setProperty("compactAction", true);
    saveDifferenceButton_->setProperty("compactAction", true);
    swapButton_->setProperty("compactAction", true);
    previousRegionButton_->setFixedWidth(76);
    nextRegionButton_->setFixedWidth(76);
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);

    toleranceSpin_->setRange(0, 255);
    toleranceSpin_->setValue(0);
    toleranceSpin_->setSuffix(text(" / 255"));
    alphaCheck_->setChecked(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    differenceImageLabel_->setStyleSheet(text("background:#181818;"));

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
    QPushButton* rangeModeButton = new QPushButton(text("范围"), this);
    QPushButton* blendModeButton = new QPushButton(text("混合"), this);
    QPushButton* minorButton = new QPushButton(text("次要"), this);
    QPushButton* metadataButton = new QPushButton(text("元数据"), this);
    differenceModeButton->setObjectName(QStringLiteral("imageDifferenceMode"));
    rangeModeButton->setObjectName(QStringLiteral("imageRangeMode"));
    blendModeButton->setObjectName(QStringLiteral("imageBlendMode"));
    minorButton->setObjectName(QStringLiteral("imageMinor"));
    metadataButton->setObjectName(QStringLiteral("imageMetadata"));
    differenceModeButton->setCheckable(true);
    differenceModeButton->setChecked(true);
    rangeModeButton->setEnabled(false);
    blendModeButton->setEnabled(false);
    minorButton->setEnabled(false);
    metadataButton->setEnabled(false);
    rangeModeButton->setToolTip(text("当前版本尚无独立范围比较底座"));
    blendModeButton->setToolTip(text("当前版本尚无独立混合比较底座"));
    minorButton->setToolTip(text("当前版本尚无次要差异分类底座"));
    metadataButton->setToolTip(text("当前仅显示基础尺寸与字节信息"));
    controls->addButton(differenceModeButton, ResponsiveCommandBar::Essential);
    controls->addButton(rangeModeButton, ResponsiveCommandBar::WideOnly);
    controls->addButton(blendModeButton, ResponsiveCommandBar::WideOnly);
    controls->addButton(minorButton, ResponsiveCommandBar::WideOnly);
    controls->addButton(advancedButton, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addButton(swapButton_, ResponsiveCommandBar::Essential, text("交换"));
    startButton_->setText(text("重新比较"));
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(metadataButton, ResponsiveCommandBar::WideOnly);
    controls->addButton(cancelButton_, ResponsiveCommandBar::Secondary, text("取消"));

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QHBoxLayout* sessionAdvancedLayout = new QHBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(6);
    sessionAdvancedLayout->addWidget(new QLabel(text("通道容差"), sessionAdvancedRow));
    sessionAdvancedLayout->addWidget(toleranceSpin_);
    sessionAdvancedLayout->addWidget(alphaCheck_);
    sessionAdvancedLayout->addStretch(1);
    sessionAdvancedRow->setVisible(false);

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
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(4);
    sessionContentLayout->addWidget(previewControls);
    sessionContentLayout->addWidget(splitter, 1);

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
                          {QString(), nullptr, saveDifferenceAction_}};
    const auto buttonAction = [this](const QString& label, QPushButton* button) {
        QAction* action = new QAction(label, this);
        connect(action, &QAction::triggered, button, &QPushButton::click);
        return action;
    };
    shellCommands.edit = {{QString(), nullptr, buttonAction(text("向左旋转"), rotateLeftButton_)},
                          {QString(), nullptr, buttonAction(text("向右旋转"), rotateRightButton_)},
                          {QString(), nullptr, buttonAction(text("水平翻转"), flipHorizontalButton_)},
                          {QString(), nullptr, buttonAction(text("垂直翻转"), flipVerticalButton_)}};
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
    connect(toleranceSpin_, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, &ImageCompareDialog::notifyInputsChanged);
    connect(alphaCheck_, &QCheckBox::toggled, this, &ImageCompareDialog::notifyInputsChanged);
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
}

ImageCompareDialog::~ImageCompareDialog()
{
    if (thread_) {
        thread_->disconnect(this);
        thread_->requestCancel();
        thread_->wait();
    }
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
    const QWidget* hit = childAt(mapFromGlobal(globalPos));
    if (!hit) return std::nullopt;
    for (bool right : {false, true}) {
        const QWidget* scroll = right ? rightScroll_ : leftScroll_;
        const QWidget* preview = right ? rightImageLabel_ : leftImageLabel_;
        const QWidget* edit = right ? rightEdit_ : leftEdit_;
        const QWidget* browse = right ? rightButton_ : leftButton_;
        for (const QWidget* widget : {scroll, preview, edit, browse}) {
            if (widget == hit || widget->isAncestorOf(hit)) return right;
        }
    }
    return std::nullopt;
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
        const QString previous = inputPath(right);
        if (!previous.isEmpty() && QDir::cleanPath(previous) != QDir::cleanPath(paths.first())
            && QMessageBox::question(
                   this, text("确认替换输入"),
                   text("当前%1图片已载入，是否替换为拖入的文件？").arg(right ? text("右侧") : text("左侧")),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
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
            {QStringLiteral("imageCompareAlpha"), alphaCheck_->isChecked()}};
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
    restoring_ = false;
    return true;
}

void ImageCompareDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    if (!fitToWindow_ || leftPreviewImage_.isNull()) {
        return;
    }
    QTimer::singleShot(0, this, [this]() {
        if (fitToWindow_) {
            refreshPreviews();
        }
    });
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

void ImageCompareDialog::startCompare()
{
    if (thread_) {
        return;
    }
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        QMessageBox::warning(this, text("缺少图像"), text("请选择左右两个图像文件。"));
        return;
    }

    imagecompare::ImageCompareOptions options;
    options.channelTolerance = toleranceSpin_->value();
    options.includeAlpha = alphaCheck_->isChecked();
    options.createDifferenceImage = true;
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
    thread_ = new ImageCompareThread(leftPath, rightPath, options, this);
    ImageCompareThread* runningThread = thread_;
    connect(runningThread, &ImageCompareThread::progressUpdated, this,
            [this, runningThread](int rowsTotal, int rowsProcessed) {
        if (thread_ == runningThread && !runningThread->cancelRequested()) {
            updateProgress(rowsTotal, rowsProcessed);
        }
    });
    connect(runningThread, &QThread::finished, this, [this, runningThread]() {
        runningThread->deleteLater();
        if (thread_ != runningThread) return;
        const auto& result = runningThread->result();
        if (result.canceled) comparisonCanceled();
        else if (!result.ok) comparisonFailed(result.error);
        else comparisonCompleted(result);
        thread_ = nullptr;
        setRunning(false);
    });
    setRunning(true);
    thread_->start();
}

void ImageCompareDialog::cancelCompare()
{
    if (!thread_) {
        return;
    }
    thread_->requestCancel();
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
    leftPreviewImage_ = QImage(comparedLeftPath_);
    rightPreviewImage_ = QImage(comparedRightPath_);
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
    const QString bounds = result.differenceBounds.isNull()
        ? text("无")
        : text("(%1,%2) %3×%4")
              .arg(result.differenceBounds.x())
              .arg(result.differenceBounds.y())
              .arg(result.differenceBounds.width())
              .arg(result.differenceBounds.height());
    statusLabel_->setText(
        text("图像比较完成：A %1×%2，B %3×%4；差异像素 %5 / %6；最大通道差 %7；差异边界 %8。")
            .arg(result.widthA)
            .arg(result.heightA)
            .arg(result.widthB)
            .arg(result.heightB)
            .arg(result.differingPixels)
            .arg(result.totalPixels)
            .arg(result.maxChannelDifference)
            .arg(bounds));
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
}

void ImageCompareDialog::refreshPreviews()
{
    showImagePreview(leftImageLabel_, leftScroll_, leftPreviewImage_);
    showImagePreview(rightImageLabel_, rightScroll_, rightPreviewImage_);
    showImagePreview(differenceImageLabel_, differenceScroll_, differencePreviewImage_);
    updatePreviewState();
    updateRegionState();
    centerCurrentRegion();
}

QImage ImageCompareDialog::transformedPreview(const QImage& image) const
{
    if (image.isNull()) {
        return image;
    }
    QImage transformed = image.mirrored(flipHorizontal_, flipVertical_);
    if (rotationDegrees_ != 0) {
        QTransform transform;
        transform.rotate(rotationDegrees_);
        transformed = transformed.transformed(transform, Qt::SmoothTransformation);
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
            QPainter painter(&rendered);
            painter.fillRect(renderedRegion, QColor(255, 210, 0, 45));
            QPen pen(QColor(255, 210, 0));
            pen.setWidth(3);
            painter.setPen(pen);
            painter.drawRect(renderedRegion.adjusted(1.5, 1.5, -1.5, -1.5));
        }
    }
    const QPixmap pixmap = QPixmap::fromImage(rendered);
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
