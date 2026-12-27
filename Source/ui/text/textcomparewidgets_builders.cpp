#include "textcomparewidgets.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "textcodec.h"
#include "textlexer.h"
#include "textpreviewedit.h"
#include "textsessioncodec.h"
#include "textvisualhighlighter.h"
#include "workflowux.h"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QSpinBox>
#include <QSplitter>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace textcomparewidgets {

namespace {
inline QString text(const char* value) { return QString::fromUtf8(value); }

class RulerFormatLabel final : public QLabel {
public:
    using QLabel::QLabel;
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const QRect r = contentsRect();
        const QString elided = fontMetrics().elidedText(text(), Qt::ElideRight, r.width());
        p.setPen(palette().color(foregroundRole()));
        p.setFont(font());
        p.drawText(r, alignment(), elided);
    }
};
}

void installStandalonePalette(QWidget* widget)
{
    widget->setPalette(apptheme::buildPalette(false));
}

void configurePathCombos(QComboBox* leftEdit, QComboBox* rightEdit,
                         QPushButton* leftBtn, QPushButton* rightBtn,
                         const QString& leftPath, const QString& rightPath)
{
    leftEdit->setObjectName(QStringLiteral("textLeftPath"));
    rightEdit->setObjectName(QStringLiteral("textRightPath"));
    leftBtn->setObjectName(QStringLiteral("textLeftBrowse"));
    rightBtn->setObjectName(QStringLiteral("textRightBrowse"));
    for (QComboBox* c : {leftEdit, rightEdit}) {
        c->setEditable(true);
        c->setInsertPolicy(QComboBox::NoInsert);
        c->setMaxCount(12);
        c->setMaxVisibleItems(12);
        c->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        c->setMinimumHeight(24);
    }
    leftEdit->lineEdit()->setObjectName(QStringLiteral("textLeftPathEdit"));
    rightEdit->lineEdit()->setObjectName(QStringLiteral("textRightPathEdit"));
    textsessioncodec::loadPathHistory(leftEdit, QStringLiteral("text/leftPathHistory"));
    textsessioncodec::loadPathHistory(rightEdit, QStringLiteral("text/rightPathHistory"));
    textsessioncodec::setPathText(leftEdit, leftPath);
    textsessioncodec::setPathText(rightEdit, rightPath);
    for (QPushButton* b : {leftBtn, rightBtn}) {
        b->setText(QString());
        b->setIcon(apptheme::icon(apptheme::IconId::Open));
        b->setFlat(true);
        b->setMinimumSize(24, 22);
    }
    leftBtn->setToolTip(text("选择左侧文件"));
    rightBtn->setToolTip(text("选择右侧文件"));
}

void configureOptionControls(const OptionControls& o)
{
    o.ignoreWhitespace->setObjectName(QStringLiteral("textIgnoreWhitespace"));
    o.ignoreLeadWs->setObjectName(QStringLiteral("textIgnoreLeadWs"));
    o.ignoreInnerWs->setObjectName(QStringLiteral("textIgnoreInnerWs"));
    o.ignoreTrailWs->setObjectName(QStringLiteral("textIgnoreTrailWs"));
    o.ignoreTrailWs->setChecked(true);
    o.ignoreCase->setObjectName(QStringLiteral("textIgnoreCase"));
    o.compareEol->setObjectName(QStringLiteral("textCompareEol"));
    o.ignoreComments->setObjectName(QStringLiteral("textIgnoreComments"));
    o.ignoreComments->setChecked(true);
    o.orphansImportant->setObjectName(QStringLiteral("textOrphansImportant"));
    o.orphansImportant->setChecked(true);
    o.ignoreRegex->setObjectName(QStringLiteral("textIgnoreRegex"));
    o.ignoreRegex->setPlaceholderText(text("不重要文本正则（多条用 ; 分隔，如 \\d{4}-\\d{2}-\\d{2}）"));
    o.ignoreRegex->setMinimumWidth(200);
    o.replacementRules->setObjectName(QStringLiteral("textReplacementRules"));
    o.replacementRules->setPlaceholderText(text("等价替换规则（如 foo=>bar; ^v1_=>v2_）"));
    o.replacementRules->setMinimumWidth(180);
    o.detectMoved->setObjectName(QStringLiteral("textDetectMovedBlocks"));
    o.detectMoved->setChecked(true);
    o.structuredFormat->setObjectName(QStringLiteral("textStructuredFormatCombo"));
    for (const auto fmt : {textcompare::StructuredFormat::None, textcompare::StructuredFormat::Auto,
                           textcompare::StructuredFormat::Json, textcompare::StructuredFormat::Yaml,
                           textcompare::StructuredFormat::Toml, textcompare::StructuredFormat::Xml,
                           textcompare::StructuredFormat::Ini}) {
        o.structuredFormat->addItem(textcompare::structuredFormatLabel(fmt), static_cast<int>(fmt));
    }
    o.alignMode->setObjectName(QStringLiteral("textAlignMode"));
    for (const auto m : {textcompare::AlignMode::Standard, textcompare::AlignMode::Myers,
                         textcompare::AlignMode::Patience, textcompare::AlignMode::Unaligned,
                         textcompare::AlignMode::Unsorted}) {
        o.alignMode->addItem(textcompare::alignModeLabel(m), static_cast<int>(m));
    }
    o.skew->setObjectName(QStringLiteral("textSkewTolerance"));
    o.skew->setRange(1, 100000);
    o.skew->setValue(2000);
    o.skew->setSuffix(text(" 行"));
    o.closeness->setObjectName(QStringLiteral("textUseCloseness"));
    o.closeness->setChecked(true);
    o.neverAlign->setObjectName(QStringLiteral("textNeverAlignDiffs"));
    o.maxDifferences->setObjectName(QStringLiteral("textMaxDifferences"));
    o.maxDifferences->setRange(1, 1000000);
    o.maxDifferences->setValue(10000);
    o.stopAtMax->setObjectName(QStringLiteral("textStopAtMaxDifferences"));
}

void configureToolbarButtons(const ToolbarButtons& b, bool embeddedMode)
{
    b.advanced->setObjectName(QStringLiteral("textAdvancedToggle"));
    b.advanced->setProperty("sectionToggle", true);
    b.advanced->setCheckable(true);
    b.structuredTree->setObjectName(QStringLiteral("textStructuredTreeToggle"));
    b.structuredTree->setText(text("树形"));
    b.structuredTree->setCheckable(true);
    b.structuredTree->setProperty("sectionToggle", true);
    if (b.minimap) {
        b.minimap->setObjectName(QStringLiteral("textMinimapToggle"));
        b.minimap->setText(text("缩略图"));
        b.minimap->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
        b.minimap->setCheckable(true);
        b.minimap->setProperty("sectionToggle", true);
        b.minimap->setToolTip(text("一键显示或隐藏左右双栏代码缩略图"));
    }
    b.home->setObjectName(QStringLiteral("textToolbarHome"));
    b.sessions->setObjectName(QStringLiteral("textToolbarSessions"));
    b.start->setObjectName(QStringLiteral("textStartButton"));
    b.cancel->setObjectName(QStringLiteral("textCancelButton"));
    b.cancel->setProperty("dangerAction", true);
    b.exportBtn->setObjectName(QStringLiteral("textExportButton"));
    b.edit->setObjectName(QStringLiteral("textEditButton"));
    b.prevDiff->setObjectName(QStringLiteral("textPreviousDifference"));
    b.nextDiff->setObjectName(QStringLiteral("textNextDifference"));
    b.diffList->setObjectName(QStringLiteral("textDifferenceListToggle"));
    b.diffList->setCheckable(true);
    for (QAbstractButton* btn : {static_cast<QAbstractButton*>(b.prevDiff),
                                 static_cast<QAbstractButton*>(b.nextDiff),
                                 static_cast<QAbstractButton*>(b.diffList)}) {
        btn->setProperty("compactAction", true);
    }
    b.allFilter->setObjectName(QStringLiteral("textFilterAll"));
    b.diffFilter->setObjectName(QStringLiteral("textFilterDifferences"));
    b.sameFilter->setObjectName(QStringLiteral("textFilterSame"));
    b.contextFilter->setObjectName(QStringLiteral("textFilterContext"));
    b.minorFilter->setObjectName(QStringLiteral("textFilterMinor"));
    for (QToolButton* p : {b.allFilter, b.diffFilter, b.sameFilter, b.contextFilter, b.minorFilter}) {
        p->setProperty("filterPill", true);
    }
    b.copy->setObjectName(QStringLiteral("textToolbarCopy"));
    b.swap->setObjectName(QStringLiteral("textToolbarSwap"));
    b.home->setText(text("主页")); b.home->setIcon(apptheme::icon(apptheme::IconId::Home));
    b.sessions->setText(text("会话")); b.sessions->setIcon(apptheme::icon(apptheme::IconId::Sessions));
    b.allFilter->setText(text("全部")); b.allFilter->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    b.diffFilter->setText(text("差异")); b.diffFilter->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    b.sameFilter->setText(text("相同")); b.sameFilter->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    b.contextFilter->setText(text("上下文")); b.contextFilter->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
    b.minorFilter->setText(text("次要")); b.minorFilter->setIcon(apptheme::icon(apptheme::IconId::FilterMinor));
    b.minorFilter->setCheckable(true);
    b.minorFilter->setToolTip(text("忽略不重要差异：开启后隐藏空白/大小写/注释/正则等次要差异；关闭后以蓝色高亮展示次要差异"));
    b.advanced->setText(text("规则")); b.advanced->setIcon(apptheme::icon(apptheme::IconId::Rules));
    b.structuredTree->setIcon(apptheme::icon(apptheme::IconId::Structure));
    b.copy->setText(text("复制")); b.copy->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    b.prevDiff->setText(text("上一处")); b.prevDiff->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    b.nextDiff->setText(text("下一处")); b.nextDiff->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    b.swap->setText(text("交换")); b.swap->setIcon(apptheme::icon(apptheme::IconId::Swap));
    b.start->setText(text("重新比较")); b.start->setIcon(apptheme::icon(apptheme::IconId::Reload));
    for (QToolButton* tb : {b.home, b.sessions, b.minorFilter, b.advanced, b.structuredTree,
                            b.minimap, b.copy, b.prevDiff, b.nextDiff, b.swap, b.start}) {
        if (!tb) continue;
        tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->setIconSize(QSize(14, 14));
        tb->setFixedHeight(26);
        tb->setMinimumWidth(44);
        tb->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    }
    auto* filterGroup = new QButtonGroup(b.allFilter);
    filterGroup->setExclusive(true);
    for (QToolButton* fb : {b.allFilter, b.diffFilter, b.sameFilter, b.contextFilter}) {
        fb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        fb->setIconSize(QSize(14, 14));
        fb->setFixedHeight(embeddedMode ? 22 : 24);
        fb->setCheckable(true);
        fb->setAutoRaise(true);
        filterGroup->addButton(fb);
    }
    b.allFilter->setChecked(true);
}

void configureOverviewWidget(DiffOverviewWidget* overview, bool embeddedMode)
{
    overview->setObjectName(QStringLiteral("textDifferenceOverview"));
    overview->setFixedWidth(16);
    if (!embeddedMode) {
        const apptheme::Tokens tk = apptheme::tokens(false);
        QPalette ovPal = overview->palette();
        ovPal.setColor(QPalette::Base, tk.canvas);
        ovPal.setColor(QPalette::AlternateBase, tk.elevated);
        ovPal.setColor(QPalette::Mid, tk.borderStrong);
        ovPal.setColor(QPalette::Highlight, tk.surface);
        overview->setPalette(ovPal);
    }
    overview->showMarker(true);
    overview->setAccessibleName(text("文本差异概览"));
    overview->setToolTip(text("差异概览：点击差异跳转；白色视口框表示当前可见范围，蓝色小三角表示当前行"));
}

void configureResultTable(QTableView* table)
{
    table->setObjectName(QStringLiteral("textResults"));
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    const int colWidths[5] = {76, 84, 84, 84, 84};
    for (int col = 0; col < 5; ++col) {
        table->horizontalHeader()->setSectionResizeMode(col, QHeaderView::Interactive);
        table->setColumnWidth(col, colWidths[col]);
    }
    table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
}

void configureTextEditors(TextPreviewEdit* left, TextPreviewEdit* right, const QFont& fixedFont)
{
    left->setObjectName(QStringLiteral("textLeftPreview"));
    right->setObjectName(QStringLiteral("textRightPreview"));
    left->setCopyName(text("将当前差异段复制到右侧"));
    right->setCopyName(text("将当前差异段复制到左侧"));
    for (TextPreviewEdit* p : {left, right}) {
        p->setReadOnly(true);
        p->setLineWrapMode(QPlainTextEdit::NoWrap);
        p->setFrameShape(QFrame::NoFrame);
        p->setProperty("flushViewport", true);
        p->setFont(fixedFont);
    }
    left->setPlaceholderText(text("选择一处差异后显示左侧内容"));
    right->setPlaceholderText(text("选择一处差异后显示右侧内容"));
    left->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

QWidget* buildPathBar(QWidget* owner, QComboBox* leftEdit, QComboBox* rightEdit,
                      QPushButton* leftBtn, QPushButton* rightBtn,
                      QToolButton* leftSave, QToolButton* rightSave,
                      QLabel** leftBadgeOut, QLabel** rightBadgeOut, bool embeddedMode)
{
    auto* paths = new QGridLayout;
    auto* leftLabel = new QLabel(text("A"), owner);
    leftLabel->setObjectName(QStringLiteral("textLeftPathSideBadge"));
    auto* rightLabel = new QLabel(text("B"), owner);
    rightLabel->setObjectName(QStringLiteral("textRightPathSideBadge"));
    for (QLabel* l : {leftLabel, rightLabel}) {
        l->setAlignment(Qt::AlignCenter);
        l->setFixedWidth(24);
    }
    workflowux::configurePathField(leftLabel, leftEdit, leftBtn, text("左侧文本路径"));
    workflowux::configurePathField(rightLabel, rightEdit, rightBtn, text("右侧文本路径"));
    Q_UNUSED(embeddedMode);
    leftEdit->setProperty("compactPathCombo", true);
    rightEdit->setProperty("compactPathCombo", true);
    leftSave->setObjectName(QStringLiteral("textLeftPathSavePlaceholder"));
    rightSave->setObjectName(QStringLiteral("textRightPathSavePlaceholder"));
    for (QToolButton* b : {leftSave, rightSave}) {
        b->setMinimumSize(20, 22);
        b->setAutoRaise(true);
        b->setEnabled(false);
        b->setIcon(apptheme::icon(apptheme::IconId::Save));
        b->setToolTip(text("进入主窗格编辑后，可保存这一侧的未保存内容。"));
        b->setAccessibleDescription(b->toolTip());
    }
    leftSave->setAccessibleName(text("保存左侧文本"));
    rightSave->setAccessibleName(text("保存右侧文本"));
    paths->addWidget(leftLabel, 0, 0); paths->addWidget(leftEdit, 0, 1); paths->addWidget(leftBtn, 0, 2); paths->addWidget(leftSave, 0, 3);
    paths->addWidget(rightLabel, 0, 4); paths->addWidget(rightEdit, 0, 5); paths->addWidget(rightBtn, 0, 6); paths->addWidget(rightSave, 0, 7);
    QWidget::setTabOrder(leftEdit, leftBtn);
    QWidget::setTabOrder(leftBtn, rightEdit);
    QWidget::setTabOrder(rightEdit, rightBtn);
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(4);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(5, 1);
    auto* pathContent = new QWidget(owner);
    pathContent->setObjectName(QStringLiteral("textPathContent"));
    pathContent->setLayout(paths);
    if (leftBadgeOut) *leftBadgeOut = leftLabel;
    if (rightBadgeOut) *rightBadgeOut = rightLabel;
    return pathContent;
}

QWidget* buildAdvancedPanel(QWidget* owner, QWidget* advancedWidget, const OptionControls& o,
                            QPushButton** exportNormalizedOut, QPushButton** rulePresetsOut,
                            SessionRulesDialog** rulesDialogOut)
{
    advancedWidget->setObjectName(QStringLiteral("textAdvancedOptions"));
    auto* row = new QWidget(owner);
    row->setObjectName(QStringLiteral("sessionAdvancedRow"));
    row->hide();

    auto* expNorm = new QPushButton(text("导出规范化文件"), owner);
    expNorm->setObjectName(QStringLiteral("textExportNormalizedButton"));
    expNorm->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    expNorm->setEnabled(false);

    auto* presets = new QPushButton(text("预设..."), owner);
    presets->setObjectName(QStringLiteral("textRulePresetsButton"));
    presets->setProperty("compactAction", true);

    auto* dlg = new SessionRulesDialog(text("文本比较规则"), owner);
    dlg->setObjectName(QStringLiteral("textRulesDialog"));

    const auto makeRow = [](const QList<QWidget*>& ws) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        for (QWidget* item : ws) {
            if (item) l->addWidget(item);
        }
        l->addStretch(1);
        return w;
    };

    // Tab 1: General & Whitespace (hosts textAdvancedOptions so findChild + visibility stay compatible)
    auto* tab1Lay = new QVBoxLayout(advancedWidget);
    tab1Lay->setContentsMargins(0, 0, 0, 0);
    tab1Lay->setSpacing(10);
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(text("空白与大小写"), {
        makeRow({o.ignoreWhitespace, o.ignoreCase, o.compareEol}),
        makeRow({o.ignoreLeadWs, o.ignoreInnerWs, o.ignoreTrailWs})
    }, advancedWidget));
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(text("上限与性能"), {
        makeRow({new QLabel(text("最多保留差异")), o.maxDifferences, o.stopAtMax})
    }, advancedWidget));
    dlg->addTab(text("常规与空白"), advancedWidget);

    // Tab 2: Alignment & Structured Preprocessing
    auto* tab2 = new QWidget(dlg);
    auto* tab2Lay = new QVBoxLayout(tab2);
    tab2Lay->setContentsMargins(0, 0, 0, 0);
    tab2Lay->setSpacing(10);
    tab2Lay->addWidget(SessionRulesDialog::createGroupCard(text("行对齐与移动检测"), {
        makeRow({new QLabel(text("对齐算法")), o.alignMode, new QLabel(text("歪斜容差")), o.skew}),
        makeRow({o.closeness, o.neverAlign, o.detectMoved})
    }, tab2));
    tab2Lay->addWidget(SessionRulesDialog::createGroupCard(text("结构化预处理"), {
        makeRow({new QLabel(text("格式")), o.structuredFormat, expNorm})
    }, tab2));
    dlg->addTab(text("对齐与结构"), tab2);

    // Tab 3: Importance & Regex/Replacements
    auto* tab3 = new QWidget(dlg);
    auto* tab3Lay = new QVBoxLayout(tab3);
    tab3Lay->setContentsMargins(0, 0, 0, 0);
    tab3Lay->setSpacing(10);
    tab3Lay->addWidget(SessionRulesDialog::createGroupCard(text("语法重要度"), {
        makeRow({o.ignoreComments, o.orphansImportant})
    }, tab3));
    auto* rxRow = new QWidget;
    auto* rxLay = new QHBoxLayout(rxRow);
    rxLay->setContentsMargins(0, 0, 0, 0);
    rxLay->setSpacing(8);
    rxLay->addWidget(new QLabel(text("忽略正则")));
    rxLay->addWidget(o.ignoreRegex, 1);
    rxLay->addWidget(presets);
    auto* repRow = new QWidget;
    auto* repLay = new QHBoxLayout(repRow);
    repLay->setContentsMargins(0, 0, 0, 0);
    repLay->setSpacing(8);
    repLay->addWidget(new QLabel(text("文本替换")));
    repLay->addWidget(o.replacementRules, 1);
    tab3Lay->addWidget(SessionRulesDialog::createGroupCard(text("规则与替换"), {rxRow, repRow}, tab3));
    dlg->addTab(text("重要度与替换"), tab3);

    if (exportNormalizedOut) *exportNormalizedOut = expNorm;
    if (rulePresetsOut) *rulePresetsOut = presets;
    if (rulesDialogOut) *rulesDialogOut = dlg;
    return row;
}

QWidget* buildRulerWidget(QWidget* owner, const QString& name, const QString& posName,
                          const QString& fmtName, const QFont& fixedFont,
                          QLabel** posOut, QLabel** fmtOut)
{
    auto* ruler = new QWidget(owner);
    ruler->setObjectName(name);
    ruler->setMinimumHeight(22);
    auto* pos = new QLabel(text("-:-"), ruler);
    pos->setObjectName(posName);
    pos->setFont(fixedFont);
    pos->setMinimumWidth(44);
    pos->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    auto* fmt = new RulerFormatLabel(text("默认文本"), ruler);
    fmt->setObjectName(fmtName);
    fmt->setProperty("bfcElidedLabel", true);
    fmt->setFont(fixedFont);
    fmt->setAlignment(Qt::AlignCenter);
    fmt->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    fmt->setMinimumWidth(0);
    auto* lay = new QHBoxLayout(ruler);
    lay->setContentsMargins(4, 0, 4, 0);
    lay->setSpacing(0);
    lay->addWidget(pos);
    lay->addWidget(fmt, 1);
    lay->addSpacing(44);
    if (posOut) *posOut = pos;
    if (fmtOut) *fmtOut = fmt;
    return ruler;
}

QFrame* buildPaneFrame(QWidget* owner, const QString& frameName, TextPreviewEdit* prev,
                       QWidget* ruler, QLabel*, QLabel*, bool rightSide, QWidget* minimap)
{
    auto* grp = new QFrame(owner);
    grp->setObjectName(frameName);
    grp->setFrameShape(QFrame::NoFrame);
    grp->setMinimumWidth(120);
    grp->setProperty("textDropRight", rightSide);
    auto* paneTitle = new QLabel(rightSide ? text("右侧内容 B") : text("左侧内容 A"), grp);
    paneTitle->setObjectName(rightSide ? QStringLiteral("textRightPaneTitle") : QStringLiteral("textLeftPaneTitle"));
    paneTitle->hide();
    auto* lay = new QVBoxLayout(grp);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    if (minimap) {
        auto* editorRow = new QHBoxLayout;
        editorRow->setContentsMargins(0, 0, 0, 0);
        editorRow->setSpacing(0);
        editorRow->addWidget(prev, 1);
        editorRow->addWidget(minimap, 0);
        lay->addLayout(editorRow, 1);
    } else {
        lay->addWidget(prev);
    }
    lay->addWidget(ruler);
    return grp;
}

QFrame* buildDetailArea(QWidget* owner, QLabel* diffPos, QLabel* diffDetail,
                        QLabel* leftDetail, QLabel* rightDetail, TextVisualWidgets* vw)
{
    auto* area = new QFrame(owner);
    area->setObjectName(QStringLiteral("textDetailArea"));
    area->setFrameShape(QFrame::NoFrame);
    area->setFixedHeight(108);
    auto* dLay = new QVBoxLayout(area);
    dLay->setContentsMargins(0, 2, 0, 2);
    dLay->setSpacing(1);
    auto* dhLay = new QHBoxLayout;
    dhLay->setSpacing(8);
    dhLay->addWidget(diffPos);
    dhLay->addWidget(diffDetail, 1);
    const auto mkDtb = [area](const QString& name, const QString& label, apptheme::IconId iconId = apptheme::IconId::File, bool withIcon = false) {
        auto* b = new QToolButton(area);
        b->setObjectName(name); b->setText(label);
        if (withIcon) { b->setIcon(apptheme::icon(iconId)); b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); b->setIconSize(QSize(12, 12)); }
        b->setAutoRaise(true); b->setEnabled(false); b->hide();
        return b;
    };
    vw->prevInlineDiffButton = mkDtb(QStringLiteral("textPrevInlineDiffButton"), text("上一行内"), apptheme::IconId::PrevDiff, true);
    vw->inlineDiffPosLabel = new QLabel(text("行内 0 / 0"), area);
    vw->inlineDiffPosLabel->setObjectName(QStringLiteral("textInlineDiffPosLabel"));
    vw->inlineDiffPosLabel->hide();
    vw->nextInlineDiffButton = mkDtb(QStringLiteral("textNextInlineDiffButton"), text("下一行内"), apptheme::IconId::NextDiff, true);
    vw->copyInlineLeftToRightButton = mkDtb(QStringLiteral("textCopyInlineLeftToRightButton"), text("词 A→B"));
    vw->copyInlineRightToLeftButton = mkDtb(QStringLiteral("textCopyInlineRightToLeftButton"), text("词 B→A"));
    vw->editDetailLeftButton = mkDtb(QStringLiteral("textEditDetailLeftButton"), text("改左行"));
    vw->editDetailRightButton = mkDtb(QStringLiteral("textEditDetailRightButton"), text("改右行"));
    for (QWidget* w : {static_cast<QWidget*>(vw->prevInlineDiffButton),
                       static_cast<QWidget*>(vw->inlineDiffPosLabel),
                       static_cast<QWidget*>(vw->nextInlineDiffButton),
                       static_cast<QWidget*>(vw->copyInlineLeftToRightButton),
                       static_cast<QWidget*>(vw->copyInlineRightToLeftButton),
                       static_cast<QWidget*>(vw->editDetailLeftButton),
                       static_cast<QWidget*>(vw->editDetailRightButton)}) {
        dhLay->addWidget(w);
    }
    const QFont fixedFont = apptheme::monoFont();
    for (QLabel* l : {leftDetail, rightDetail}) {
        l->setFont(fixedFont);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        l->setMinimumHeight(22);
        l->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
        l->setProperty("textLineDetail", true);
    }
    dLay->addLayout(dhLay);
    dLay->addWidget(leftDetail);
    dLay->addWidget(rightDetail);
    vw->detailAlignView = new QPlainTextEdit(area);
    vw->detailAlignView->setObjectName(QStringLiteral("textDetailAlignView"));
    vw->detailAlignView->setReadOnly(true);
    vw->detailAlignView->setLineWrapMode(QPlainTextEdit::NoWrap);
    vw->detailAlignView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    vw->detailAlignView->setFont(apptheme::monoFont(9));
    vw->detailAlignView->setFixedHeight(56);
    vw->detailAlignView->setFrameShape(QFrame::NoFrame);
    dLay->addWidget(vw->detailAlignView);
    vw->detailArea = area;
    return area;
}

QAction* addButtonAction(QMenu* menu, const QString& title, QAbstractButton* btn)
{
    QAction* act = menu->addAction(title);
    act->setCheckable(btn->isCheckable());
    QObject::connect(act, &QAction::triggered, btn, [btn]() { btn->click(); });
    QObject::connect(menu, &QMenu::aboutToShow, act, [act, btn]() {
        act->setEnabled(btn->isEnabled());
        if (btn->isCheckable()) act->setChecked(btn->isChecked());
    });
    return act;
}

void installShellActionTags(const ToolbarButtons& b, QAction* recompareAct, QAction* swapAct,
                            QAction* prevAct, QAction* nextAct, QAction* const filterActs[4])
{
    workflowux::setShellAction(b.home, workflowux::ShellHome);
    workflowux::setShellAction(b.sessions, workflowux::ShellSessions);
    workflowux::setShellAction(b.start, workflowux::ShellReload);
    workflowux::setShellAction(b.allFilter, workflowux::ShellAll);
    workflowux::setShellAction(b.diffFilter, workflowux::ShellDifferences);
    workflowux::setShellAction(b.sameFilter, workflowux::ShellSame);
    workflowux::setShellAction(b.prevDiff, workflowux::ShellPreviousDifference);
    workflowux::setShellAction(b.nextDiff, workflowux::ShellNextDifference);
    workflowux::setShellAction(b.swap, workflowux::ShellSwap);
    workflowux::setShellAction(recompareAct, workflowux::ShellReload);
    workflowux::setShellAction(swapAct, workflowux::ShellSwap);
    workflowux::setShellAction(prevAct, workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextAct, workflowux::ShellNextDifference);
    workflowux::setShellAction(filterActs[0], workflowux::ShellAll);
    workflowux::setShellAction(filterActs[1], workflowux::ShellDifferences);
    workflowux::setShellAction(filterActs[2], workflowux::ShellSame);
}

void configureStatusLabels(QProgressBar* progressBar, QLabel* statusIcon, QLabel* status,
                           QLabel* compState, QLabel* editMode, QLabel* encoding,
                           QLabel* loadTime, QLabel* diffPos, QLabel* diffDetail,
                           QLabel* leftMeta, QLabel* rightMeta,
                           QLabel* leftLineDetail, QLabel* rightLineDetail,
                           const QString& leftPath, const QString& rightPath)
{
    progressBar->setObjectName(QStringLiteral("textProgress"));
    progressBar->setRange(0, 1000); progressBar->setValue(0); progressBar->hide();
    statusIcon->setObjectName(QStringLiteral("textStatusIcon"));
    statusIcon->setFixedSize(18, 18); statusIcon->setAlignment(Qt::AlignCenter);
    statusIcon->hide();
    status->setObjectName(QStringLiteral("textStatus")); status->setProperty("statusRole", true);
    compState->setObjectName(QStringLiteral("textComparisonState"));
    editMode->setObjectName(QStringLiteral("textEditMode"));
    loadTime->setObjectName(QStringLiteral("textLoadTime"));
    for (QLabel* l : {compState, editMode, loadTime, encoding}) l->setProperty("textStatusSegment", true);
    encoding->setObjectName(QStringLiteral("textEncodingCapsule"));
    encoding->setText(textsessioncodec::encodingCapsuleText(leftPath, rightPath));
    diffPos->setObjectName(QStringLiteral("textDifferencePosition")); diffPos->hide();
    diffDetail->setObjectName(QStringLiteral("textDifferenceDetail")); diffDetail->hide();
    diffDetail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    leftMeta->setObjectName(QStringLiteral("textLeftMetadata"));
    rightMeta->setObjectName(QStringLiteral("textRightMetadata"));
    leftMeta->setProperty("role", QStringLiteral("mutedHint"));
    rightMeta->setProperty("role", QStringLiteral("mutedHint"));
    leftLineDetail->setObjectName(QStringLiteral("textLeftLineDetail"));
    rightLineDetail->setObjectName(QStringLiteral("textRightLineDetail"));
}

void configureCoreActions(QWidget* owner, QAction* copyToR, QAction* copyToL,
                          QAction* prevDiff, QAction* nextDiff,
                          QAction* hexDetails, QAction* alignDetails,
                          QAction* clearBookmarks, QAction* alignWith,
                          QAction* isolateLines, QAction* undoAlign,
                          QAction* redoAlign, QAction* clearAligns)
{
    copyToR->setObjectName(QStringLiteral("textCopySectionToRightAction")); copyToR->setText(text("复制当前段到右侧"));
    copyToL->setObjectName(QStringLiteral("textCopySectionToLeftAction")); copyToL->setText(text("复制当前段到左侧"));
    prevDiff->setObjectName(QStringLiteral("textPreviousDifferenceAction")); prevDiff->setText(text("上一处差异"));
    nextDiff->setObjectName(QStringLiteral("textNextDifferenceAction")); nextDiff->setText(text("下一处差异"));
    prevDiff->setEnabled(false); nextDiff->setEnabled(false);
    hexDetails->setObjectName(QStringLiteral("textHexDetailsAction")); hexDetails->setText(text("十六进制详情")); hexDetails->setCheckable(true);
    alignDetails->setObjectName(QStringLiteral("textAlignmentDetailsAction")); alignDetails->setText(text("字符对齐详情")); alignDetails->setCheckable(true);
    clearBookmarks->setObjectName(QStringLiteral("textClearBookmarksAction")); clearBookmarks->setEnabled(false);
    alignWith->setObjectName(QStringLiteral("textAlignWithAction"));
    isolateLines->setObjectName(QStringLiteral("textIsolateLinesAction"));
    undoAlign->setObjectName(QStringLiteral("textUndoManualAlignmentAction"));
    redoAlign->setObjectName(QStringLiteral("textRedoManualAlignmentAction"));
    clearAligns->setObjectName(QStringLiteral("textClearManualAlignmentsAction"));
    for (QAction* a : {alignWith, isolateLines, undoAlign, redoAlign, clearAligns}) a->setEnabled(false);
    auto* grp = new QActionGroup(owner);
    grp->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    grp->addAction(hexDetails); grp->addAction(alignDetails);
}

ResponsiveCommandBar* buildCommandBar(QWidget* owner, const ToolbarButtons& b,
                                      QToolButton** fileInfoBtnOut, bool embeddedMode)
{
    auto* controls = new ResponsiveCommandBar(QStringLiteral("textCommandBar"), owner);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveWideWidth", 900);
    controls->setProperty("responsiveCompactWidth", 800);
    if (!embeddedMode) {
        controls->addButton(b.home, ResponsiveCommandBar::Secondary);
        controls->addButton(b.sessions, ResponsiveCommandBar::Secondary);
        controls->addSeparator(ResponsiveCommandBar::Secondary);
    } else { b.home->hide(); b.sessions->hide(); }
    auto* filterSeg = new SegmentedGroup(owner);
    filterSeg->setObjectName(QStringLiteral("textFilterSegment"));
    filterSeg->setButtons({b.allFilter, b.diffFilter, b.sameFilter, b.contextFilter});
    controls->addWidget(filterSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(b.minorFilter, ResponsiveCommandBar::Secondary);
    controls->addButton(b.advanced, ResponsiveCommandBar::Secondary);
    controls->addButton(b.structuredTree, ResponsiveCommandBar::WideOnly);
    if (b.minimap) {
        controls->addButton(b.minimap, ResponsiveCommandBar::WideOnly);
    }
    auto* infoBtn = new QToolButton(owner);
    infoBtn->setObjectName(QStringLiteral("textFileInfoToggle"));
    infoBtn->setText(text("信息"));
    infoBtn->setIcon(apptheme::icon(apptheme::IconId::Info));
    infoBtn->setIconSize(QSize(14, 14));
    infoBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    infoBtn->setCheckable(true); infoBtn->setChecked(!embeddedMode);
    infoBtn->setProperty("compactAction", true);
    controls->addButton(infoBtn, ResponsiveCommandBar::WideOnly);
    controls->addSeparator(ResponsiveCommandBar::WideOnly);
    controls->addButton(b.copy, ResponsiveCommandBar::Secondary);
    controls->addButton(b.prevDiff, ResponsiveCommandBar::Essential);
    controls->addButton(b.nextDiff, ResponsiveCommandBar::Essential);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(b.swap, ResponsiveCommandBar::Secondary);
    controls->addButton(b.start, ResponsiveCommandBar::Essential);
    controls->addStretch(1);
    for (QPushButton* pb : {b.cancel, b.exportBtn, b.edit, b.diffList}) {
        pb->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        pb->hide();
    }
    if (fileInfoBtnOut) *fileInfoBtnOut = infoBtn;
    return controls;
}

void applyRunningWidgetStates(bool running, const OptionControls& o, const ToolbarButtons& b,
                              QComboBox* leftEdit, QComboBox* rightEdit,
                              QPushButton* leftBtn, QPushButton* rightBtn,
                              bool canPrintNow, bool comparisonAvailable,
                              bool hasDiffs, bool allowNav, bool previewLoaded,
                              QAction* swapAct, QAction* recompareAct, QAction* cancelAct,
                              QAction* const filterActs[4],
                              QAction* prevSec, QAction* nextSec,
                              QAction* prevDiff, QAction* nextDiff,
                              QAction* printAct, QAction* pdfAct,
                              QAction* pasteL, QAction* pasteR, QAction* clipAct,
                              QAction* expPatch, QAction* appPatch, QAction* rulePresetsAct,
                              QPushButton* rulePresetsBtn, QToolButton* encodingBtn,
                              DiffOverviewWidget* overview, QProgressBar* progress)
{
    const auto mode = static_cast<textcompare::AlignMode>(o.alignMode->currentData().toInt());
    for (QWidget* w : {static_cast<QWidget*>(leftEdit), static_cast<QWidget*>(rightEdit),
                       static_cast<QWidget*>(leftBtn), static_cast<QWidget*>(rightBtn),
                       static_cast<QWidget*>(o.ignoreWhitespace), static_cast<QWidget*>(o.ignoreLeadWs),
                       static_cast<QWidget*>(o.ignoreInnerWs), static_cast<QWidget*>(o.ignoreTrailWs),
                       static_cast<QWidget*>(o.ignoreCase), static_cast<QWidget*>(o.compareEol),
                       static_cast<QWidget*>(o.ignoreComments), static_cast<QWidget*>(o.orphansImportant),
                       static_cast<QWidget*>(o.ignoreRegex), static_cast<QWidget*>(o.replacementRules),
                       static_cast<QWidget*>(o.structuredFormat),
                       static_cast<QWidget*>(b.minorFilter), static_cast<QWidget*>(o.alignMode),
                       static_cast<QWidget*>(o.neverAlign), static_cast<QWidget*>(o.maxDifferences),
                       static_cast<QWidget*>(o.stopAtMax), static_cast<QWidget*>(b.advanced),
                       static_cast<QWidget*>(b.edit)}) w->setEnabled(!running);
    o.skew->setEnabled(!running && mode != textcompare::AlignMode::Unaligned
                       && mode != textcompare::AlignMode::Unsorted);
    o.closeness->setEnabled(!running && mode == textcompare::AlignMode::Standard);
    o.detectMoved->setEnabled(!running && mode != textcompare::AlignMode::Unsorted);
    swapAct->setEnabled(!running); recompareAct->setEnabled(!running); cancelAct->setEnabled(running);
    for (QAction* a : {pasteL, pasteR, clipAct, expPatch, appPatch, rulePresetsAct}) if (a) a->setEnabled(!running);
    b.exportBtn->setEnabled(!running && comparisonAvailable);
    if (printAct) printAct->setEnabled(canPrintNow);
    if (pdfAct) pdfAct->setEnabled(canPrintNow);
    prevSec->setEnabled(allowNav); nextSec->setEnabled(allowNav);
    prevDiff->setEnabled(allowNav); nextDiff->setEnabled(allowNav);
    b.diffList->setEnabled(!running && comparisonAvailable && hasDiffs);
    for (int i = 0; i < 4; ++i) filterActs[i]->setEnabled(!running && comparisonAvailable);
    overview->setEnabled(!running && comparisonAvailable && (hasDiffs || !previewLoaded));
    progress->setVisible(running);
    if (rulePresetsBtn) rulePresetsBtn->setEnabled(!running);
    if (encodingBtn) encodingBtn->setEnabled(!running);
}

QWidget* buildMetadataPanel(QWidget* parent, QLabel* leftMeta, QLabel* rightMeta,
                            const QString& leftPath, const QString& rightPath,
                            MetaBarChips* chipsOut,
                            const std::function<void(bool, int)>& onSelectLanguage,
                            const std::function<void(int, const QString&)>& onSelectEncoding,
                            const std::function<void(bool)>& onToggleEolCompare)
{
    auto* panel = new QWidget(parent);
    panel->setObjectName(QStringLiteral("textFileInfoPanel"));
    panel->setMinimumHeight(20);
    auto* lay = new QHBoxLayout(panel);
    lay->setContentsMargins(8, 1, 8, 1);
    lay->setSpacing(12);
    leftMeta->setText(textsessioncodec::fileMetadataText(leftPath));
    rightMeta->setText(textsessioncodec::fileMetadataText(rightPath));

    const auto makeSide = [&](bool rightSide, QLabel* metaLbl,
                              QToolButton*& langBtn, QToolButton*& encBtn, QToolButton*& eolBtn) {
        auto* side = new QWidget(panel);
        auto* sl = new QHBoxLayout(side);
        sl->setContentsMargins(0, 0, 0, 0);
        sl->setSpacing(4);
        sl->addWidget(metaLbl, 1);

        const auto makeChip = [&](const QString& obj, const QString& txt, const QString& tip, bool popup) {
            auto* b = new QToolButton(side);
            b->setObjectName(obj);
            b->setText(txt);
            b->setToolTip(tip);
            b->setAutoRaise(true);
            b->setProperty("metaChip", true);
            if (popup) b->setPopupMode(QToolButton::InstantPopup);
            return b;
        };
        const QString pfx = rightSide ? QStringLiteral("textRight") : QStringLiteral("textLeft");
        langBtn = makeChip(pfx + QStringLiteral("LangChip"), text("纯文本"), text("点击切换语法高亮语言"), true);
        encBtn = makeChip(pfx + QStringLiteral("EncChip"), QStringLiteral("UTF-8"), text("点击切换当前侧解码编码"), true);
        eolBtn = makeChip(pfx + QStringLiteral("EolChip"), QStringLiteral("LF"), text("点击切换是否比较换行符差异"), false);

        auto* langMenu = new QMenu(langBtn);
        struct LangItem { const char* label; int code; };
        static const LangItem kLangs[] = {
            {"自动检测", -1},
            {"纯文本", static_cast<int>(textlexer::Language::Plain)},
            {"C / C++", static_cast<int>(textlexer::Language::Cpp)},
            {"Python", static_cast<int>(textlexer::Language::Python)},
            {"JavaScript / TS", static_cast<int>(textlexer::Language::Js)},
            {"JSON", static_cast<int>(textlexer::Language::Json)},
            {"YAML", static_cast<int>(textlexer::Language::Yaml)},
            {"TOML", static_cast<int>(textlexer::Language::Toml)},
            {"XML / HTML", static_cast<int>(textlexer::Language::Xml)},
            {"Markdown", static_cast<int>(textlexer::Language::Markdown)},
            {"SQL", static_cast<int>(textlexer::Language::Sql)},
            {"Shell", static_cast<int>(textlexer::Language::Shell)},
            {"PowerShell", static_cast<int>(textlexer::Language::PowerShell)},
            {"CMake", static_cast<int>(textlexer::Language::CMake)},
            {"Rust", static_cast<int>(textlexer::Language::Rust)},
            {"Go", static_cast<int>(textlexer::Language::Go)},
            {"Java", static_cast<int>(textlexer::Language::Java)},
            {"C#", static_cast<int>(textlexer::Language::CSharp)},
            {"CSS", static_cast<int>(textlexer::Language::Css)}
        };
        for (const LangItem& li : kLangs) {
            QAction* a = langMenu->addAction(text(li.label));
            a->setCheckable(true);
            QObject::connect(a, &QAction::triggered, parent, [onSelectLanguage, rightSide, code = li.code]() {
                if (onSelectLanguage) onSelectLanguage(rightSide, code);
            });
        }
        QObject::connect(langMenu, &QMenu::aboutToShow, langMenu, [langMenu, langBtn]() {
            const QString current = langBtn ? langBtn->text().trimmed().toLower() : QString();
            for (QAction* act : langMenu->actions()) {
                const QString label = act->text().trimmed().toLower();
                const bool exact = !current.isEmpty() && label == current;
                const bool aliasMatch = !current.isEmpty()
                    && ((current == QLatin1String("c++") && label.contains(QLatin1String("c++")))
                        || (current == QLatin1String("cpp") && label.contains(QLatin1String("c++")))
                        || (current.contains(QLatin1String("js")) && label.contains(QLatin1String("javascript")))
                        || (current.contains(QLatin1String("xml")) && label.contains(QLatin1String("xml")))
                        || (current.contains(QLatin1String("自动")) && label.contains(QLatin1String("自动"))));
                act->setChecked(exact || aliasMatch);
            }
        });
        langBtn->setMenu(langMenu);

        auto* encMenu = new QMenu(encBtn);
        const int mask = rightSide ? 2 : 1;
        for (const auto& ei : textcodec::encodingMenuChoices()) {
            QAction* a = encMenu->addAction(text(ei.label));
            QObject::connect(a, &QAction::triggered, parent, [onSelectEncoding, mask, k = QString::fromLatin1(ei.key)]() {
                if (onSelectEncoding) onSelectEncoding(mask, k);
            });
        }
        encBtn->setMenu(encMenu);

        QObject::connect(eolBtn, &QToolButton::clicked, parent, [onToggleEolCompare, rightSide]() {
            if (onToggleEolCompare) onToggleEolCompare(rightSide);
        });

        sl->addWidget(langBtn);
        sl->addWidget(encBtn);
        sl->addWidget(eolBtn);
        return side;
    };

    MetaBarChips chips;
    lay->addWidget(makeSide(false, leftMeta, chips.leftLang, chips.leftEnc, chips.leftEol), 1);
    lay->addWidget(makeSide(true, rightMeta, chips.rightLang, chips.rightEnc, chips.rightEol), 1);
    if (chipsOut) *chipsOut = chips;
    return panel;
}

void refreshMetaBarChips(const MetaBarChips& chips,
                         const QString& leftPath, const QString& rightPath,
                         const QString& leftLangLabel, const QString& rightLangLabel,
                         const QString& leftEncOverride, const QString& rightEncOverride)
{
    const auto updateSide = [](QToolButton* langBtn, QToolButton* encBtn, QToolButton* eolBtn,
                               const QString& path, const QString& langLabel, const QString& encOverride) {
        const bool hasFile = !path.trimmed().isEmpty() && QFileInfo::exists(path);
        if (langBtn) langBtn->setText(langLabel.isEmpty() ? text("纯文本") : langLabel);
        if (encBtn) {
            const QString enc = hasFile ? textsessioncodec::encodingTextForPath(path, encOverride)
                                        : (encOverride.isEmpty() ? QStringLiteral("UTF-8") : encOverride.toUpper());
            encBtn->setText(enc);
        }
        if (eolBtn) {
            if (hasFile) {
                QFile f(path);
                const QByteArray sample = f.open(QIODevice::ReadOnly) ? f.read(4096) : QByteArray();
                eolBtn->setText(textsessioncodec::lineEndingText(sample));
            } else {
                eolBtn->setText(QStringLiteral("LF"));
            }
        }
    };
    updateSide(chips.leftLang, chips.leftEnc, chips.leftEol, leftPath, leftLangLabel, leftEncOverride);
    updateSide(chips.rightLang, chips.rightEnc, chips.rightEol, rightPath, rightLangLabel, rightEncOverride);
}

void populateEditorContextMenu(QWidget* owner, QMenu* menu, bool isRight, int blk, bool canCopySection, const QVector<int>& diffBlocks,
                               const QVector<textcompare::TextDifference>& differences, QAction* alignWithAct, QAction* isolateLinesAct,
                               const std::function<void(int)>& onCopySection, const std::function<void(quint64, bool)>& onJumpMovedPair,
                               const std::function<void(bool)>& onShowFind, const std::function<void()>& onGoToLine)
{
    if (!menu) return;
    int hitIdx = -1;
    for (int i = 0; i < diffBlocks.size(); ++i) { if (diffBlocks.at(i) == blk) { hitIdx = i; break; } }
    if (hitIdx >= 0 && hitIdx < differences.size() && onJumpMovedPair) {
        const auto& md = differences.at(hitIdx);
        if (((!isRight && md.kind == textcompare::LeftOnly) || (isRight && md.kind == textcompare::RightOnly)) && md.moved && md.movedPairLine > 0) {
            const quint64 pl = md.movedPairLine;
            QAction* jumpAct = new QAction(text("跳转到移动配对行（%1 第 %2 行）").arg(isRight ? text("左侧") : text("右侧")).arg(pl), menu);
            QObject::connect(jumpAct, &QAction::triggered, owner, [onJumpMovedPair, pl, isRight]() { onJumpMovedPair(pl, !isRight); });
            if (!menu->actions().isEmpty()) menu->insertAction(menu->actions().first(), jumpAct); else menu->addAction(jumpAct);
        }
    }
    if (canCopySection && hitIdx >= 0) {
        QAction* act = new QAction(isRight ? text("复制到左侧（当前差异段）") : text("复制到右侧（当前差异段）"), menu);
        QObject::connect(act, &QAction::triggered, owner, [onCopySection, hitIdx]() { onCopySection(hitIdx); });
        if (!menu->actions().isEmpty()) { menu->insertAction(menu->actions().first(), act); menu->insertSeparator(menu->actions().at(1)); } else menu->addAction(act);
    }
    menu->addSeparator();
    QAction* findAct = menu->addAction(text("查找"), owner, [onShowFind]() { onShowFind(false); }); findAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+F")));
    QAction* replaceAct = menu->addAction(text("查找并替换"), owner, [onShowFind]() { onShowFind(true); }); replaceAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+H")));
    QAction* gotoAct = menu->addAction(text("跳转到行"), owner, onGoToLine); gotoAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    menu->addSeparator(); menu->addAction(alignWithAct); menu->addAction(isolateLinesAct);
}

} // namespace textcomparewidgets
