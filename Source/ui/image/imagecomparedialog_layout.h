#ifndef BFC_IMAGECOMPAREDIALOG_LAYOUT_H
#define BFC_IMAGECOMPAREDIALOG_LAYOUT_H

#include "responsivecommandbar.h"

#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QScrollArea>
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
                          QWidget* parent)
{
    QFrame* pane = new QFrame(parent);
    pane->setProperty("surfacePane", true);
    QVBoxLayout* layout = new QVBoxLayout(pane);
    layout->setContentsMargins(6, 4, 6, 6);
    layout->setSpacing(3);
    QLabel* header = new QLabel(title, pane);
    header->setProperty("paneHeader", true);
    scroll->setWidgetResizable(false);
    scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    label->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    label->resize(280, 280);
    scroll->setWidget(label);
    layout->addWidget(header);
    layout->addWidget(scroll);
    return pane;
}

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

inline QSplitter* buildDifferenceSplitter(QWidget* owner,
                                          QLabel* leftImageLabel,
                                          QScrollArea* leftScroll,
                                          QLabel* rightImageLabel,
                                          QScrollArea* rightScroll,
                                          QLabel* diffImageLabel,
                                          QScrollArea* diffScroll,
                                          ResponsiveCommandBar* previewControls,
                                          std::function<void()> onLayoutChanged = {})
{
    QWidget* leftPane = imagePane(text("左侧 A"), leftImageLabel, leftScroll, owner);
    QWidget* rightPane = imagePane(text("右侧 B"), rightImageLabel, rightScroll, owner);
    QWidget* diffPane = imagePane(text("差异图（红：显著差异 · 蓝：容差内差异）"), diffImageLabel, diffScroll, owner);
    QSplitter* topPair = new QSplitter(Qt::Horizontal, owner);
    topPair->setObjectName(QStringLiteral("imageTopPairSplitter"));
    topPair->addWidget(leftPane);
    topPair->addWidget(rightPane);
    topPair->setStretchFactor(0, 1);
    topPair->setStretchFactor(1, 1);
    QSplitter* splitter = new QSplitter(Qt::Vertical, owner);
    splitter->setObjectName(QStringLiteral("imageDifferenceSplitter"));
    splitter->addWidget(topPair);
    splitter->addWidget(diffPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);

    auto* layoutToggle = new QPushButton(text("三栏并排"), owner);
    layoutToggle->setObjectName(QStringLiteral("imageLayoutToggle"));
    layoutToggle->setCheckable(true);
    layoutToggle->setProperty("compactAction", true);
    layoutToggle->setToolTip(text("在上下三窗格（适合横图）与并排三栏（适合竖图）之间切换"));
    previewControls->addButton(layoutToggle, ResponsiveCommandBar::WideOnly);
    QObject::connect(layoutToggle, &QPushButton::toggled, owner,
                     [owner, splitter, topPair, leftPane, rightPane, diffPane, onLayoutChanged](bool threeCol) {
        if (threeCol) {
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
            splitter->setOrientation(Qt::Vertical);
            splitter->insertWidget(0, topPair);
            splitter->insertWidget(1, diffPane);
            splitter->setStretchFactor(0, 3);
            splitter->setStretchFactor(1, 2);
        }
        if (onLayoutChanged) {
            QTimer::singleShot(0, owner, onLayoutChanged);
        }
    });
    return splitter;
}

} // namespace imagecomparedialog_detail

#endif // BFC_IMAGECOMPAREDIALOG_LAYOUT_H
