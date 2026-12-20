#ifndef BFC_IMAGECOMPAREDIALOG_LAYOUT_H
#define BFC_IMAGECOMPAREDIALOG_LAYOUT_H

#include "responsivecommandbar.h"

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
#include <QVBoxLayout>
#include <functional>

namespace imagecomparedialog_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline QWidget* imagePane(const QString& title,
                          QLabel* label,
                          QScrollArea* scroll,
                          QWidget* parent,
                          QLabel* headerBadge = nullptr)
{
    QFrame* pane = new QFrame(parent);
    pane->setProperty("surfacePane", true);
    QVBoxLayout* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(6, 4, 6, 6);
    layout->setSpacing(3);
    if (headerBadge) {
        auto* headerRow = new QHBoxLayout;
        headerRow->setContentsMargins(0, 0, 0, 0);
        headerRow->setSpacing(8);
        QLabel* header = new QLabel(title, pane);
        header->setProperty("paneHeader", true);
        headerRow->addWidget(header);
        headerRow->addWidget(headerBadge);
        headerRow->addStretch(1);
        layout->addLayout(headerRow);
    } else {
        QLabel* header = new QLabel(title, pane);
        header->setProperty("paneHeader", true);
        layout->addWidget(header);
    }
    scroll->setWidgetResizable(false);
    scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    label->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    label->resize(280, 280);
    scroll->setWidget(label);
    layout->addWidget(scroll);
    return pane;
}

struct DiffWorkbenchWidgets {
    QSplitter* splitter = nullptr;
    QSlider* toleranceSlider = nullptr;
    QLabel* toleranceValueLabel = nullptr;
    QSlider* zoomSlider = nullptr;
    QLabel* zoomValueLabel = nullptr;
    QPushButton* fitButton = nullptr;
    QLabel* sizeMismatchBanner = nullptr;
    QLabel* summaryLabel = nullptr;
    QListWidget* regionList = nullptr;
};

inline QComboBox* makeRotationCombo(const QString& objectName, QWidget* parent)
{
    auto* combo = new QComboBox(parent);
    combo->setObjectName(objectName);
    combo->addItem(QStringLiteral("0°"), 0);
    combo->addItem(QStringLiteral("90°"), 90);
    combo->addItem(QStringLiteral("180°"), 180);
    combo->addItem(QStringLiteral("270°"), 270);
    combo->setToolTip(text("该侧参与真实像素比对的顺时针旋转角度"));
    return combo;
}

inline DiffWorkbenchWidgets buildDifferenceSplitter(QWidget* owner,
                                                     QLabel* leftImageLabel,
                                                     QScrollArea* leftScroll,
                                                     QLabel* rightImageLabel,
                                                     QScrollArea* rightScroll,
                                                     QLabel* diffImageLabel,
                                                     QScrollArea* diffScroll,
                                                     ResponsiveCommandBar* previewControls,
                                                     std::function<void()> onLayoutChanged = {})
{
    DiffWorkbenchWidgets out;
    out.sizeMismatchBanner = new QLabel(owner);
    out.sizeMismatchBanner->setObjectName(QStringLiteral("imageSizeMismatchBanner"));
    out.sizeMismatchBanner->setStyleSheet(
        QStringLiteral("QLabel { color: #FFFFFF; background: #DC2626; border-radius: 3px;"
                       " padding: 1px 6px; font-weight: 600; font-size: 11px; }"));
    out.sizeMismatchBanner->setVisible(false);

    QWidget* leftPane = imagePane(text("左侧 A"), leftImageLabel, leftScroll, owner);
    QWidget* rightPane = imagePane(text("右侧 B"), rightImageLabel, rightScroll, owner);
    QWidget* diffPane = imagePane(
        text("差异图（红：显著差异 · 蓝：容差内差异）"),
        diffImageLabel, diffScroll, owner, out.sizeMismatchBanner);

    QFrame* leftControls = new QFrame(owner);
    leftControls->setObjectName(QStringLiteral("imageQuickControlPanel"));
    leftControls->setProperty("surfacePane", true);
    leftControls->setFixedWidth(168);
    auto* ctrlLayout = new QVBoxLayout(leftControls);
    ctrlLayout->setContentsMargins(6, 4, 6, 4);
    ctrlLayout->setSpacing(3);
    auto* ctrlTitle = new QLabel(text("实时控制"), leftControls);
    ctrlTitle->setProperty("paneHeader", true);
    ctrlLayout->addWidget(ctrlTitle);

    auto* tolHeader = new QHBoxLayout;
    tolHeader->addWidget(new QLabel(text("容差"), leftControls));
    out.toleranceValueLabel = new QLabel(QStringLiteral("0 / 255"), leftControls);
    tolHeader->addStretch(1);
    tolHeader->addWidget(out.toleranceValueLabel);
    ctrlLayout->addLayout(tolHeader);
    out.toleranceSlider = new QSlider(Qt::Horizontal, leftControls);
    out.toleranceSlider->setObjectName(QStringLiteral("imageQuickToleranceSlider"));
    out.toleranceSlider->setRange(0, 255);
    out.toleranceSlider->setValue(0);
    ctrlLayout->addWidget(out.toleranceSlider);

    auto* zoomHeader = new QHBoxLayout;
    zoomHeader->addWidget(new QLabel(text("缩放"), leftControls));
    out.zoomValueLabel = new QLabel(text("适应"), leftControls);
    zoomHeader->addStretch(1);
    zoomHeader->addWidget(out.zoomValueLabel);
    ctrlLayout->addLayout(zoomHeader);
    out.zoomSlider = new QSlider(Qt::Horizontal, leftControls);
    out.zoomSlider->setObjectName(QStringLiteral("imageQuickZoomSlider"));
    out.zoomSlider->setRange(25, 400);
    out.zoomSlider->setValue(100);
    ctrlLayout->addWidget(out.zoomSlider);

    out.fitButton = new QPushButton(text("适应窗口"), leftControls);
    out.fitButton->setObjectName(QStringLiteral("imageQuickFitButton"));
    out.fitButton->setProperty("compactAction", true);
    ctrlLayout->addWidget(out.fitButton);

    auto* legend = new QLabel(
        text("<span style='color:#dc2626;'>●</span>超容差 "
             "<span style='color:#2563eb;'>●</span>容差内 "
             "<span style='color:#6b7280;'>●</span>一致"),
        leftControls);
    legend->setTextFormat(Qt::RichText);
    legend->setStyleSheet(QStringLiteral("QLabel { font-size: 11px; color: palette(windowText); }"));
    legend->setWordWrap(true);
    ctrlLayout->addWidget(legend);
    ctrlLayout->addStretch(1);
    leftControls->setMinimumHeight(0);
    leftControls->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);

    QFrame* rightInspector = new QFrame(owner);
    rightInspector->setObjectName(QStringLiteral("imageRegionInspectorPanel"));
    rightInspector->setProperty("surfacePane", true);
    rightInspector->setFixedWidth(216);
    auto* inspLayout = new QVBoxLayout(rightInspector);
    inspLayout->setContentsMargins(6, 4, 6, 4);
    inspLayout->setSpacing(3);
    auto* inspTitle = new QLabel(text("差异摘要与区域"), rightInspector);
    inspTitle->setProperty("paneHeader", true);
    inspLayout->addWidget(inspTitle);
    out.summaryLabel = new QLabel(text("等待比较..."), rightInspector);
    out.summaryLabel->setObjectName(QStringLiteral("imageQuickMetaSummary"));
    out.summaryLabel->setWordWrap(true);
    out.summaryLabel->setStyleSheet(QStringLiteral("QLabel { font-size: 11px; }"));
    inspLayout->addWidget(out.summaryLabel);
    out.regionList = new QListWidget(rightInspector);
    out.regionList->setObjectName(QStringLiteral("imageRegionList"));
    out.regionList->setUniformItemSizes(true);
    out.regionList->setAlternatingRowColors(true);
    out.regionList->setMinimumHeight(24);
    inspLayout->addWidget(out.regionList, 1);
    rightInspector->setMinimumHeight(0);
    rightInspector->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);

    QWidget* workbench = new QWidget(owner);
    workbench->setObjectName(QStringLiteral("imageDiffWorkbench"));
    workbench->setMinimumHeight(0);
    auto* wbLayout = new QHBoxLayout(workbench);
    wbLayout->setContentsMargins(0, 0, 0, 0);
    wbLayout->setSpacing(4);
    wbLayout->addWidget(leftControls);
    wbLayout->addWidget(diffPane, 1);
    wbLayout->addWidget(rightInspector);

    QSplitter* topPair = new QSplitter(Qt::Horizontal, owner);
    topPair->setObjectName(QStringLiteral("imageTopPairSplitter"));
    topPair->addWidget(leftPane);
    topPair->addWidget(rightPane);
    topPair->setStretchFactor(0, 1);
    topPair->setStretchFactor(1, 1);
    QSplitter* splitter = new QSplitter(Qt::Vertical, owner);
    splitter->setObjectName(QStringLiteral("imageDifferenceSplitter"));
    splitter->addWidget(topPair);
    splitter->addWidget(workbench);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    out.splitter = splitter;

    auto* layoutToggle = new QPushButton(text("三栏并排"), owner);
    layoutToggle->setObjectName(QStringLiteral("imageLayoutToggle"));
    layoutToggle->setCheckable(true);
    layoutToggle->setProperty("compactAction", true);
    layoutToggle->setToolTip(text("在上下三窗格（适合横图）与并排三栏（适合竖图）之间切换"));
    previewControls->addButton(layoutToggle, ResponsiveCommandBar::WideOnly);
    QObject::connect(layoutToggle, &QPushButton::toggled, owner,
                     [owner, splitter, topPair, workbench, wbLayout,
                      leftPane, rightPane, diffPane, leftControls, rightInspector,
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
            wbLayout->insertWidget(1, diffPane, 1);
            leftControls->show();
            rightInspector->show();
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

} // namespace imagecomparedialog_detail

#endif // BFC_IMAGECOMPAREDIALOG_LAYOUT_H
