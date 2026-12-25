#include "structuredtreepanel.h"
#include "apptheme.h"

#include "semanticdiffmodel.h"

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

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

QString formatShortName(textcompare::StructuredFormat format)
{
    switch (format) {
    case textcompare::StructuredFormat::Json: return QStringLiteral("JSON");
    case textcompare::StructuredFormat::Yaml: return QStringLiteral("YAML");
    case textcompare::StructuredFormat::Toml: return QStringLiteral("TOML");
    case textcompare::StructuredFormat::Xml:  return QStringLiteral("XML");
    case textcompare::StructuredFormat::Ini:  return QStringLiteral("INI");
    default: return zh("结构化");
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

    // Compact toolbar row
    auto* toolbar = new QWidget(this);
    toolbar->setObjectName(QStringLiteral("structuredTreeToolbar"));
    auto* tb = new QHBoxLayout(toolbar);
    tb->setContentsMargins(6, 4, 6, 4);
    tb->setSpacing(4);

    formatBadge_ = new QLabel(zh("结构化"), toolbar);
    formatBadge_->setObjectName(QStringLiteral("structuredTreeFormatBadge"));
    formatBadge_->setProperty("statusPill", true);
    tb->addWidget(formatBadge_);

    yamlDocCombo_ = new QComboBox(toolbar);
    yamlDocCombo_->setObjectName(QStringLiteral("structuredYamlDocCombo"));
    yamlDocCombo_->setToolTip(zh("切换多文档 YAML 中的当前文档槽位"));
    yamlDocCombo_->setMinimumWidth(140);
    yamlDocCombo_->setMaximumWidth(260);
    yamlDocCombo_->hide();
    connect(yamlDocCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx >= 0) selectYamlDoc(idx);
    });
    tb->addWidget(yamlDocCombo_);

    summaryLabel_ = new QLabel(zh("未加载"), toolbar);
    summaryLabel_->setObjectName(QStringLiteral("structuredTreeSummary"));
    tb->addWidget(summaryLabel_);

    tb->addSpacing(4);
    const char* filterNames[5] = {"全部", "差异", "仅左", "仅右", "相同"};
    const char* filterObjNames[5] = {
        "structuredFilterAll", "structuredFilterDiff",
        "structuredFilterLeft", "structuredFilterRight", "structuredFilterEqual"
    };
    for (int i = 0; i < 5; ++i) {
        auto* btn = new QToolButton(toolbar);
        btn->setObjectName(QString::fromLatin1(filterObjNames[i]));
        btn->setText(zh(filterNames[i]));
        btn->setCheckable(true);
        btn->setAutoRaise(true);
        btn->setChecked(i == 0);
        connect(btn, &QToolButton::clicked, this, [this, i]() {
            setFilterMode(static_cast<FilterMode>(i));
        });
        filterButtons_[i] = btn;
        tb->addWidget(btn);
    }

    tb->addSpacing(4);
    searchEdit_ = new QLineEdit(toolbar);
    searchEdit_->setObjectName(QStringLiteral("structuredTreeSearch"));
    searchEdit_->setPlaceholderText(zh("筛选路径 / 键 / 值..."));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setMinimumWidth(160);
    searchEdit_->setMaximumWidth(280);
    connect(searchEdit_, &QLineEdit::textChanged, this, [this](const QString&) {
        applyFilterAndSearch();
    });
    tb->addWidget(searchEdit_, 1);

    prevDiffBtn_ = new QToolButton(toolbar);
    prevDiffBtn_->setObjectName(QStringLiteral("structuredPrevDiffBtn"));
    prevDiffBtn_->setText(zh("上一处"));
    prevDiffBtn_->setAutoRaise(true);
    prevDiffBtn_->setToolTip(zh("跳转到上一处语义差异 (F7)"));
    connect(prevDiffBtn_, &QToolButton::clicked, this, [this]() { stepDiff(-1); });
    tb->addWidget(prevDiffBtn_);

    nextDiffBtn_ = new QToolButton(toolbar);
    nextDiffBtn_->setObjectName(QStringLiteral("structuredNextDiffBtn"));
    nextDiffBtn_->setText(zh("下一处"));
    nextDiffBtn_->setAutoRaise(true);
    nextDiffBtn_->setToolTip(zh("跳转到下一处语义差异 (F8)"));
    connect(nextDiffBtn_, &QToolButton::clicked, this, [this]() { stepDiff(1); });
    tb->addWidget(nextDiffBtn_);

    expandDiffBtn_ = new QToolButton(toolbar);
    expandDiffBtn_->setObjectName(QStringLiteral("structuredExpandDiffBtn"));
    expandDiffBtn_->setText(zh("展开差异"));
    expandDiffBtn_->setAutoRaise(true);
    connect(expandDiffBtn_, &QToolButton::clicked, this, &StructuredTreePanel::expandDiffs);
    tb->addWidget(expandDiffBtn_);

    collapseAllBtn_ = new QToolButton(toolbar);
    collapseAllBtn_->setObjectName(QStringLiteral("structuredCollapseAllBtn"));
    collapseAllBtn_->setText(zh("折叠"));
    collapseAllBtn_->setAutoRaise(true);
    connect(collapseAllBtn_, &QToolButton::clicked, this, &StructuredTreePanel::collapseAll);
    tb->addWidget(collapseAllBtn_);

    mergeL2RBtn_ = new QToolButton(toolbar);
    mergeL2RBtn_->setObjectName(QStringLiteral("structuredMergeL2RBtn"));
    mergeL2RBtn_->setText(zh("A→B"));
    mergeL2RBtn_->setAutoRaise(true);
    mergeL2RBtn_->setToolTip(zh("将选中节点或子树（支持多选）从左侧合并到右侧"));
    connect(mergeL2RBtn_, &QToolButton::clicked, this, [this]() { mergeSelected(true); });
    tb->addWidget(mergeL2RBtn_);

    mergeR2LBtn_ = new QToolButton(toolbar);
    mergeR2LBtn_->setObjectName(QStringLiteral("structuredMergeR2LBtn"));
    mergeR2LBtn_->setText(zh("B→A"));
    mergeR2LBtn_->setAutoRaise(true);
    mergeR2LBtn_->setToolTip(zh("将选中节点或子树（支持多选）从右侧合并到左侧"));
    connect(mergeR2LBtn_, &QToolButton::clicked, this, [this]() { mergeSelected(false); });
    tb->addWidget(mergeR2LBtn_);

    undoBtn_ = new QToolButton(toolbar);
    undoBtn_->setObjectName(QStringLiteral("structuredUndoBtn"));
    undoBtn_->setText(zh("撤销"));
    undoBtn_->setAutoRaise(true);
    connect(undoBtn_, &QToolButton::clicked, this, &StructuredTreePanel::undo);
    tb->addWidget(undoBtn_);

    redoBtn_ = new QToolButton(toolbar);
    redoBtn_->setObjectName(QStringLiteral("structuredRedoBtn"));
    redoBtn_->setText(zh("重做"));
    redoBtn_->setAutoRaise(true);
    connect(redoBtn_, &QToolButton::clicked, this, &StructuredTreePanel::redo);
    tb->addWidget(redoBtn_);

    saveLeftBtn_ = new QToolButton(toolbar);
    saveLeftBtn_->setObjectName(QStringLiteral("structuredSaveLeftBtn"));
    saveLeftBtn_->setText(zh("保存左"));
    saveLeftBtn_->setAutoRaise(true);
    connect(saveLeftBtn_, &QToolButton::clicked, this, [this]() { emit saveRequested(false); });
    tb->addWidget(saveLeftBtn_);

    saveRightBtn_ = new QToolButton(toolbar);
    saveRightBtn_->setObjectName(QStringLiteral("structuredSaveRightBtn"));
    saveRightBtn_->setText(zh("保存右"));
    saveRightBtn_->setAutoRaise(true);
    connect(saveRightBtn_, &QToolButton::clicked, this, [this]() { emit saveRequested(true); });
    tb->addWidget(saveRightBtn_);

    backToTextBtn_ = new QToolButton(toolbar);
    backToTextBtn_->setObjectName(QStringLiteral("structuredBackToTextBtn"));
    backToTextBtn_->setText(zh("纯文本"));
    backToTextBtn_->setAutoRaise(true);
    backToTextBtn_->setToolTip(zh("切换回纯文本并排对比视图"));
    connect(backToTextBtn_, &QToolButton::clicked, this, &StructuredTreePanel::switchToTextRequested);
    tb->addWidget(backToTextBtn_);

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
    auto* pathLbl = new QLabel(zh("路径："), pathBar);
    pathEdit_ = new QLineEdit(pathBar);
    pathEdit_->setObjectName(QStringLiteral("structuredSelectedPath"));
    pathEdit_->setReadOnly(true);
    pathEdit_->setPlaceholderText(zh("选中任意节点以查看 JSONPath / XPath（支持 Ctrl/Shift 多选合并）"));
    copyPathBtn_ = new QPushButton(zh("复制路径"), pathBar);
    copyPathBtn_->setObjectName(QStringLiteral("structuredCopyPathBtn"));
    copyPathBtn_->setProperty("compactAction", true);
    connect(copyPathBtn_, &QPushButton::clicked, this, [this]() {
        copyTextToClipboard(pathEdit_->text(), zh("路径"));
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
            label = zh("文档 %1").arg(i + 1);
        }
        const bool hasL = (i < leftYamlSlices_.size());
        const bool hasR = (i < rightYamlSlices_.size());
        if (hasL && !hasR) label += zh(" (仅左)");
        else if (!hasL && hasR) label += zh(" (仅右)");
        yamlDocCombo_->addItem(label);
    }
    yamlDocCombo_->setCurrentIndex(qBound(0, activeYamlDocIdx_, qMax(0, count - 1)));
    yamlDocCombo_->show();
}

void StructuredTreePanel::commitActiveYamlSlot(bool rightSide)
{
    auto& slices = rightSide ? rightYamlSlices_ : leftYamlSlices_;
    const bool anyMulti = (leftYamlMulti_ || rightYamlMulti_);
    if (!anyMulti || format_ != textcompare::StructuredFormat::Yaml || activeYamlDocIdx_ < 0) {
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
    const QString leftSlot = (activeYamlDocIdx_ < leftYamlSlices_.size())
        ? leftYamlSlices_.at(activeYamlDocIdx_).rawText
        : QString();
    const QString rightSlot = (activeYamlDocIdx_ < rightYamlSlices_.size())
        ? rightYamlSlices_.at(activeYamlDocIdx_).rawText
        : QString();
    origLeftText_ = leftSlot;
    origRightText_ = rightSlot;
    undoStack_.clear();
    redoStack_.clear();
    currentDiffIdx_ = -1;
    diffResult_ = semantic::DiffResult();
    diffPaths_.clear();

    const bool okL = leftSlot.trimmed().isEmpty()
        ? (leftDoc_ = semantic::Document{textcompare::StructuredFormat::Yaml, true, QString(),
                                         semantic::Node{semantic::Node::Object}, false, QString(), false}, true)
        : semantic::parseDocument(leftSlot, format_, &leftDoc_);
    const bool okR = rightSlot.trimmed().isEmpty()
        ? (rightDoc_ = semantic::Document{textcompare::StructuredFormat::Yaml, true, QString(),
                                          semantic::Node{semantic::Node::Object}, false, QString(), false}, true)
        : semantic::parseDocument(rightSlot, format_, &rightDoc_);
    origLeftDoc_ = leftDoc_;
    origRightDoc_ = rightDoc_;

    if (!okL || !okR) {
        QString msg;
        if (!okL) msg = zh("左侧文档 %1 解析失败：%2").arg(activeYamlDocIdx_ + 1).arg(leftDoc_.error);
        if (!okR) {
            if (!msg.isEmpty()) msg.append(zh("；"));
            msg.append(zh("右侧文档 %1 解析失败：%2").arg(activeYamlDocIdx_ + 1).arg(rightDoc_.error));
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
    if (index < 0 || index >= count || index == activeYamlDocIdx_) return false;

    if (leftDirty_) commitActiveYamlSlot(false);
    if (rightDirty_) commitActiveYamlSlot(true);
    activeYamlDocIdx_ = index;
    if (yamlDocCombo_ && yamlDocCombo_->currentIndex() != index) {
        QSignalBlocker b(yamlDocCombo_);
        yamlDocCombo_->setCurrentIndex(index);
    }
    const bool ok = loadActiveYamlSlot();
    emit statusMessage(zh("已切换到 YAML %1 / %2").arg(index + 1).arg(count));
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
        errorBanner_->setText(zh("当前文件不是支持的 JSON / YAML / TOML / XML / INI 结构化格式，请在高级规则中手动指定格式或切回纯文本视图。"));
        errorBanner_->show();
        formatBadge_->setText(zh("不支持"));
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
        if (!okL) msg = zh("左侧解析失败：") + leftDoc_.error;
        if (!okR) {
            if (!msg.isEmpty()) msg.append(zh("；"));
            msg.append(zh("右侧解析失败：") + rightDoc_.error);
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
        if (error) *error = zh("当前文档未完成结构化解析。");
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

void StructuredTreePanel::rebuildDiff(bool expandDiffNodes)
{
    const QString prevPath = selectedPath();
    diffResult_ = semantic::diffDocuments(leftDoc_, rightDoc_);
    diffPaths_.clear();
    if (diffResult_.ok) {
        semantic::collectDiffPaths(diffResult_.root, &diffPaths_);
    }
    model_->setSource(&diffResult_, filterMode_, searchEdit_->text());
    if (expandDiffNodes) {
        expandDiffs();
    } else if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
    if (!prevPath.isEmpty()) {
        const QModelIndex idx = model_->indexForPath(prevPath);
        if (idx.isValid()) treeView_->setCurrentIndex(idx);
    }
    if (!diffPaths_.isEmpty()) {
        currentDiffIdx_ = qBound(0, currentDiffIdx_, diffPaths_.size() - 1);
    } else {
        currentDiffIdx_ = -1;
    }
    updateSummaryAndButtons();
    updateSelectionDetails();
}

void StructuredTreePanel::applyFilterAndSearch()
{
    model_->setSource(&diffResult_, filterMode_, searchEdit_->text());
    constexpr int kMaxAutoExpand = 2000;
    int nodeCount = 0;
    std::function<void(const QModelIndex&)> countNodes = [&](const QModelIndex& parent) {
        if (nodeCount > kMaxAutoExpand) return;
        const int rows = model_->rowCount(parent);
        for (int r = 0; r < rows && nodeCount <= kMaxAutoExpand; ++r) {
            ++nodeCount;
            countNodes(model_->index(r, 0, parent));
        }
    };
    countNodes(QModelIndex());
    if ((!searchEdit_->text().trimmed().isEmpty() || filterMode_ != FilterAll)
        && nodeCount <= kMaxAutoExpand) {
        treeView_->expandAll();
    } else {
        expandDiffs();
    }
    updateSelectionDetails();
}

void StructuredTreePanel::setFilterMode(FilterMode mode)
{
    filterMode_ = mode;
    for (int i = 0; i < 5; ++i) {
        if (filterButtons_[i]) filterButtons_[i]->setChecked(i == static_cast<int>(mode));
    }
    applyFilterAndSearch();
}

void StructuredTreePanel::stepDiff(int delta)
{
    if (diffPaths_.isEmpty()) {
        emit statusMessage(zh("当前没有语义差异可跳转。"));
        return;
    }
    if (currentDiffIdx_ < 0) {
        currentDiffIdx_ = delta >= 0 ? 0 : (diffPaths_.size() - 1);
    } else {
        currentDiffIdx_ = (currentDiffIdx_ + delta + diffPaths_.size()) % diffPaths_.size();
    }
    const auto& steps = diffPaths_.at(currentDiffIdx_);
    QModelIndex idx = model_->indexForSteps(steps);
    if (!idx.isValid() && filterMode_ != FilterAll) {
        setFilterMode(FilterAll);
        idx = model_->indexForSteps(steps);
    }
    if (idx.isValid()) {
        QModelIndex p = idx.parent();
        while (p.isValid()) {
            treeView_->expand(p);
            p = p.parent();
        }
        treeView_->setCurrentIndex(idx);
        treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
        emit statusMessage(zh("差异 %1 / %2：%3")
                               .arg(currentDiffIdx_ + 1)
                               .arg(diffPaths_.size())
                               .arg(selectedPath()));
    }
}

void StructuredTreePanel::expandDiffs()
{
    treeView_->collapseAll();
    QVector<QModelIndex> toExpand;
    model_->collectDiffExpandIndexes(&toExpand);
    for (const QModelIndex& idx : toExpand) {
        treeView_->expand(idx);
    }
    if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
}

void StructuredTreePanel::collapseAll()
{
    treeView_->collapseAll();
    if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
}

bool StructuredTreePanel::mergeSelected(bool leftToRight)
{
    if (!diffResult_.ok) return false;
    QVector<QVector<semantic::PathStep>> selectedSteps;
    QString firstPath;
    const QModelIndexList rows = treeView_->selectionModel()->selectedRows(0);
    for (const QModelIndex& idx : rows) {
        const semantic::DiffNode* n = model_->nodeForIndex(idx);
        if (n) {
            selectedSteps.append(n->steps);
            if (firstPath.isEmpty()) firstPath = n->path;
        }
    }
    if (selectedSteps.isEmpty()) {
        const semantic::DiffNode* cur = model_->nodeForIndex(treeView_->currentIndex());
        if (cur) {
            selectedSteps.append(cur->steps);
            firstPath = cur->path;
        }
    }
    if (selectedSteps.isEmpty()) {
        emit statusMessage(zh("请先在语义树中选中要合并的节点。"));
        return false;
    }

    semantic::Document& target = leftToRight ? rightDoc_ : leftDoc_;
    const semantic::Document& source = leftToRight ? leftDoc_ : rightDoc_;

    QVector<QVector<semantic::PathStep>> ordered;
    semantic::sortMergeStepsSafe(selectedSteps, target, source, &ordered);

    HistoryBatch batch;
    batch.prevLeftDirty = leftDirty_;
    batch.prevRightDirty = rightDirty_;

    QString lastErr;
    int applied = 0;
    for (const auto& steps : ordered) {
        PatchOp op;
        op.onRightSide = leftToRight;
        op.steps = steps;
        semantic::captureNodeAtSteps(target, steps, &op.beforeSnap);
        semantic::CapturedNode srcSnap;
        semantic::captureNodeAtSteps(source, steps, &srcSnap);
        if (op.beforeSnap.existed && !srcSnap.existed) op.kind = PatchOp::Delete;
        else if (!op.beforeSnap.existed && srcSnap.existed) op.kind = PatchOp::Insert;
        else op.kind = PatchOp::Replace;
        if (!semantic::applySubtreeMerge(&target, source, steps, &lastErr)) {
            // Roll back partial batch so state stays atomic
            for (int r = batch.ops.size() - 1; r >= 0; --r) {
                const PatchOp& rop = batch.ops.at(r);
                const bool replaceInPlace = (rop.kind == PatchOp::Replace);
                semantic::applyCapturedNode(&target, rop.steps, rop.beforeSnap, replaceInPlace);
            }
            emit statusMessage(zh("节点合并失败：") + lastErr);
            return false;
        }
        if (op.kind != PatchOp::Delete) {
            semantic::captureNodeAtSteps(target, steps, &op.afterSnap);
        } else {
            op.afterSnap.existed = false;
        }
        batch.ops.append(std::move(op));
        ++applied;
    }

    if (leftToRight) rightDirty_ = true;
    else leftDirty_ = true;
    batch.nextLeftDirty = leftDirty_;
    batch.nextRightDirty = rightDirty_;
    undoStack_.append(std::move(batch));
    if (undoStack_.size() > kMaxUndoBatches) undoStack_.removeFirst();
    redoStack_.clear();

    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    const QString label = applied > 1
        ? zh("%1 个节点").arg(applied)
        : firstPath;
    emit statusMessage(zh("已将 %1 从%2合并到%3（可点击“撤销”还原，点击“%4”写入磁盘）。")
                           .arg(label)
                           .arg(leftToRight ? zh("左侧") : zh("右侧"))
                           .arg(leftToRight ? zh("右侧") : zh("左侧"))
                           .arg(leftToRight ? zh("保存右") : zh("保存左")));
    return true;
}

void StructuredTreePanel::undo()
{
    if (undoStack_.isEmpty()) return;
    HistoryBatch batch = undoStack_.takeLast();
    for (int i = batch.ops.size() - 1; i >= 0; --i) {
        const PatchOp& op = batch.ops.at(i);
        semantic::Document& target = op.onRightSide ? rightDoc_ : leftDoc_;
        const bool replaceInPlace = (op.kind == PatchOp::Replace);
        semantic::applyCapturedNode(&target, op.steps, op.beforeSnap, replaceInPlace);
    }
    leftDirty_ = batch.prevLeftDirty;
    rightDirty_ = batch.prevRightDirty;
    redoStack_.append(std::move(batch));
    if (redoStack_.size() > kMaxUndoBatches) redoStack_.removeFirst();
    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    emit statusMessage(zh("已撤销上一步语义合并操作。"));
}

void StructuredTreePanel::redo()
{
    if (redoStack_.isEmpty()) return;
    HistoryBatch batch = redoStack_.takeLast();
    for (const PatchOp& op : batch.ops) {
        semantic::Document& target = op.onRightSide ? rightDoc_ : leftDoc_;
        const bool replaceInPlace = (op.kind == PatchOp::Replace);
        const semantic::CapturedNode emptySnap;
        const semantic::CapturedNode& targetSnap = (op.kind == PatchOp::Delete) ? emptySnap : op.afterSnap;
        semantic::applyCapturedNode(&target, op.steps, targetSnap, replaceInPlace);
    }
    leftDirty_ = batch.nextLeftDirty;
    rightDirty_ = batch.nextRightDirty;
    undoStack_.append(std::move(batch));
    if (undoStack_.size() > kMaxUndoBatches) undoStack_.removeFirst();
    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    emit statusMessage(zh("已重做语义合并操作。"));
}

void StructuredTreePanel::updateSummaryAndButtons()
{
    const bool ok = diffResult_.ok;
    if (ok) {
        if (diffResult_.totalLeafDiffs == 0) {
            summaryLabel_->setText(zh("语义完全相同"));
        } else {
            summaryLabel_->setText(
                zh("差异 %1 · 修改 %2 · 仅左 %3 · 仅右 %4")
                    .arg(diffResult_.totalLeafDiffs)
                    .arg(diffResult_.modifiedCount)
                    .arg(diffResult_.leftOnlyCount)
                    .arg(diffResult_.rightOnlyCount));
        }
    } else {
        summaryLabel_->setText(zh("未能解析"));
    }
    const bool hasDiff = ok && !diffPaths_.isEmpty();
    prevDiffBtn_->setEnabled(hasDiff);
    nextDiffBtn_->setEnabled(hasDiff);
    expandDiffBtn_->setEnabled(ok);
    collapseAllBtn_->setEnabled(ok);
    undoBtn_->setEnabled(!undoStack_.isEmpty());
    redoBtn_->setEnabled(!redoStack_.isEmpty());
    saveLeftBtn_->setEnabled(ok && leftDirty_);
    saveRightBtn_->setEnabled(ok && rightDirty_);
    updateSelectionDetails();
}

void StructuredTreePanel::updateSelectionDetails()
{
    const int selCount = treeView_->selectionModel()
        ? treeView_->selectionModel()->selectedRows(0).size() : 0;
    const semantic::DiffNode* node = model_->nodeForIndex(treeView_->currentIndex());
    const bool hasNode = ((node != nullptr || selCount > 0) && diffResult_.ok);
    mergeL2RBtn_->setEnabled(hasNode);
    mergeR2LBtn_->setEnabled(hasNode);
    if (selCount > 1) {
        pathEdit_->setText(zh("已选中 %1 个节点").arg(selCount));
    } else {
        pathEdit_->setText(node ? node->path : QString());
    }
    copyPathBtn_->setEnabled(node != nullptr && !node->path.isEmpty());
}

void StructuredTreePanel::copyTextToClipboard(const QString& value, const QString& label)
{
    if (value.isEmpty()) return;
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(value);
        emit statusMessage(zh("已复制%1：%2").arg(label, value.left(80)));
    }
}

void StructuredTreePanel::showContextMenu(const QPoint& pos)
{
    const QModelIndex idx = treeView_->indexAt(pos);
    if (!idx.isValid()) return;
    if (!treeView_->selectionModel()->isRowSelected(idx.row(), idx.parent())) {
        treeView_->setCurrentIndex(idx);
    }
    const semantic::DiffNode* node = model_->nodeForIndex(idx);
    if (!node) return;
    const int selCount = treeView_->selectionModel()->selectedRows(0).size();

    QMenu menu(this);
    QAction* actL2R = menu.addAction(selCount > 1
        ? zh("将选中的 %1 个节点合并到右侧 (A→B)").arg(selCount)
        : zh("将当前节点/子树合并到右侧 (A→B)"));
    actL2R->setEnabled(diffResult_.ok);
    connect(actL2R, &QAction::triggered, this, [this]() { mergeSelected(true); });

    QAction* actR2L = menu.addAction(selCount > 1
        ? zh("将选中的 %1 个节点合并到左侧 (B→A)").arg(selCount)
        : zh("将当前节点/子树合并到左侧 (B→A)"));
    actR2L->setEnabled(diffResult_.ok);
    connect(actR2L, &QAction::triggered, this, [this]() { mergeSelected(false); });

    menu.addSeparator();
    QAction* actCopyPath = menu.addAction(zh("复制路径 (JSONPath / XPath)"));
    connect(actCopyPath, &QAction::triggered, this, [this, path = node->path]() {
        copyTextToClipboard(path, zh("路径"));
    });
    QAction* actCopyL = menu.addAction(zh("复制左侧值"));
    actCopyL->setEnabled(!node->leftValue.isEmpty());
    connect(actCopyL, &QAction::triggered, this, [this, v = node->leftValue]() {
        copyTextToClipboard(v, zh("左侧值"));
    });
    QAction* actCopyR = menu.addAction(zh("复制右侧值"));
    actCopyR->setEnabled(!node->rightValue.isEmpty());
    connect(actCopyR, &QAction::triggered, this, [this, v = node->rightValue]() {
        copyTextToClipboard(v, zh("右侧值"));
    });
    menu.addSeparator();
    QAction* actExpDiff = menu.addAction(zh("展开所有差异节点"));
    connect(actExpDiff, &QAction::triggered, this, &StructuredTreePanel::expandDiffs);
    QAction* actExpAll = menu.addAction(zh("全部展开"));
    connect(actExpAll, &QAction::triggered, treeView_, &QTreeView::expandAll);
    QAction* actCol = menu.addAction(zh("全部折叠"));
    connect(actCol, &QAction::triggered, this, &StructuredTreePanel::collapseAll);

    menu.exec(treeView_->viewport()->mapToGlobal(pos));
}
