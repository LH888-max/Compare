#include "textcomparewidgets.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "textcodec.h"
#include "textdetailbar.h"
#include "textlexer.h"
#include "textpreviewedit.h"
#include "textimportancerulespanel.h"
#include "textsessioncodec.h"
#include "textvisualhighlighter.h"
#include "workflowux.h"
#include "i18n.h"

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
    leftBtn->setToolTip(i18n::tr("选择左侧文件"));
    rightBtn->setToolTip(i18n::tr("选择右侧文件"));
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
    if (o.ignoreStrings) o.ignoreStrings->setObjectName(QStringLiteral("textIgnoreStrings"));
    if (o.ignoreNumbers) o.ignoreNumbers->setObjectName(QStringLiteral("textIgnoreNumbers"));
    if (o.ignoreIdentifiers) o.ignoreIdentifiers->setObjectName(QStringLiteral("textIgnoreIdentifiers"));
    if (o.ignorePreprocessor) o.ignorePreprocessor->setObjectName(QStringLiteral("textIgnorePreprocessor"));
    o.orphansImportant->setObjectName(QStringLiteral("textOrphansImportant"));
    o.orphansImportant->setChecked(true);
    o.ignoreRegex->setObjectName(QStringLiteral("textIgnoreRegex"));
    o.replacementRules->setObjectName(QStringLiteral("textReplacementRules"));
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
    o.closeness->setObjectName(QStringLiteral("textUseCloseness"));
    o.closeness->setChecked(true);
    o.neverAlign->setObjectName(QStringLiteral("textNeverAlignDiffs"));
}

void applyOptionsToControls(const OptionControls& o,
                            QToolButton* minorBtn,
                            const textcompare::TextCompareOptions& opt)
{
    o.ignoreWhitespace->setChecked(opt.ignoreWhitespace);
    o.ignoreLeadWs->setChecked(opt.ignoreLeadWs);
    o.ignoreInnerWs->setChecked(opt.ignoreInnerWs);
    o.ignoreTrailWs->setChecked(opt.ignoreTrailWs);
    o.ignoreCase->setChecked(opt.ignoreCase);
    o.compareEol->setChecked(opt.compareEol);
    o.ignoreComments->setChecked(opt.ignoreComments);
    if (o.ignoreStrings) o.ignoreStrings->setChecked(opt.ignoreStrings);
    if (o.ignoreNumbers) o.ignoreNumbers->setChecked(opt.ignoreNumbers);
    if (o.ignoreIdentifiers) o.ignoreIdentifiers->setChecked(opt.ignoreIdentifiers);
    if (o.ignorePreprocessor) o.ignorePreprocessor->setChecked(opt.ignorePreprocessor);
    o.orphansImportant->setChecked(opt.orphansImportant);
    if (minorBtn) minorBtn->setChecked(opt.hideMinor);
    o.ignoreRegex->setText(opt.ignorePatterns.join(QStringLiteral("; ")));
    o.replacementRules->setText(opt.replacementRules.join(QStringLiteral("; ")));
    o.detectMoved->setChecked(opt.detectMovedBlocks);
    if (const int idx = o.structuredFormat->findData(static_cast<int>(opt.structuredFormat)); idx >= 0) {
        o.structuredFormat->setCurrentIndex(idx);
    }
    if (const int idx = o.alignMode->findData(static_cast<int>(opt.alignMode)); idx >= 0) {
        o.alignMode->setCurrentIndex(idx);
    }
    o.closeness->setChecked(opt.useCloseness);
    o.neverAlign->setChecked(opt.neverAlignDiffs);
}

void configureToolbarButtons(const ToolbarButtons& b, bool embeddedMode)
{
    b.advanced->setObjectName(QStringLiteral("textAdvancedToggle"));
    b.advanced->setProperty("sectionToggle", true);
    b.advanced->setCheckable(true);
    b.structuredTree->setObjectName(QStringLiteral("textStructuredTreeToggle"));
    b.structuredTree->setText(i18n::tr("树形"));
    b.structuredTree->setCheckable(true);
    b.structuredTree->setProperty("sectionToggle", true);
    if (b.minimap) {
        b.minimap->setObjectName(QStringLiteral("textMinimapToggle"));
        b.minimap->setText(i18n::tr("代码缩略图"));
        b.minimap->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
        b.minimap->setCheckable(true);
        b.minimap->setProperty("sectionToggle", true);
        b.minimap->setToolTip(i18n::tr("一键显示或隐藏左右双栏代码缩略图"));
    }
    b.home->setObjectName(QStringLiteral("textToolbarHome"));
    b.sessions->setObjectName(QStringLiteral("textToolbarSessions"));
    b.start->setObjectName(QStringLiteral("textStartButton"));
    b.cancel->setObjectName(QStringLiteral("textCancelButton"));
    b.cancel->setProperty("dangerAction", true);
    b.cancel->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    b.cancel->setIconSize(QSize(14, 14));
    b.cancel->setMinimumWidth(52);
    b.cancel->setEnabled(false);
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
    b.home->setText(i18n::tr("主页")); b.home->setIcon(apptheme::icon(apptheme::IconId::Home));
    b.sessions->setText(i18n::tr("会话")); b.sessions->setIcon(apptheme::icon(apptheme::IconId::Sessions));
    b.allFilter->setText(i18n::tr("全部")); b.allFilter->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    b.diffFilter->setText(i18n::tr("差异")); b.diffFilter->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    b.sameFilter->setText(i18n::tr("相同")); b.sameFilter->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    b.contextFilter->setText(i18n::tr("上下文")); b.contextFilter->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
    b.minorFilter->setText(i18n::tr("次要")); b.minorFilter->setIcon(apptheme::icon(apptheme::IconId::FilterMinor));
    b.minorFilter->setCheckable(true);
    b.minorFilter->setToolTip(i18n::tr("忽略不重要差异：开启后隐藏空白/大小写/注释/正则等次要差异；关闭后以蓝色高亮展示次要差异"));
    b.advanced->setText(i18n::tr("规则")); b.advanced->setIcon(apptheme::icon(apptheme::IconId::Rules));
    b.structuredTree->setIcon(apptheme::icon(apptheme::IconId::Structure));
    b.copy->setText(i18n::tr("复制")); b.copy->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    b.prevDiff->setText(i18n::tr("上一处")); b.prevDiff->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    b.nextDiff->setText(i18n::tr("下一处")); b.nextDiff->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    b.swap->setText(i18n::tr("交换")); b.swap->setIcon(apptheme::icon(apptheme::IconId::Swap));
    b.start->setText(i18n::tr("重新比较")); b.start->setIcon(apptheme::icon(apptheme::IconId::Reload));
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
    overview->setAccessibleName(i18n::tr("文本差异概览"));
    overview->setToolTip(i18n::tr("差异概览：点击差异跳转；白色视口框表示当前可见范围，蓝色小三角表示当前行"));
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
    left->setCopyName(i18n::tr("将当前差异段复制到右侧"));
    right->setCopyName(i18n::tr("将当前差异段复制到左侧"));
    for (TextPreviewEdit* p : {left, right}) {
        p->setReadOnly(true);
        p->setLineWrapMode(QPlainTextEdit::NoWrap);
        p->setFrameShape(QFrame::NoFrame);
        p->setProperty("flushViewport", true);
        p->setFont(fixedFont);
    }
    left->setPlaceholderText(i18n::tr("选择一处差异后显示左侧内容"));
    right->setPlaceholderText(i18n::tr("选择一处差异后显示右侧内容"));
    left->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

QWidget* buildPathBar(QWidget* owner, QComboBox* leftEdit, QComboBox* rightEdit,
                      QPushButton* leftBtn, QPushButton* rightBtn,
                      QToolButton* leftSave, QToolButton* rightSave,
                      QLabel** leftBadgeOut, QLabel** rightBadgeOut, bool embeddedMode,
                      QToolButton* leftLock, QToolButton* rightLock)
{
    auto* paths = new QGridLayout;
    auto* leftLabel = new QLabel(i18n::tr("A"), owner);
    leftLabel->setObjectName(QStringLiteral("textLeftPathSideBadge"));
    auto* rightLabel = new QLabel(i18n::tr("B"), owner);
    rightLabel->setObjectName(QStringLiteral("textRightPathSideBadge"));
    for (QLabel* l : {leftLabel, rightLabel}) {
        l->setAlignment(Qt::AlignCenter);
        l->setFixedWidth(24);
    }
    workflowux::configurePathField(leftLabel, leftEdit, leftBtn, i18n::tr("左侧文本路径"));
    workflowux::configurePathField(rightLabel, rightEdit, rightBtn, i18n::tr("右侧文本路径"));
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
        b->setToolTip(i18n::tr("进入主窗格编辑后，可保存这一侧的未保存内容。"));
        b->setAccessibleDescription(b->toolTip());
    }
    leftSave->setAccessibleName(i18n::tr("保存左侧文本"));
    rightSave->setAccessibleName(i18n::tr("保存右侧文本"));
    int col = 0;
    paths->addWidget(leftLabel, 0, col++);
    const int leftEditCol = col;
    paths->addWidget(leftEdit, 0, col++);
    if (leftLock) paths->addWidget(leftLock, 0, col++);
    paths->addWidget(leftBtn, 0, col++);
    paths->addWidget(leftSave, 0, col++);
    paths->addWidget(rightLabel, 0, col++);
    const int rightEditCol = col;
    paths->addWidget(rightEdit, 0, col++);
    if (rightLock) paths->addWidget(rightLock, 0, col++);
    paths->addWidget(rightBtn, 0, col++);
    paths->addWidget(rightSave, 0, col++);
    QWidget::setTabOrder(leftEdit, leftBtn);
    QWidget::setTabOrder(leftBtn, rightEdit);
    QWidget::setTabOrder(rightEdit, rightBtn);
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(4);
    paths->setColumnStretch(leftEditCol, 1);
    paths->setColumnStretch(rightEditCol, 1);
    auto* pathContent = new QWidget(owner);
    pathContent->setObjectName(QStringLiteral("textPathContent"));
    pathContent->setProperty("bfcLeftEditCol", leftEditCol);
    pathContent->setProperty("bfcRightEditCol", rightEditCol);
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

    auto* expNorm = new QPushButton(i18n::tr("导出整理后文件"), owner);
    expNorm->setObjectName(QStringLiteral("textExportNormalizedButton"));
    expNorm->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    expNorm->setEnabled(false);

    auto* presets = new QPushButton(i18n::tr("预设..."), owner);
    presets->setObjectName(QStringLiteral("textRulePresetsButton"));
    presets->setProperty("compactAction", true);

    auto* dlg = new SessionRulesDialog(i18n::tr("文本比较规则"), owner);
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
    tab1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("空白与大小写"), {
        makeRow({o.ignoreWhitespace, o.ignoreCase, o.compareEol}),
        makeRow({o.ignoreLeadWs, o.ignoreInnerWs, o.ignoreTrailWs})
    }, advancedWidget));
    dlg->addTab(i18n::tr("常规与空白"), advancedWidget);

    // Tab 2: Alignment & Structured Preprocessing
    auto* tab2 = new QWidget(dlg);
    auto* tab2Lay = new QVBoxLayout(tab2);
    tab2Lay->setContentsMargins(0, 0, 0, 0);
    tab2Lay->setSpacing(10);
    tab2Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("行对齐与移动检测"), {
        makeRow({new QLabel(i18n::tr("对齐方式")), o.alignMode}),
        makeRow({o.closeness, o.neverAlign, o.detectMoved})
    }, tab2));
    tab2Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("结构化格式整理"), {
        makeRow({new QLabel(i18n::tr("格式")), o.structuredFormat, expNorm})
    }, tab2));
    dlg->addTab(i18n::tr("对齐与结构"), tab2);

    // Tab 3: BC5 Visual Importance & Replacements
    TextImportanceRulesPanel::BackingControls backing;
    backing.ignoreComments = o.ignoreComments;
    backing.ignoreStrings = o.ignoreStrings;
    backing.ignoreNumbers = o.ignoreNumbers;
    backing.ignoreIdentifiers = o.ignoreIdentifiers;
    backing.ignorePreprocessor = o.ignorePreprocessor;
    backing.orphansImportant = o.orphansImportant;
    backing.ignoreRegexBacking = o.ignoreRegex;
    backing.replacementBacking = o.replacementRules;
    backing.presetsButton = presets;
    auto* tab3 = new TextImportanceRulesPanel(backing, dlg);
    dlg->addTab(i18n::tr("重要度与替换"), tab3);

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
    auto* pos = new QLabel(i18n::tr("-:-"), ruler);
    pos->setObjectName(posName);
    pos->setFont(fixedFont);
    pos->setMinimumWidth(44);
    pos->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    auto* fmt = new RulerFormatLabel(i18n::tr("默认文本"), ruler);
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
    auto* paneTitle = new QLabel(rightSide ? i18n::tr("右侧内容 B") : i18n::tr("左侧内容 A"), grp);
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
                        TextVisualWidgets* vw)
{
    auto* area = new QFrame(owner);
    area->setObjectName(QStringLiteral("textDetailArea"));
    area->setFrameShape(QFrame::NoFrame);
    area->setMinimumHeight(96);
    area->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* dLay = new QVBoxLayout(area);
    dLay->setContentsMargins(0, 2, 0, 2);
    dLay->setSpacing(2);
    auto* dhLay = new QHBoxLayout;
    dhLay->setContentsMargins(6, 0, 6, 0);
    dhLay->setSpacing(6);
    dhLay->addWidget(diffPos);
    dhLay->addWidget(diffDetail, 1);
    const auto mkDtb = [area](const QString& name, const QString& label, apptheme::IconId iconId = apptheme::IconId::File, bool withIcon = false) {
        auto* b = new QToolButton(area);
        b->setObjectName(name); b->setText(label);
        if (withIcon) { b->setIcon(apptheme::icon(iconId)); b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); b->setIconSize(QSize(12, 12)); }
        b->setAutoRaise(true); b->setEnabled(false); b->hide();
        return b;
    };
    vw->prevInlineDiffButton = mkDtb(QStringLiteral("textPrevInlineDiffButton"), i18n::tr("上一行内"), apptheme::IconId::PrevDiff, true);
    vw->inlineDiffPosLabel = new QLabel(i18n::tr("行内 0 / 0"), area);
    vw->inlineDiffPosLabel->setObjectName(QStringLiteral("textInlineDiffPosLabel"));
    vw->inlineDiffPosLabel->hide();
    vw->nextInlineDiffButton = mkDtb(QStringLiteral("textNextInlineDiffButton"), i18n::tr("下一行内"), apptheme::IconId::NextDiff, true);
    vw->copyInlineLeftToRightButton = mkDtb(QStringLiteral("textCopyInlineLeftToRightButton"), i18n::tr("词 A→B"));
    vw->copyInlineRightToLeftButton = mkDtb(QStringLiteral("textCopyInlineRightToLeftButton"), i18n::tr("词 B→A"));
    vw->editDetailLeftButton = mkDtb(QStringLiteral("textEditDetailLeftButton"), i18n::tr("改左行"));
    vw->editDetailRightButton = mkDtb(QStringLiteral("textEditDetailRightButton"), i18n::tr("改右行"));
    for (QWidget* w : {static_cast<QWidget*>(vw->prevInlineDiffButton),
                       static_cast<QWidget*>(vw->inlineDiffPosLabel),
                       static_cast<QWidget*>(vw->nextInlineDiffButton),
                       static_cast<QWidget*>(vw->copyInlineLeftToRightButton),
                       static_cast<QWidget*>(vw->copyInlineRightToLeftButton),
                       static_cast<QWidget*>(vw->editDetailLeftButton),
                       static_cast<QWidget*>(vw->editDetailRightButton)}) {
        dhLay->addWidget(w);
    }

    vw->detailBar = new TextDetailBar(area);
    if (vw->detailBar->movedBadge()) {
        dhLay->insertWidget(0, vw->detailBar->movedBadge());
    }
    auto* modeSeg = new SegmentedGroup(area);
    modeSeg->setObjectName(QStringLiteral("textDetailModeSegment"));
    modeSeg->setButtons({vw->detailBar->alignModeButton(), vw->detailBar->hexModeButton()});
    dhLay->addWidget(modeSeg);

    dLay->addLayout(dhLay);
    dLay->addWidget(vw->detailBar, 1);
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
                           const QString& leftPath, const QString& rightPath)
{
    progressBar->setObjectName(QStringLiteral("textProgress"));
    progressBar->setRange(0, 1000); progressBar->setValue(0);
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
}

void configureCoreActions(QWidget* owner, QAction* copyToR, QAction* copyToL,
                          QAction* prevDiff, QAction* nextDiff,
                          QAction* hexDetails, QAction* alignDetails,
                          QAction* clearBookmarks, QAction* alignWith,
                          QAction* isolateLines, QAction* undoAlign,
                          QAction* redoAlign, QAction* clearAligns)
{
    copyToR->setObjectName(QStringLiteral("textCopySectionToRightAction")); copyToR->setText(i18n::tr("复制当前段到右侧"));
    copyToL->setObjectName(QStringLiteral("textCopySectionToLeftAction")); copyToL->setText(i18n::tr("复制当前段到左侧"));
    copyToR->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    copyToL->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(copyToR, QStringLiteral("copyRight"), QKeySequence(QStringLiteral("Ctrl+Alt+Right")));
    workflowux::bindCustomShortcut(copyToL, QStringLiteral("copyLeft"), QKeySequence(QStringLiteral("Ctrl+Alt+Left")));
    if (owner) { owner->addAction(copyToR); owner->addAction(copyToL); }
    prevDiff->setObjectName(QStringLiteral("textPreviousDifferenceAction")); prevDiff->setText(i18n::tr("上一处差异"));
    nextDiff->setObjectName(QStringLiteral("textNextDifferenceAction")); nextDiff->setText(i18n::tr("下一处差异"));
    prevDiff->setEnabled(false); nextDiff->setEnabled(false);
    hexDetails->setObjectName(QStringLiteral("textHexDetailsAction")); hexDetails->setText(i18n::tr("十六进制详情")); hexDetails->setCheckable(true);
    alignDetails->setObjectName(QStringLiteral("textAlignmentDetailsAction")); alignDetails->setText(i18n::tr("字符对齐详情")); alignDetails->setCheckable(true);
    clearBookmarks->setObjectName(QStringLiteral("textClearBookmarksAction")); clearBookmarks->setEnabled(false);
    alignWith->setObjectName(QStringLiteral("textAlignWithAction"));
    alignWith->setShortcut(QKeySequence(Qt::Key_F6));
    alignWith->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    if (owner) owner->addAction(alignWith);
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
    controls->setProperty("responsiveWideWidth", 1080);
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
    if (b.bookmarks) {
        b.bookmarks->setObjectName(QStringLiteral("textBookmarksPopoverButton"));
        b.bookmarks->setText(i18n::tr("书签"));
        b.bookmarks->setIcon(apptheme::icon(apptheme::IconId::Bookmark));
        b.bookmarks->setIconSize(QSize(14, 14));
        b.bookmarks->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b.bookmarks->setProperty("compactAction", true);
        b.bookmarks->setToolTip(i18n::tr("查看并快速跳转全部文本书签 (Alt+F2)"));
        controls->addButton(b.bookmarks, ResponsiveCommandBar::WideOnly);
    }
    auto* infoBtn = new QToolButton(owner);
    infoBtn->setObjectName(QStringLiteral("textFileInfoToggle"));
    infoBtn->setText(i18n::tr("信息"));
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
    controls->addButton(b.cancel, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(b.start, b.cancel, false);
    controls->addStretch(1);
    for (QPushButton* pb : {b.exportBtn, b.edit, b.diffList}) {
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
                       static_cast<QWidget*>(o.ignoreComments), static_cast<QWidget*>(o.ignoreStrings),
                       static_cast<QWidget*>(o.ignoreNumbers), static_cast<QWidget*>(o.ignoreIdentifiers),
                       static_cast<QWidget*>(o.ignorePreprocessor), static_cast<QWidget*>(o.orphansImportant),
                       static_cast<QWidget*>(o.ignoreRegex), static_cast<QWidget*>(o.replacementRules),
                       static_cast<QWidget*>(o.structuredFormat),
                       static_cast<QWidget*>(b.minorFilter), static_cast<QWidget*>(o.alignMode),
                       static_cast<QWidget*>(o.neverAlign), static_cast<QWidget*>(b.advanced),
                       static_cast<QWidget*>(b.edit)}) if (w) w->setEnabled(!running);
    o.closeness->setEnabled(!running && mode == textcompare::AlignMode::Standard);
    o.detectMoved->setEnabled(!running && mode != textcompare::AlignMode::Unsorted);
    swapAct->setEnabled(!running); recompareAct->setEnabled(!running); cancelAct->setEnabled(running);
    workflowux::bindReloadCancelSlot(b.start, b.cancel, running);
    for (QAction* a : {pasteL, pasteR, clipAct, expPatch, appPatch, rulePresetsAct}) if (a) a->setEnabled(!running);
    b.exportBtn->setEnabled(!running && comparisonAvailable);
    if (printAct) printAct->setEnabled(canPrintNow);
    if (pdfAct) pdfAct->setEnabled(canPrintNow);
    prevSec->setEnabled(allowNav); nextSec->setEnabled(allowNav);
    prevDiff->setEnabled(allowNav); nextDiff->setEnabled(allowNav);
    b.diffList->setEnabled(!running && comparisonAvailable && hasDiffs);
    for (int i = 0; i < 4; ++i) filterActs[i]->setEnabled(!running && comparisonAvailable);
    overview->setEnabled(!running && comparisonAvailable && (hasDiffs || !previewLoaded));
    if (auto* st = dynamic_cast<workflowux::ShellStatus*>(progress->parentWidget())) {
        st->setProgressIndeterminate(running);
    }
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
        langBtn = makeChip(pfx + QStringLiteral("LangChip"), i18n::tr("纯文本"), i18n::tr("点击切换语法高亮语言"), true);
        encBtn = makeChip(pfx + QStringLiteral("EncChip"), QStringLiteral("UTF-8"), i18n::tr("点击切换当前侧解码编码"), true);
        eolBtn = makeChip(pfx + QStringLiteral("EolChip"), QStringLiteral("LF"), i18n::tr("点击切换是否比较换行符差异"), false);

        auto* langMenu = new QMenu(langBtn);
        struct LangItem { const char* label; int code; };
        static const LangItem kLangs[] = {
            {i18n::trNoop("自动检测"), -1},
            {i18n::trNoop("纯文本"), static_cast<int>(textlexer::Language::Plain)},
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
            QAction* a = langMenu->addAction(i18n::tr(li.label));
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
                        || (current.contains(QLatin1String(i18n::trNoop("自动"))) && label.contains(QLatin1String(i18n::trNoop("自动")))));
                act->setChecked(exact || aliasMatch);
            }
        });
        langBtn->setMenu(langMenu);

        auto* encMenu = new QMenu(encBtn);
        const int mask = rightSide ? 2 : 1;
        for (const auto& ei : textcodec::encodingMenuChoices()) {
            QAction* a = encMenu->addAction(i18n::tr(ei.label));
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
        if (langBtn) langBtn->setText(langLabel.isEmpty() ? i18n::tr("纯文本") : langLabel);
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

} // namespace textcomparewidgets
