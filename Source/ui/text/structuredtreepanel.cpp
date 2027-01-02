#include "structuredtreepanel.h"
#include "apptheme_tokens.h"
#include "responsivecommandbar.h"
#include "smoothscroll.h"

#include "semanticdiffmodel.h"
#include "i18n.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace {

constexpr int kMaxUndoBatches = 100;


QString formatShortName(textcompare::StructuredFormat format)
{
    switch (format) {
    case textcompare::StructuredFormat::Json: return QStringLiteral("JSON");
    case textcompare::StructuredFormat::Yaml: return QStringLiteral("YAML");
    case textcompare::StructuredFormat::Toml: return QStringLiteral("TOML");
    case textcompare::StructuredFormat::Xml:  return QStringLiteral("XML");
    case textcompare::StructuredFormat::Ini:  return QStringLiteral("INI");
    default: return i18n::tr("结构化");
    }
}

} // namespace

StructuredTreePanel::StructuredTreePanel(QWidget* parent)
    : QWidget(parent)
    , model_(new SemanticDiffModel(this))
{
    setObjectName(QStringLiteral("structuredTreePanel"));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Compact responsive toolbar (overflows secondary buttons cleanly on narrow/split widths)
    auto* toolbar = new ResponsiveCommandBar(QStringLiteral("structuredTreeToolbar"), this);
    toolbar->setProperty("responsiveWideWidth", 980);
    toolbar->setProperty("responsiveCompactWidth", 720);

    formatBadge_ = new QLabel(i18n::tr("结构化"), toolbar);
    formatBadge_->setObjectName(QStringLiteral("structuredTreeFormatBadge"));
    formatBadge_->setProperty("role", QStringLiteral("keyCap"));
    toolbar->addWidget(formatBadge_);

    yamlDocCombo_ = new QComboBox(toolbar);
    yamlDocCombo_->setObjectName(QStringLiteral("structuredYamlDocCombo"));
    yamlDocCombo_->setToolTip(i18n::tr("切换多文档 YAML 中的当前文档槽位"));
    yamlDocCombo_->setMinimumWidth(120);
    yamlDocCombo_->setMaximumWidth(220);
    yamlDocCombo_->hide();
    connect(yamlDocCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx >= 0) selectYamlDoc(idx);
    });
    toolbar->addWidget(yamlDocCombo_);

    yamlAllDocsBtn_ = new QToolButton(toolbar);
    yamlAllDocsBtn_->setObjectName(QStringLiteral("structuredYamlAllDocsBtn"));
    yamlAllDocsBtn_->setText(i18n::tr("全部文档"));
    yamlAllDocsBtn_->setToolTip(i18n::tr("在整棵树中总览并合并全部 --- 多文档 YAML"));
    yamlAllDocsBtn_->setCheckable(true);
    yamlAllDocsBtn_->setAutoRaise(true);
    yamlAllDocsBtn_->hide();
    connect(yamlAllDocsBtn_, &QToolButton::toggled, this, [this](bool checked) {
        if (checked) {
            selectYamlDoc(-1);
        } else if (activeYamlDocIdx_ < 0) {
            selectYamlDoc(yamlDocCombo_ ? qMax(0, yamlDocCombo_->currentIndex()) : 0);
        }
    });
    toolbar->addButton(yamlAllDocsBtn_, ResponsiveCommandBar::Secondary);

    summaryLabel_ = new QLabel(i18n::tr("未加载"), toolbar);
    summaryLabel_->setObjectName(QStringLiteral("structuredTreeSummary"));
    summaryLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    summaryLabel_->setMinimumWidth(64);
    toolbar->addAuxiliaryWidget(summaryLabel_, ResponsiveCommandBar::WideOnly);

    const char* filterNames[5] = {i18n::trNoop("全部"), i18n::trNoop("差异"), i18n::trNoop("仅左"), i18n::trNoop("仅右"), i18n::trNoop("相同")};
    const char* filterObjNames[5] = {
        "structuredFilterAll", "structuredFilterDiff",
        "structuredFilterLeft", "structuredFilterRight", "structuredFilterEqual"
    };
    for (int i = 0; i < 5; ++i) {
        auto* btn = new QToolButton(toolbar);
        btn->setObjectName(QString::fromLatin1(filterObjNames[i]));
        btn->setText(i18n::tr(filterNames[i]));
        btn->setCheckable(true);
        btn->setAutoRaise(true);
        btn->setChecked(i == 0);
        connect(btn, &QToolButton::clicked, this, [this, i]() {
            setFilterMode(static_cast<FilterMode>(i));
        });
        filterButtons_[i] = btn;
        toolbar->addButton(btn, i < 2 ? ResponsiveCommandBar::Essential : ResponsiveCommandBar::Secondary);
    }

    searchEdit_ = new QLineEdit(toolbar);
    searchEdit_->setObjectName(QStringLiteral("structuredTreeSearch"));
    searchEdit_->setPlaceholderText(i18n::tr("筛选路径 / 键 / 值..."));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setMinimumWidth(110);
    searchEdit_->setMaximumWidth(260);
    connect(searchEdit_, &QLineEdit::textChanged, this, [this](const QString&) {
        applyFilterAndSearch();
    });
    toolbar->addWidget(searchEdit_, 1);

    prevDiffBtn_ = new QToolButton(toolbar);
    prevDiffBtn_->setObjectName(QStringLiteral("structuredPrevDiffBtn"));
    prevDiffBtn_->setText(i18n::tr("上一处"));
    prevDiffBtn_->setAutoRaise(true);
    prevDiffBtn_->setToolTip(i18n::tr("跳转到上一处语义差异 (F7)"));
    connect(prevDiffBtn_, &QToolButton::clicked, this, [this]() { stepDiff(-1); });
    toolbar->addButton(prevDiffBtn_, ResponsiveCommandBar::Essential);

    nextDiffBtn_ = new QToolButton(toolbar);
    nextDiffBtn_->setObjectName(QStringLiteral("structuredNextDiffBtn"));
    nextDiffBtn_->setText(i18n::tr("下一处"));
    nextDiffBtn_->setAutoRaise(true);
    nextDiffBtn_->setToolTip(i18n::tr("跳转到下一处语义差异 (F8)"));
    connect(nextDiffBtn_, &QToolButton::clicked, this, [this]() { stepDiff(1); });
    toolbar->addButton(nextDiffBtn_, ResponsiveCommandBar::Essential);

    expandDiffBtn_ = new QToolButton(toolbar);
    expandDiffBtn_->setObjectName(QStringLiteral("structuredExpandDiffBtn"));
    expandDiffBtn_->setText(i18n::tr("展开差异"));
    expandDiffBtn_->setAutoRaise(true);
    connect(expandDiffBtn_, &QToolButton::clicked, this, &StructuredTreePanel::expandDiffs);
    toolbar->addButton(expandDiffBtn_, ResponsiveCommandBar::Secondary);

    collapseAllBtn_ = new QToolButton(toolbar);
    collapseAllBtn_->setObjectName(QStringLiteral("structuredCollapseAllBtn"));
    collapseAllBtn_->setText(i18n::tr("折叠"));
    collapseAllBtn_->setAutoRaise(true);
    connect(collapseAllBtn_, &QToolButton::clicked, this, &StructuredTreePanel::collapseAll);
    toolbar->addButton(collapseAllBtn_, ResponsiveCommandBar::Secondary);

    mergeL2RBtn_ = new QToolButton(toolbar);
    mergeL2RBtn_->setObjectName(QStringLiteral("structuredMergeL2RBtn"));
    mergeL2RBtn_->setText(i18n::tr("A→B"));
    mergeL2RBtn_->setAutoRaise(true);
    mergeL2RBtn_->setToolTip(i18n::tr("将选中节点或子树（支持多选）从左侧合并到右侧"));
    connect(mergeL2RBtn_, &QToolButton::clicked, this, [this]() { mergeSelected(true); });
    toolbar->addButton(mergeL2RBtn_, ResponsiveCommandBar::Secondary);

    mergeR2LBtn_ = new QToolButton(toolbar);
    mergeR2LBtn_->setObjectName(QStringLiteral("structuredMergeR2LBtn"));
    mergeR2LBtn_->setText(i18n::tr("B→A"));
    mergeR2LBtn_->setAutoRaise(true);
    mergeR2LBtn_->setToolTip(i18n::tr("将选中节点或子树（支持多选）从右侧合并到左侧"));
    connect(mergeR2LBtn_, &QToolButton::clicked, this, [this]() { mergeSelected(false); });
    toolbar->addButton(mergeR2LBtn_, ResponsiveCommandBar::Secondary);

    undoBtn_ = new QToolButton(toolbar);
    undoBtn_->setObjectName(QStringLiteral("structuredUndoBtn"));
    undoBtn_->setText(i18n::tr("撤销"));
    undoBtn_->setAutoRaise(true);
    connect(undoBtn_, &QToolButton::clicked, this, &StructuredTreePanel::undo);
    toolbar->addButton(undoBtn_, ResponsiveCommandBar::Secondary);

    redoBtn_ = new QToolButton(toolbar);
    redoBtn_->setObjectName(QStringLiteral("structuredRedoBtn"));
    redoBtn_->setText(i18n::tr("重做"));
    redoBtn_->setAutoRaise(true);
    connect(redoBtn_, &QToolButton::clicked, this, &StructuredTreePanel::redo);
    toolbar->addButton(redoBtn_, ResponsiveCommandBar::Secondary);

    saveLeftBtn_ = new QToolButton(toolbar);
    saveLeftBtn_->setObjectName(QStringLiteral("structuredSaveLeftBtn"));
    saveLeftBtn_->setText(i18n::tr("保存左"));
    saveLeftBtn_->setAutoRaise(true);
    connect(saveLeftBtn_, &QToolButton::clicked, this, [this]() { emit saveRequested(false); });
    toolbar->addButton(saveLeftBtn_, ResponsiveCommandBar::Secondary);

    saveRightBtn_ = new QToolButton(toolbar);
    saveRightBtn_->setObjectName(QStringLiteral("structuredSaveRightBtn"));
    saveRightBtn_->setText(i18n::tr("保存右"));
    saveRightBtn_->setAutoRaise(true);
    connect(saveRightBtn_, &QToolButton::clicked, this, [this]() { emit saveRequested(true); });
    toolbar->addButton(saveRightBtn_, ResponsiveCommandBar::Secondary);

    backToTextBtn_ = new QToolButton(toolbar);
    backToTextBtn_->setObjectName(QStringLiteral("structuredBackToTextBtn"));
    backToTextBtn_->setText(i18n::tr("纯文本"));
    backToTextBtn_->setAutoRaise(true);
    backToTextBtn_->setToolTip(i18n::tr("切换回纯文本并排对比视图"));
    connect(backToTextBtn_, &QToolButton::clicked, this, &StructuredTreePanel::switchToTextRequested);
    toolbar->addButton(backToTextBtn_, ResponsiveCommandBar::Essential);

    rootLayout->addWidget(toolbar);

    errorBanner_ = new QLabel(this);
    errorBanner_->setObjectName(QStringLiteral("structuredTreeError"));
    errorBanner_->setWordWrap(true);
    errorBanner_->setContentsMargins(10, 6, 10, 6);
    errorBanner_->hide();
    rootLayout->addWidget(errorBanner_);

    treeView_ = new QTreeView(this);
    treeView_->setObjectName(QStringLiteral("structuredDiffTree"));
    treeView_->setModel(model_);
    treeView_->setUniformRowHeights(true);
    treeView_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    treeView_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(treeView_);
    treeView_->setAlternatingRowColors(false);
    treeView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    treeView_->setAllColumnsShowFocus(true);
    treeView_->setContextMenuPolicy(Qt::CustomContextMenu);
    treeView_->header()->setStretchLastSection(false);
    treeView_->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    treeView_->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    treeView_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    treeView_->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    treeView_->header()->setSectionResizeMode(4, QHeaderView::Interactive);
    treeView_->setColumnWidth(0, 300);
    treeView_->setColumnWidth(1, 72);
    treeView_->setColumnWidth(4, 72);
    connect(treeView_, &QWidget::customContextMenuRequested,
            this, &StructuredTreePanel::showContextMenu);
    connect(treeView_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this](const QItemSelection&, const QItemSelection&) { updateSelectionDetails(); });
    connect(treeView_->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, [this](const QModelIndex&, const QModelIndex&) { updateSelectionDetails(); });
    rootLayout->addWidget(treeView_, 1);

    // Bottom JSONPath / XPath inspector bar
    auto* pathBar = new QWidget(this);
    pathBar->setObjectName(QStringLiteral("structuredPathBar"));
    auto* pb = new QHBoxLayout(pathBar);
    pb->setContentsMargins(8, 3, 8, 3);
    pb->setSpacing(6);
    auto* pathLbl = new QLabel(i18n::tr("路径："), pathBar);
    pathEdit_ = new QLineEdit(pathBar);
    pathEdit_->setObjectName(QStringLiteral("structuredSelectedPath"));
    pathEdit_->setReadOnly(true);
    pathEdit_->setPlaceholderText(i18n::tr("选中任意节点以查看 JSONPath / XPath（支持 Ctrl/Shift 多选合并）"));
    copyPathBtn_ = new QPushButton(i18n::tr("复制路径"), pathBar);
    copyPathBtn_->setObjectName(QStringLiteral("structuredCopyPathBtn"));
    copyPathBtn_->setProperty("compactAction", true);
    connect(copyPathBtn_, &QPushButton::clicked, this, [this]() {
        copyTextToClipboard(pathEdit_->text(), i18n::tr("路径"));
    });
    pb->addWidget(pathLbl);
    pb->addWidget(pathEdit_, 1);
    pb->addWidget(copyPathBtn_);
    rootLayout->addWidget(pathBar);

    applyThemePalette();
    updateSummaryAndButtons();
}

void StructuredTreePanel::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    applyThemePalette();
}

void StructuredTreePanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        applyThemePalette();
    }
}

void StructuredTreePanel::applyThemePalette()
{
    const bool dark = apptheme::isAppDarkPalette();
    model_->setDarkMode(dark);
    errorBanner_->setProperty("role", QStringLiteral("dangerBanner"));
    errorBanner_->style()->unpolish(errorBanner_);
    errorBanner_->style()->polish(errorBanner_);
}

void StructuredTreePanel::updateYamlDocCombo()
{
    if (!yamlDocCombo_) return;
    QSignalBlocker blocker(yamlDocCombo_);
    yamlDocCombo_->clear();
    const bool multi = leftYamlMulti_ || rightYamlMulti_;
    if (!multi || format_ != textcompare::StructuredFormat::Yaml) {
        yamlDocCombo_->hide();
        if (yamlAllDocsBtn_) {
            QSignalBlocker b2(yamlAllDocsBtn_);
            yamlAllDocsBtn_->setChecked(false);
            yamlAllDocsBtn_->hide();
        }
        return;
    }
    const int count = qMax(leftYamlSlices_.size(), rightYamlSlices_.size());
    for (int i = 0; i < count; ++i) {
        QString label;
        if (i < leftYamlSlices_.size() && !leftYamlSlices_.at(i).label.isEmpty()) {
            label = leftYamlSlices_.at(i).label;
        } else if (i < rightYamlSlices_.size() && !rightYamlSlices_.at(i).label.isEmpty()) {
            label = rightYamlSlices_.at(i).label;
        } else {
            label = i18n::tr("文档 %1").arg(i + 1);
        }
        const bool hasL = (i < leftYamlSlices_.size());
        const bool hasR = (i < rightYamlSlices_.size());
        if (hasL && !hasR) label += i18n::tr(" (仅左)");
        else if (!hasL && hasR) label += i18n::tr(" (仅右)");
        yamlDocCombo_->addItem(label);
    }
    yamlDocCombo_->setCurrentIndex(qBound(0, activeYamlDocIdx_ < 0 ? 0 : activeYamlDocIdx_, qMax(0, count - 1)));
    yamlDocCombo_->show();
    if (yamlAllDocsBtn_) {
        QSignalBlocker b2(yamlAllDocsBtn_);
        yamlAllDocsBtn_->setChecked(activeYamlDocIdx_ < 0);
        yamlAllDocsBtn_->show();
    }
}

void StructuredTreePanel::commitActiveYamlSlot(bool rightSide)
{
    auto& slices = rightSide ? rightYamlSlices_ : leftYamlSlices_;
    const bool anyMulti = (leftYamlMulti_ || rightYamlMulti_);
    if (!anyMulti || format_ != textcompare::StructuredFormat::Yaml) {
        return;
    }
    const QString& origSlotText = rightSide ? origRightText_ : origLeftText_;
    const semantic::Document& origSlotDoc = rightSide ? origRightDoc_ : origLeftDoc_;
    const semantic::Document& curDoc = rightSide ? rightDoc_ : leftDoc_;
    if (!curDoc.ok) return;

    const semantic::DiffResult slotDiff = semantic::diffDocuments(origSlotDoc, curDoc);
    if (origSlotDoc.ok && slotDiff.ok && slotDiff.totalLeafDiffs == 0) {
        return; // Untouched slot keeps original bytes verbatim
    }
    QString updated;
    if (!semantic::patchDocumentText(origSlotText, origSlotDoc, curDoc, &updated)) {
        return;
    }
    if (activeYamlDocIdx_ < 0) {
        QVector<semantic::YamlDocSlice> resplit;
        if (semantic::splitYamlDocuments(updated, &resplit) && !resplit.isEmpty()) {
            slices = std::move(resplit);
            if (rightSide) rightYamlMulti_ = (slices.size() > 1);
            else leftYamlMulti_ = (slices.size() > 1);
            updateYamlDocCombo();
        }
        return;
    }
    if (updated.endsWith(QStringLiteral("\r\n"))) updated.chop(2);
    else if (updated.endsWith(QLatin1Char('\n'))) updated.chop(1);

    if (activeYamlDocIdx_ < slices.size()) {
        slices[activeYamlDocIdx_].rawText = updated;
    } else if (!slices.isEmpty()) {
        semantic::YamlDocSlice appended;
        appended.index = slices.size();
        appended.rawText = updated;
        appended.hasExplicitStart = true;
        appended.hasTrailingNewline = true;
        slices.append(std::move(appended));
        if (rightSide) rightYamlMulti_ = (slices.size() > 1);
        else leftYamlMulti_ = (slices.size() > 1);
        updateYamlDocCombo();
    }
}

bool StructuredTreePanel::loadActiveYamlSlot()
{
    const QString leftSlot = (activeYamlDocIdx_ < 0)
        ? semantic::joinYamlDocumentSlices(leftYamlSlices_)
        : ((activeYamlDocIdx_ < leftYamlSlices_.size()) ? leftYamlSlices_.at(activeYamlDocIdx_).rawText : QString());
    const QString rightSlot = (activeYamlDocIdx_ < 0)
        ? semantic::joinYamlDocumentSlices(rightYamlSlices_)
        : ((activeYamlDocIdx_ < rightYamlSlices_.size()) ? rightYamlSlices_.at(activeYamlDocIdx_).rawText : QString());
    origLeftText_ = leftSlot;
    origRightText_ = rightSlot;
    undoStack_.clear();
    redoStack_.clear();
    currentDiffIdx_ = -1;
    diffResult_ = semantic::DiffResult();
    diffPaths_.clear();

    auto makeEmptyYamlDoc = []() {
        semantic::Document d;
        d.format = textcompare::StructuredFormat::Yaml;
        d.ok = true;
        d.root.kind = semantic::Node::Object;
        return d;
    };
    const bool okL = leftSlot.trimmed().isEmpty()
        ? (leftDoc_ = makeEmptyYamlDoc(), true)
        : semantic::parseDocument(leftSlot, format_, &leftDoc_);
    const bool okR = rightSlot.trimmed().isEmpty()
        ? (rightDoc_ = makeEmptyYamlDoc(), true)
        : semantic::parseDocument(rightSlot, format_, &rightDoc_);
    origLeftDoc_ = leftDoc_;
    origRightDoc_ = rightDoc_;

    if (!okL || !okR) {
        QString msg;
        const QString slotLabel = (activeYamlDocIdx_ < 0)
            ? i18n::tr("多文档 YAML")
            : i18n::tr("文档 %1").arg(activeYamlDocIdx_ + 1);
        if (!okL) msg = i18n::tr("左侧%1解析失败：%2").arg(slotLabel, leftDoc_.error);
        if (!okR) {
            if (!msg.isEmpty()) msg.append(i18n::tr("；"));
            msg.append(i18n::tr("右侧%1解析失败：%2").arg(slotLabel, rightDoc_.error));
        }
        errorBanner_->setText(msg);
        errorBanner_->show();
        model_->setSource(nullptr, filterMode_, searchEdit_->text());
        updateSummaryAndButtons();
        return false;
    }

    errorBanner_->hide();
    rebuildDiff(true);
    return true;
}

bool StructuredTreePanel::selectYamlDoc(int index)
{
    if (format_ != textcompare::StructuredFormat::Yaml || (!leftYamlMulti_ && !rightYamlMulti_)) {
        return false;
    }
    const int count = qMax(leftYamlSlices_.size(), rightYamlSlices_.size());
    if (index < -1 || index >= count || index == activeYamlDocIdx_) return false;

    if (leftDirty_) commitActiveYamlSlot(false);
    if (rightDirty_) commitActiveYamlSlot(true);
    activeYamlDocIdx_ = index;
    if (yamlDocCombo_ && index >= 0 && yamlDocCombo_->currentIndex() != index) {
        QSignalBlocker b(yamlDocCombo_);
        yamlDocCombo_->setCurrentIndex(index);
    }
    if (yamlAllDocsBtn_) {
        QSignalBlocker b2(yamlAllDocsBtn_);
        yamlAllDocsBtn_->setChecked(index < 0);
    }
    const bool ok = loadActiveYamlSlot();
    emit statusMessage(index < 0
        ? i18n::tr("已切换到多文档 YAML 全部文档总览树（共 %1 份）").arg(count)
        : i18n::tr("已切换到 YAML %1 / %2").arg(index + 1).arg(count));
    return ok;
}

bool StructuredTreePanel::loadTexts(const QString& leftText,
                                    const QString& rightText,
                                    textcompare::StructuredFormat format,
                                    const QString& leftPath,
                                    const QString& rightPath)
{
    textcompare::StructuredFormat eff = format;
    if (eff == textcompare::StructuredFormat::None || eff == textcompare::StructuredFormat::Auto) {
        eff = textcompare::detectStructuredFormat(leftPath);
        if (eff == textcompare::StructuredFormat::None) {
            eff = textcompare::detectStructuredFormat(rightPath);
        }
    }
    format_ = eff;
    undoStack_.clear();
    redoStack_.clear();
    leftDirty_ = false;
    rightDirty_ = false;
    currentDiffIdx_ = -1;
    diffResult_ = semantic::DiffResult();
    diffPaths_.clear();
    leftYamlSlices_.clear();
    rightYamlSlices_.clear();
    leftYamlMulti_ = false;
    rightYamlMulti_ = false;
    activeYamlDocIdx_ = 0;

    if (eff == textcompare::StructuredFormat::None) {
        updateYamlDocCombo();
        errorBanner_->setText(i18n::tr("当前文件不是支持的 JSON / YAML / TOML / XML / INI 结构化格式，请在高级规则中手动指定格式或切回纯文本视图。"));
        errorBanner_->show();
        formatBadge_->setText(i18n::tr("不支持"));
        model_->setSource(nullptr, filterMode_, searchEdit_->text());
        updateSummaryAndButtons();
        emit dirtyChanged(false, false);
        return false;
    }

    formatBadge_->setText(formatShortName(eff));

    if (eff == textcompare::StructuredFormat::Yaml) {
        semantic::splitYamlDocuments(leftText, &leftYamlSlices_);
        semantic::splitYamlDocuments(rightText, &rightYamlSlices_);
        leftYamlMulti_ = (leftYamlSlices_.size() > 1);
        rightYamlMulti_ = (rightYamlSlices_.size() > 1);
        if (leftYamlMulti_ || rightYamlMulti_) {
            activeYamlDocIdx_ = 0;
            updateYamlDocCombo();
            const bool ok = loadActiveYamlSlot();
            emit dirtyChanged(false, false);
            return ok;
        }
    }
    updateYamlDocCombo();

    origLeftText_ = leftText;
    origRightText_ = rightText;
    const bool okL = semantic::parseDocument(leftText, eff, &leftDoc_);
    const bool okR = semantic::parseDocument(rightText, eff, &rightDoc_);
    origLeftDoc_ = leftDoc_;
    origRightDoc_ = rightDoc_;

    if (!okL || !okR) {
        QString msg;
        if (!okL) msg = i18n::tr("左侧解析失败：") + leftDoc_.error;
        if (!okR) {
            if (!msg.isEmpty()) msg.append(i18n::tr("；"));
            msg.append(i18n::tr("右侧解析失败：") + rightDoc_.error);
        }
        errorBanner_->setText(msg);
        errorBanner_->show();
        model_->setSource(nullptr, filterMode_, searchEdit_->text());
        updateSummaryAndButtons();
        emit dirtyChanged(false, false);
        return false;
    }

    errorBanner_->hide();
    rebuildDiff(true);
    emit dirtyChanged(false, false);
    return true;
}

void StructuredTreePanel::clear()
{
    format_ = textcompare::StructuredFormat::None;
    origLeftText_.clear();
    origRightText_.clear();
    origLeftDoc_ = semantic::Document();
    origRightDoc_ = semantic::Document();
    leftDoc_ = semantic::Document();
    rightDoc_ = semantic::Document();
    diffResult_ = semantic::DiffResult();
    diffPaths_.clear();
    leftYamlSlices_.clear();
    rightYamlSlices_.clear();
    leftYamlMulti_ = false;
    rightYamlMulti_ = false;
    activeYamlDocIdx_ = 0;
    undoStack_.clear();
    redoStack_.clear();
    leftDirty_ = false;
    rightDirty_ = false;
    currentDiffIdx_ = -1;
    updateYamlDocCombo();
    errorBanner_->hide();
    model_->setSource(nullptr, filterMode_, QString());
    pathEdit_->clear();
    updateSummaryAndButtons();
}

void StructuredTreePanel::markSideSaved(bool rightSide)
{
    if (rightSide) {
        rightDirty_ = false;
        if (format_ == textcompare::StructuredFormat::Yaml && (leftYamlMulti_ || rightYamlMulti_)) {
            commitActiveYamlSlot(true);
        }
        QString refreshed;
        if (semantic::patchDocumentText(origRightText_, origRightDoc_, rightDoc_, &refreshed)) {
            origRightText_ = refreshed;
            origRightDoc_ = rightDoc_;
        }
    } else {
        leftDirty_ = false;
        if (format_ == textcompare::StructuredFormat::Yaml && (leftYamlMulti_ || rightYamlMulti_)) {
            commitActiveYamlSlot(false);
        }
        QString refreshed;
        if (semantic::patchDocumentText(origLeftText_, origLeftDoc_, leftDoc_, &refreshed)) {
            origLeftText_ = refreshed;
            origLeftDoc_ = leftDoc_;
        }
    }
    updateSummaryAndButtons();
    emit dirtyChanged(leftDirty_, rightDirty_);
}

bool StructuredTreePanel::buildSideOutput(bool rightSide,
                                          bool preferPatch,
                                          QString* out,
                                          bool* usedFallback,
                                          QString* error) const
{
    const semantic::Document& doc = rightSide ? rightDoc_ : leftDoc_;
    if (!doc.ok) {
        if (error) *error = i18n::tr("当前文档未完成结构化解析。");
        return false;
    }
    const QString& origText = rightSide ? origRightText_ : origLeftText_;
    const semantic::Document& origDoc = rightSide ? origRightDoc_ : origLeftDoc_;
    QString slotOut;
    bool fallback = false;
    const bool ok = preferPatch
        ? semantic::patchDocumentText(origText, origDoc, doc, &slotOut, &fallback, error)
        : semantic::serializeDocument(doc, &slotOut, error);
    if (!ok) return false;
    if (usedFallback) *usedFallback = fallback;

    if (format_ == textcompare::StructuredFormat::Yaml && (leftYamlMulti_ || rightYamlMulti_)) {
        if (activeYamlDocIdx_ < 0) {
            *out = std::move(slotOut);
            return true;
        }
        const auto& slices = rightSide ? rightYamlSlices_ : leftYamlSlices_;
        if (slices.isEmpty()) {
            *out = slotOut;
        } else if (activeYamlDocIdx_ >= slices.size()) {
            QVector<semantic::YamlDocSlice> copy = slices;
            QString body = slotOut;
            if (body.endsWith(QStringLiteral("\r\n"))) body.chop(2);
            else if (body.endsWith(QLatin1Char('\n'))) body.chop(1);
            semantic::YamlDocSlice added;
            added.index = copy.size();
            added.rawText = body;
            added.hasExplicitStart = true;
            added.hasTrailingNewline = true;
            copy.append(std::move(added));
            *out = semantic::joinYamlDocumentSlices(copy);
        } else {
            *out = semantic::replaceYamlDocumentSlice(slices, activeYamlDocIdx_, slotOut);
        }
        return true;
    }
    *out = std::move(slotOut);
    return true;
}

bool StructuredTreePanel::serializedText(bool rightSide, QString* out, QString* error) const
{
    return buildSideOutput(rightSide, false, out, nullptr, error);
}

bool StructuredTreePanel::patchedText(bool rightSide,
                                      QString* out,
                                      bool* usedFallback,
                                      QString* error) const
{
    return buildSideOutput(rightSide, true, out, usedFallback, error);
}

QString StructuredTreePanel::selectedPath() const
{
    const semantic::DiffNode* node = model_->nodeForIndex(treeView_->currentIndex());
    return node ? node->path : QString();
}

bool StructuredTreePanel::selectNodeByPath(const QString& path)
{
    const QModelIndex idx = model_->indexForPath(path);
    if (!idx.isValid()) return false;
    treeView_->setCurrentIndex(idx);
    treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
    updateSelectionDetails();
    return true;
}
