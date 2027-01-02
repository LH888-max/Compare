#include "imageworkbenchlayout.h"
#include "apptheme.h"
#include "responsivecommandbar.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QObject>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace imagecomparepage_detail {


QWidget* imagePane(const QString& title,
                   QLabel* label,
                   QScrollArea* scroll,
                   QWidget* parent,
                   QLabel* headerBadge)
{
    QFrame* pane = new QFrame(parent);
    pane->setFrameShape(QFrame::NoFrame);
    QVBoxLayout* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* hdrBar = new QWidget(pane);
    auto* headerRow = new QHBoxLayout(hdrBar);
    headerRow->setContentsMargins(10, 4, 10, 4);
    headerRow->setSpacing(8);
    QLabel* header = new QLabel(title, hdrBar);
    header->setProperty("paneHeader", true);
    headerRow->addWidget(header);
    if (headerBadge) {
        headerRow->addWidget(headerBadge);
    }
    headerRow->addStretch(1);
    layout->addWidget(hdrBar);
    auto* divider = new QFrame(pane);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Plain);
    layout->addWidget(divider);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(false);
    scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    label->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    label->resize(280, 280);
    scroll->setWidget(label);
    layout->addWidget(scroll, 1);
    return pane;
}

void updateLegendText(QLabel* legend)
{
    if (!legend) return;
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    legend->setText(
        i18n::tr("<span style='white-space:nowrap;'><span style='color:%1;'>●</span>&nbsp;超容差</span> "
             "<span style='white-space:nowrap;'><span style='color:%2;'>●</span>&nbsp;容差内</span> "
             "<span style='white-space:nowrap;'><span style='color:%3;'>●</span>&nbsp;一致</span>")
            .arg(tk.danger.name(), tk.accent.name(), tk.textMuted.name()));
}

QComboBox* makeRotationCombo(const QString& objectName, QWidget* parent)
{
    auto* combo = new QComboBox(parent);
    combo->setObjectName(objectName);
    combo->addItem(QStringLiteral("0°"), 0);
    combo->addItem(QStringLiteral("90°"), 90);
    combo->addItem(QStringLiteral("180°"), 180);
    combo->addItem(QStringLiteral("270°"), 270);
    combo->setToolTip(i18n::tr("该侧参与真实像素比对的顺时针旋转角度"));
    return combo;
}

DiffWorkbenchWidgets buildDifferenceSplitter(QWidget* owner,
                                             QLabel* leftImageLabel,
                                             QScrollArea* leftScroll,
                                             QLabel* rightImageLabel,
                                             QScrollArea* rightScroll,
                                             QLabel* diffImageLabel,
                                             QScrollArea* diffScroll,
                                             ResponsiveCommandBar* previewControls,
                                             std::function<void()> onLayoutChanged,
                                             QWidget* extraLeftSection)
{
    DiffWorkbenchWidgets out;
    out.sizeMismatchBanner = new QLabel(owner);
    out.sizeMismatchBanner->setObjectName(QStringLiteral("imageSizeMismatchBanner"));
    out.sizeMismatchBanner->setProperty("role", QStringLiteral("dangerBanner"));
    out.sizeMismatchBanner->setVisible(false);

    QWidget* leftPane = imagePane(i18n::tr("左侧 A"), leftImageLabel, leftScroll, owner);
    QWidget* rightPane = imagePane(i18n::tr("右侧 B"), rightImageLabel, rightScroll, owner);
    QWidget* diffPane = imagePane(
        i18n::tr("差异图（红：显著差异 · 蓝：容差内差异）"),
        diffImageLabel, diffScroll, owner, out.sizeMismatchBanner);

    QFrame* leftControls = new QFrame(owner);
    leftControls->setObjectName(QStringLiteral("imageQuickControlPanel"));
    leftControls->setProperty("appleInspector", true);
    leftControls->setProperty("appleInspectorSide", QStringLiteral("left"));
    leftControls->setMinimumWidth(148);
    leftControls->setMaximumWidth(280);
    auto* leftControlsOuter = new QVBoxLayout(leftControls);
    leftControlsOuter->setContentsMargins(0, 0, 0, 0);
    leftControlsOuter->setSpacing(0);
    auto* leftScrollWrap = new QScrollArea(leftControls);
    leftScrollWrap->setFrameShape(QFrame::NoFrame);
    leftScrollWrap->setWidgetResizable(true);
    leftScrollWrap->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    leftScrollWrap->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    leftScrollWrap->setProperty("borderlessScroll", true);
    auto* leftInner = new QWidget(leftScrollWrap);
    auto* ctrlLayout = new QVBoxLayout(leftInner);
    ctrlLayout->setContentsMargins(10, 8, 10, 8);
    ctrlLayout->setSpacing(6);
    leftScrollWrap->setWidget(leftInner);
    leftControlsOuter->addWidget(leftScrollWrap);
    auto* ctrlHeaderRow = new QHBoxLayout;
    ctrlHeaderRow->setContentsMargins(0, 0, 0, 0);
    auto* ctrlTitle = new QLabel(i18n::tr("实时控制"), leftControls);
    ctrlTitle->setProperty("paneHeader", true);
    auto* collapseLeftBtn = new QToolButton(leftControls);
    collapseLeftBtn->setObjectName(QStringLiteral("imageCollapseLeftSidebar"));
    collapseLeftBtn->setText(QString::fromUtf8("\xE2\x80\xB9"));
    collapseLeftBtn->setToolTip(i18n::tr("折叠实时控制侧栏"));
    collapseLeftBtn->setAutoRaise(true);
    collapseLeftBtn->setProperty("statusBarControl", true);
    ctrlHeaderRow->addWidget(ctrlTitle);
    ctrlHeaderRow->addStretch(1);
    ctrlHeaderRow->addWidget(collapseLeftBtn);
    ctrlLayout->addLayout(ctrlHeaderRow);

    auto* tolHeader = new QHBoxLayout;
    tolHeader->addWidget(new QLabel(i18n::tr("容差"), leftControls));
    out.toleranceValueLabel = new QLabel(QStringLiteral("0 / 255"), leftControls);
    tolHeader->addStretch(1);
    tolHeader->addWidget(out.toleranceValueLabel);
    ctrlLayout->addLayout(tolHeader);
    out.toleranceSlider = new QSlider(Qt::Horizontal, leftControls);
    out.toleranceSlider->setObjectName(QStringLiteral("imageQuickToleranceSlider"));
    out.toleranceSlider->setRange(0, 255);
    out.toleranceSlider->setValue(0);
    ctrlLayout->addWidget(out.toleranceSlider);

    out.perceptualQuickToggle = new ToggleSwitch(i18n::tr("感知容差"), leftControls);
    out.perceptualQuickToggle->setObjectName(QStringLiteral("imageQuickPerceptualToggle"));
    out.perceptualQuickToggle->setToolTip(i18n::tr("启用感知色差与 1px 抗锯齿边缘降噪，减少肉眼不可察觉的压缩与亚像素噪点误报"));
    ctrlLayout->addWidget(out.perceptualQuickToggle);

    auto* zoomHeader = new QHBoxLayout;
    zoomHeader->addWidget(new QLabel(i18n::tr("缩放"), leftControls));
    out.zoomValueLabel = new QLabel(i18n::tr("适应"), leftControls);
    zoomHeader->addStretch(1);
    zoomHeader->addWidget(out.zoomValueLabel);
    ctrlLayout->addLayout(zoomHeader);
    out.zoomSlider = new QSlider(Qt::Horizontal, leftControls);
    out.zoomSlider->setObjectName(QStringLiteral("imageQuickZoomSlider"));
    out.zoomSlider->setRange(25, 400);
    out.zoomSlider->setValue(100);
    ctrlLayout->addWidget(out.zoomSlider);

    out.fitButton = new QPushButton(i18n::tr("适应窗口"), leftControls);
    out.fitButton->setObjectName(QStringLiteral("imageQuickFitButton"));
    out.fitButton->setIcon(apptheme::icon(apptheme::IconId::FitView));
    out.fitButton->setIconSize(QSize(14, 14));
    out.fitButton->setProperty("compactAction", true);
    ctrlLayout->addWidget(out.fitButton);

    auto* legend = new QLabel(leftControls);
    legend->setTextFormat(Qt::RichText);
    legend->setProperty("role", QStringLiteral("mutedHint"));
    legend->setWordWrap(true);
    updateLegendText(legend);
    ctrlLayout->addWidget(legend);
    out.legendLabel = legend;
    if (extraLeftSection) {
        ctrlLayout->addWidget(extraLeftSection);
    }
    ctrlLayout->addStretch(1);
    leftControls->setMinimumHeight(0);
    leftControls->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);

    QFrame* rightInspector = new QFrame(owner);
    rightInspector->setObjectName(QStringLiteral("imageRegionInspectorPanel"));
    rightInspector->setProperty("appleInspector", true);
    rightInspector->setProperty("appleInspectorSide", QStringLiteral("right"));
    rightInspector->setMinimumWidth(168);
    rightInspector->setMaximumWidth(340);
    auto* inspLayout = new QVBoxLayout(rightInspector);
    inspLayout->setContentsMargins(10, 8, 10, 8);
    inspLayout->setSpacing(6);
    auto* inspHeaderRow = new QHBoxLayout;
    inspHeaderRow->setContentsMargins(0, 0, 0, 0);
    auto* inspTitle = new QLabel(i18n::tr("差异摘要与区域"), rightInspector);
    inspTitle->setProperty("paneHeader", true);
    auto* collapseRightBtn = new QToolButton(rightInspector);
    collapseRightBtn->setObjectName(QStringLiteral("imageCollapseRightSidebar"));
    collapseRightBtn->setText(QString::fromUtf8("\xE2\x80\xBA"));
    collapseRightBtn->setToolTip(i18n::tr("折叠差异区域侧栏"));
    collapseRightBtn->setAutoRaise(true);
    collapseRightBtn->setProperty("statusBarControl", true);
    inspHeaderRow->addWidget(inspTitle);
    inspHeaderRow->addStretch(1);
    inspHeaderRow->addWidget(collapseRightBtn);
    inspLayout->addLayout(inspHeaderRow);
    out.summaryLabel = new QLabel(i18n::tr("等待比较..."), rightInspector);
    out.summaryLabel->setObjectName(QStringLiteral("imageQuickMetaSummary"));
    out.summaryLabel->setWordWrap(true);
    out.summaryLabel->setProperty("role", QStringLiteral("mutedHint"));
    inspLayout->addWidget(out.summaryLabel);
    out.regionList = new QListWidget(rightInspector);
    out.regionList->setObjectName(QStringLiteral("imageRegionList"));
    out.regionList->setUniformItemSizes(true);
    out.regionList->setAlternatingRowColors(true);
    out.regionList->setMinimumHeight(24);
    inspLayout->addWidget(out.regionList, 1);
    rightInspector->setMinimumHeight(0);
    rightInspector->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);

    auto* workbench = new QSplitter(Qt::Horizontal, owner);
    workbench->setObjectName(QStringLiteral("imageDiffWorkbench"));
    workbench->setChildrenCollapsible(false);
    workbench->setMinimumHeight(0);
    workbench->addWidget(leftControls);
    workbench->addWidget(diffPane);
    workbench->addWidget(rightInspector);
    workbench->setStretchFactor(0, 0);
    workbench->setStretchFactor(1, 1);
    workbench->setStretchFactor(2, 0);
    workbench->setSizes(QList<int>() << 182 << 640 << 224);

    auto* leftSidebarToggle = new QPushButton(i18n::tr("控制栏"), owner);
    leftSidebarToggle->setObjectName(QStringLiteral("imageLeftSidebarToggle"));
    leftSidebarToggle->setCheckable(true);
    leftSidebarToggle->setChecked(true);
    leftSidebarToggle->setProperty("compactAction", true);
    leftSidebarToggle->setToolTip(i18n::tr("显示或折叠左侧实时控制面板"));
    auto* rightSidebarToggle = new QPushButton(i18n::tr("区域栏"), owner);
    rightSidebarToggle->setObjectName(QStringLiteral("imageRightSidebarToggle"));
    rightSidebarToggle->setCheckable(true);
    rightSidebarToggle->setChecked(true);
    rightSidebarToggle->setProperty("compactAction", true);
    rightSidebarToggle->setToolTip(i18n::tr("显示或折叠右侧差异摘要与区域面板"));
    previewControls->addButton(leftSidebarToggle, ResponsiveCommandBar::WideOnly);
    previewControls->addButton(rightSidebarToggle, ResponsiveCommandBar::WideOnly);

    QObject::connect(leftSidebarToggle, &QPushButton::toggled, owner, [leftControls, onLayoutChanged](bool vis) {
        leftControls->setVisible(vis);
        if (onLayoutChanged) QTimer::singleShot(0, leftControls, onLayoutChanged);
    });
    QObject::connect(rightSidebarToggle, &QPushButton::toggled, owner, [rightInspector, onLayoutChanged](bool vis) {
        rightInspector->setVisible(vis);
        if (onLayoutChanged) QTimer::singleShot(0, rightInspector, onLayoutChanged);
    });
    QObject::connect(collapseLeftBtn, &QToolButton::clicked, leftSidebarToggle, [leftSidebarToggle]() {
        leftSidebarToggle->setChecked(false);
    });
    QObject::connect(collapseRightBtn, &QToolButton::clicked, rightSidebarToggle, [rightSidebarToggle]() {
        rightSidebarToggle->setChecked(false);
    });

    QSplitter* topPair = new QSplitter(Qt::Horizontal, owner);
    topPair->setObjectName(QStringLiteral("imageTopPairSplitter"));
    topPair->setChildrenCollapsible(false);
    topPair->addWidget(leftPane);
    topPair->addWidget(rightPane);
    topPair->setStretchFactor(0, 1);
    topPair->setStretchFactor(1, 1);
    QSplitter* splitter = new QSplitter(Qt::Vertical, owner);
    splitter->setObjectName(QStringLiteral("imageDifferenceSplitter"));
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(topPair);
    splitter->addWidget(workbench);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    workflowux::persistSplitter(workbench, QStringLiteral("image_workbench"));
    workflowux::persistSplitter(topPair, QStringLiteral("image_top_pair"));
    workflowux::persistSplitter(splitter, QStringLiteral("image_diff_vertical"));
    out.splitter = splitter;

    auto* layoutToggle = new QPushButton(i18n::tr("三栏并排"), owner);
    layoutToggle->setObjectName(QStringLiteral("imageLayoutToggle"));
    layoutToggle->setCheckable(true);
    layoutToggle->setProperty("compactAction", true);
    layoutToggle->setToolTip(i18n::tr("在上下三窗格（适合横图）与并排三栏（适合竖图）之间切换"));
    previewControls->addButton(layoutToggle, ResponsiveCommandBar::WideOnly);
    QObject::connect(layoutToggle, &QPushButton::toggled, owner,
                     [owner, splitter, topPair, workbench,
                      leftPane, rightPane, diffPane, leftControls, rightInspector,
                      leftSidebarToggle, rightSidebarToggle,
                      onLayoutChanged](bool threeCol) {
        if (threeCol) {
            leftControls->hide();
            rightInspector->hide();
            workbench->hide();
            workbench->setParent(owner);
            splitter->setOrientation(Qt::Horizontal);
            splitter->insertWidget(0, leftPane);
            splitter->insertWidget(1, rightPane);
            splitter->insertWidget(2, diffPane);
            topPair->hide();
            topPair->setParent(owner);
            splitter->setStretchFactor(0, 1);
            splitter->setStretchFactor(1, 1);
            splitter->setStretchFactor(2, 1);
        } else {
            topPair->addWidget(leftPane);
            topPair->addWidget(rightPane);
            topPair->show();
            workbench->insertWidget(1, diffPane);
            workbench->setStretchFactor(1, 1);
            leftControls->setVisible(leftSidebarToggle->isChecked());
            rightInspector->setVisible(rightSidebarToggle->isChecked());
            workbench->show();
            splitter->setOrientation(Qt::Vertical);
            splitter->insertWidget(0, topPair);
            splitter->insertWidget(1, workbench);
            splitter->setStretchFactor(0, 1);
            splitter->setStretchFactor(1, 1);
        }
        if (onLayoutChanged) {
            QTimer::singleShot(0, owner, onLayoutChanged);
        }
    });
    return out;
}

} // namespace imagecomparepage_detail
