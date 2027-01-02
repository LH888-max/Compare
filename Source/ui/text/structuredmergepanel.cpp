#include "structuredmergepanel.h"
#include "structuredmergemodel.h"
#include "apptheme_tokens.h"
#include "responsivecommandbar.h"
#include "smoothscroll.h"
#include "i18n.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QShowEvent>
#include <QStyle>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace {

constexpr int kMaxMergeUndoSteps = 60;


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

StructuredMergePanel::StructuredMergePanel(QWidget* parent)
    : QWidget(parent)
    , model_(new StructuredMergeModel(this))
{
    setObjectName(QStringLiteral("structuredMergePanel"));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto* toolbar = new ResponsiveCommandBar(QStringLiteral("structuredMergeToolbar"), this);
    toolbar->setProperty("responsiveWideWidth", 980);
    toolbar->setProperty("responsiveCompactWidth", 720);

    formatBadge_ = new QLabel(i18n::tr("结构化合并"), toolbar);
    formatBadge_->setObjectName(QStringLiteral("structuredMergeFormatBadge"));
    formatBadge_->setProperty("role", QStringLiteral("keyCap"));
    toolbar->addWidget(formatBadge_);

    summaryLabel_ = new QLabel(i18n::tr("未加载"), toolbar);
    summaryLabel_->setObjectName(QStringLiteral("structuredMergeSummary"));
    summaryLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    summaryLabel_->setMinimumWidth(64);
    toolbar->addAuxiliaryWidget(summaryLabel_, ResponsiveCommandBar::WideOnly);

    const char* filterNames[5] = {i18n::trNoop("全部"), i18n::trNoop("冲突"), i18n::trNoop("变更"), i18n::trNoop("自动"), i18n::trNoop("已解")};
    const char* filterObjNames[5] = {
        "structuredMergeFilterAll", "structuredMergeFilterConflict",
        "structuredMergeFilterChanged", "structuredMergeFilterAuto",
        "structuredMergeFilterResolved"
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
    searchEdit_->setObjectName(QStringLiteral("structuredMergeSearch"));
    searchEdit_->setPlaceholderText(i18n::tr("筛选路径 / 键 / 值..."));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setMinimumWidth(110);
    searchEdit_->setMaximumWidth(240);
    connect(searchEdit_, &QLineEdit::textChanged, this, [this](const QString&) {
        refreshModel(true);
    });
    toolbar->addWidget(searchEdit_, 1);

    auto makeBtn = [&](const char* obj, const char* label, const char* tip, ResponsiveCommandBar::Priority prio) {
        auto* b = new QToolButton(toolbar);
        b->setObjectName(QString::fromLatin1(obj));
        b->setText(i18n::tr(label));
        b->setToolTip(i18n::tr(tip));
        b->setAutoRaise(true);
        toolbar->addButton(b, prio);
        return b;
    };

    prevConflictBtn_ = makeBtn("structuredMergePrevBtn", i18n::trNoop("上一冲突"), i18n::trNoop("跳转到上一处语义冲突 (F7)"), ResponsiveCommandBar::Essential);
    nextConflictBtn_ = makeBtn("structuredMergeNextBtn", i18n::trNoop("下一冲突"), i18n::trNoop("跳转到下一处语义冲突 (F8)"), ResponsiveCommandBar::Essential);
    useLeftBtn_      = makeBtn("structuredMergeUseLeftBtn", i18n::trNoop("采左"), i18n::trNoop("对选中节点或子树采用左侧 (L)"), ResponsiveCommandBar::Secondary);
    useBaseBtn_      = makeBtn("structuredMergeUseBaseBtn", i18n::trNoop("采基准"), i18n::trNoop("对选中节点或子树采用基准 (B)"), ResponsiveCommandBar::Secondary);
    useRightBtn_     = makeBtn("structuredMergeUseRightBtn", i18n::trNoop("采右"), i18n::trNoop("对选中节点或子树采用右侧 (R)"), ResponsiveCommandBar::Secondary);
    useBothBtn_      = makeBtn("structuredMergeUseBothBtn", i18n::trNoop("左+右"), i18n::trNoop("合并选中冲突节点（先左后右）"), ResponsiveCommandBar::Secondary);
    useBothRightBtn_ = makeBtn("structuredMergeUseBothRightBtn", i18n::trNoop("右+左"), i18n::trNoop("合并选中冲突节点（先右后左）"), ResponsiveCommandBar::Secondary);

    resolveAllBtn_ = new QToolButton(toolbar);
    resolveAllBtn_->setObjectName(QStringLiteral("structuredMergeResolveAllBtn"));
    resolveAllBtn_->setText(i18n::tr("批量解决"));
    resolveAllBtn_->setAutoRaise(true);
    resolveAllBtn_->setPopupMode(QToolButton::InstantPopup);
    auto* batchMenu = new QMenu(resolveAllBtn_);
    connect(batchMenu->addAction(i18n::tr("全部冲突采用左侧 (L)")), &QAction::triggered, this, [this]() {
        applyChoiceToAllConflicts(semantic::MergeChoice::Left);
    });
    connect(batchMenu->addAction(i18n::tr("全部冲突采用右侧 (R)")), &QAction::triggered, this, [this]() {
        applyChoiceToAllConflicts(semantic::MergeChoice::Right);
    });
    connect(batchMenu->addAction(i18n::tr("全部冲突采用基准 (B)")), &QAction::triggered, this, [this]() {
        applyChoiceToAllConflicts(semantic::MergeChoice::Base);
    });
    resolveAllBtn_->setMenu(batchMenu);
    toolbar->addButton(resolveAllBtn_, ResponsiveCommandBar::Secondary);

    undoBtn_       = makeBtn("structuredMergeUndoBtn", i18n::trNoop("撤销"), i18n::trNoop("撤销上一步树节点采纳"), ResponsiveCommandBar::Secondary);
    redoBtn_       = makeBtn("structuredMergeRedoBtn", i18n::trNoop("重做"), i18n::trNoop("重做树节点采纳"), ResponsiveCommandBar::Secondary);
    backToTextBtn_ = makeBtn("structuredMergeBackToTextBtn", i18n::trNoop("纯文本"), i18n::trNoop("切换回三方纯文本合并视图"), ResponsiveCommandBar::Essential);

    connect(prevConflictBtn_, &QToolButton::clicked, this, [this]() { stepConflict(-1); });
    connect(nextConflictBtn_, &QToolButton::clicked, this, [this]() { stepConflict(1); });
    connect(useLeftBtn_,      &QToolButton::clicked, this, [this]() { applyChoiceToSelected(semantic::MergeChoice::Left); });
    connect(useBaseBtn_,      &QToolButton::clicked, this, [this]() { applyChoiceToSelected(semantic::MergeChoice::Base); });
    connect(useRightBtn_,     &QToolButton::clicked, this, [this]() { applyChoiceToSelected(semantic::MergeChoice::Right); });
    connect(useBothBtn_,      &QToolButton::clicked, this, [this]() { applyChoiceToSelected(semantic::MergeChoice::BothLeftFirst); });
    connect(useBothRightBtn_, &QToolButton::clicked, this, [this]() { applyChoiceToSelected(semantic::MergeChoice::BothRightFirst); });
    connect(undoBtn_,         &QToolButton::clicked, this, &StructuredMergePanel::undo);
    connect(redoBtn_,         &QToolButton::clicked, this, &StructuredMergePanel::redo);
    connect(backToTextBtn_,   &QToolButton::clicked, this, &StructuredMergePanel::switchToTextRequested);

    rootLayout->addWidget(toolbar);

    errorBanner_ = new QLabel(this);
    errorBanner_->setObjectName(QStringLiteral("structuredMergeError"));
    errorBanner_->setWordWrap(true);
    errorBanner_->setContentsMargins(10, 6, 10, 6);
    errorBanner_->hide();
    rootLayout->addWidget(errorBanner_);

    treeView_ = new QTreeView(this);
    treeView_->setObjectName(QStringLiteral("structuredMergeTree"));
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
    treeView_->header()->setSectionResizeMode(4, QHeaderView::Stretch);
    treeView_->header()->setSectionResizeMode(5, QHeaderView::Stretch);
    treeView_->setColumnWidth(0, 260);
    treeView_->setColumnWidth(1, 88);
    connect(treeView_, &QWidget::customContextMenuRequested, this, &StructuredMergePanel::showContextMenu);
    connect(treeView_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this](const QItemSelection&, const QItemSelection&) { updateSelectionDetails(); });
    connect(treeView_->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, [this](const QModelIndex&, const QModelIndex&) { updateSelectionDetails(); });
    rootLayout->addWidget(treeView_, 1);

    auto* pathBar = new QWidget(this);
    pathBar->setObjectName(QStringLiteral("structuredMergePathBar"));
    auto* pb = new QHBoxLayout(pathBar);
    pb->setContentsMargins(8, 3, 8, 3);
    pb->setSpacing(6);
    pb->addWidget(new QLabel(i18n::tr("路径："), pathBar));
    pathEdit_ = new QLineEdit(pathBar);
    pathEdit_->setObjectName(QStringLiteral("structuredMergeSelectedPath"));
    pathEdit_->setReadOnly(true);
    pathEdit_->setPlaceholderText(i18n::tr("选中节点以查看路径与冲突详情（支持 Ctrl/Shift 多选批量采纳）"));
    pb->addWidget(pathEdit_, 1);

    reasonLabel_ = new QLabel(pathBar);
    reasonLabel_->setObjectName(QStringLiteral("structuredMergeReasonLabel"));
    reasonLabel_->hide();
    pb->addWidget(reasonLabel_);

    copyPathBtn_ = new QPushButton(i18n::tr("复制路径"), pathBar);
    copyPathBtn_->setObjectName(QStringLiteral("structuredMergeCopyPathBtn"));
    copyPathBtn_->setProperty("compactAction", true);
    connect(copyPathBtn_, &QPushButton::clicked, this, [this]() {
        if (!pathEdit_->text().isEmpty()) {
            QApplication::clipboard()->setText(pathEdit_->text());
            emit statusMessage(i18n::tr("已复制节点路径：") + pathEdit_->text());
        }
    });
    pb->addWidget(copyPathBtn_);
    rootLayout->addWidget(pathBar);

    applyThemePalette();
    updateSummaryAndButtons();
}

StructuredMergePanel::~StructuredMergePanel()
{
    if (treeView_) {
        if (treeView_->selectionModel()) {
            treeView_->selectionModel()->disconnect(this);
        }
        treeView_->setModel(nullptr);
    }
}

void StructuredMergePanel::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    applyThemePalette();
}

void StructuredMergePanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        applyThemePalette();
    }
}

void StructuredMergePanel::applyThemePalette()
{
    if (!model_ || !errorBanner_) return;
    model_->setDarkMode(apptheme::isAppDarkPalette());
    errorBanner_->setProperty("role", QStringLiteral("dangerBanner"));
    errorBanner_->style()->unpolish(errorBanner_);
    errorBanner_->style()->polish(errorBanner_);
}

bool StructuredMergePanel::loadFiles(const QString& basePath,
                                     const QString& leftPath,
                                     const QString& rightPath,
                                     textcompare::StructuredFormat format)
{
    semantic::StructuredMergeOptions opts;
    opts.format = format;
    const semantic::StructuredMergeResult res = semantic::mergeFilesThreeWay(basePath, leftPath, rightPath, opts);
    applyLoadedResult(res);
    return result_.ok;
}

bool StructuredMergePanel::loadTexts(const QString& baseText,
                                     const QString& leftText,
                                     const QString& rightText,
                                     textcompare::StructuredFormat format)
{
    semantic::StructuredMergeOptions opts;
    opts.format = format;
    const semantic::StructuredMergeResult res = semantic::mergeDocumentsThreeWay(baseText, leftText, rightText, opts);
    applyLoadedResult(res);
    return result_.ok;
}

void StructuredMergePanel::applyLoadedResult(const semantic::StructuredMergeResult& res)
{
    const QString prevPath = selectedPath();
    model_->setSource(nullptr, filterMode_, searchEdit_->text());
    result_ = res;
    undoStack_.clear();
    redoStack_.clear();
    currentConflictIdx_ = -1;
    conflictPaths_.clear();

    if (!result_.ok) {
        formatBadge_->setText(i18n::tr("不支持"));
        errorBanner_->setText(result_.error.isEmpty() ? i18n::tr("结构化三方合并加载失败。") : result_.error);
        errorBanner_->show();
        updateSummaryAndButtons();
        return;
    }

    formatBadge_->setText(formatShortName(result_.format));
    errorBanner_->hide();
    semantic::collectMergeConflictPaths(result_.root, &conflictPaths_);
    refreshModel(true, prevPath);
    if (!conflictPaths_.isEmpty()) {
        stepConflict(1);
    }
    emit mergedTextChanged(result_.mergedText, result_.conflictCount);
}

void StructuredMergePanel::clear()
{
    model_->setSource(nullptr, filterMode_, QString());
    result_ = semantic::StructuredMergeResult();
    conflictPaths_.clear();
    currentConflictIdx_ = -1;
    undoStack_.clear();
    redoStack_.clear();
    errorBanner_->hide();
    pathEdit_->clear();
    reasonLabel_->hide();
    updateSummaryAndButtons();
}

void StructuredMergePanel::refreshModel(bool expandChanges, const QString& restorePath)
{
    const QString prevPath = restorePath.isEmpty() ? selectedPath() : restorePath;
    conflictPaths_.clear();
    if (result_.ok) {
        semantic::collectMergeConflictPaths(result_.root, &conflictPaths_);
    }
    model_->setSource(result_.ok ? &result_ : nullptr, filterMode_, searchEdit_->text());
    if (expandChanges) {
        expandChanged();
    } else if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
    if (!prevPath.isEmpty()) {
        const QModelIndex idx = model_->indexForPath(prevPath);
        if (idx.isValid()) treeView_->setCurrentIndex(idx);
    }
    if (!conflictPaths_.isEmpty()) {
        currentConflictIdx_ = qBound(0, currentConflictIdx_, conflictPaths_.size() - 1);
    } else {
        currentConflictIdx_ = -1;
    }
    updateSummaryAndButtons();
    updateSelectionDetails();
}

void StructuredMergePanel::setFilterMode(FilterMode mode)
{
    filterMode_ = mode;
    for (int i = 0; i < 5; ++i) {
        if (filterButtons_[i]) filterButtons_[i]->setChecked(i == static_cast<int>(mode));
    }
    refreshModel(true);
}

void StructuredMergePanel::pushUndoSnapshot(const QString& label)
{
    undoStack_.append({result_.root, label});
    if (undoStack_.size() > kMaxMergeUndoSteps) undoStack_.removeFirst();
    redoStack_.clear();
}

bool StructuredMergePanel::applyChoiceToSelected(semantic::MergeChoice choice)
{
    if (!result_.ok) return false;
    QStringList paths;
    const QModelIndexList rows = treeView_->selectionModel()->selectedRows(0);
    for (const QModelIndex& idx : rows) {
        if (const semantic::MergeNode* n = model_->nodeForIndex(idx)) {
            paths.append(n->path);
        }
    }
    if (paths.isEmpty()) {
        if (const semantic::MergeNode* cur = model_->nodeForIndex(treeView_->currentIndex())) {
            paths.append(cur->path);
        }
    }
    if (paths.isEmpty()) {
        emit statusMessage(i18n::tr("请先在树形合并视图中选中节点。"));
        return false;
    }

    const QString prevPath = selectedPath();
    semantic::MergeNode backupRoot = result_.root;
    QString err;
    for (const QString& p : paths) {
        if (!semantic::setMergeNodeChoice(&result_, p, choice, &err)) {
            model_->setSource(nullptr, filterMode_, searchEdit_->text());
            result_.root = std::move(backupRoot);
            semantic::rebuildMergedOutput(&result_);
            refreshModel(true, prevPath);
            emit statusMessage(i18n::tr("节点采纳失败：") + err);
            return false;
        }
    }
    undoStack_.append({std::move(backupRoot), semantic::mergeChoiceLabel(choice)});
    if (undoStack_.size() > kMaxMergeUndoSteps) undoStack_.removeFirst();
    redoStack_.clear();
    refreshModel(true, prevPath);
    emit mergedTextChanged(result_.mergedText, result_.conflictCount);
    emit statusMessage(i18n::tr("已对 %1 个节点应用“%2”（剩余 %3 处冲突）。")
                           .arg(paths.size())
                           .arg(semantic::mergeChoiceLabel(choice))
                           .arg(result_.conflictCount));
    return true;
}

bool StructuredMergePanel::applyChoiceToAllConflicts(semantic::MergeChoice choice)
{
    if (!result_.ok || result_.conflictCount == 0) return false;
    const QString prevPath = selectedPath();
    semantic::MergeNode backupRoot = result_.root;
    QString err;
    if (!semantic::applyChoiceToAllConflicts(&result_, choice, &err)) {
        model_->setSource(nullptr, filterMode_, searchEdit_->text());
        result_.root = std::move(backupRoot);
        semantic::rebuildMergedOutput(&result_);
        refreshModel(true, prevPath);
        emit statusMessage(i18n::tr("批量解决失败：") + err);
        return false;
    }
    undoStack_.append({std::move(backupRoot), i18n::tr("批量·") + semantic::mergeChoiceLabel(choice)});
    if (undoStack_.size() > kMaxMergeUndoSteps) undoStack_.removeFirst();
    redoStack_.clear();
    refreshModel(true, prevPath);
    emit mergedTextChanged(result_.mergedText, result_.conflictCount);
    emit statusMessage(i18n::tr("已将全部语义冲突解决为“%1”，可保存结果。").arg(semantic::mergeChoiceLabel(choice)));
    return true;
}

void StructuredMergePanel::stepConflict(int delta)
{
    if (conflictPaths_.isEmpty()) {
        emit statusMessage(i18n::tr("当前没有待解决的语义冲突。"));
        return;
    }
    if (currentConflictIdx_ < 0) {
        currentConflictIdx_ = delta >= 0 ? 0 : (conflictPaths_.size() - 1);
    } else {
        currentConflictIdx_ = (currentConflictIdx_ + delta + conflictPaths_.size()) % conflictPaths_.size();
    }
    const QString path = conflictPaths_.at(currentConflictIdx_);
    QModelIndex idx = model_->indexForPath(path);
    if (!idx.isValid() && filterMode_ != FilterAll) {
        setFilterMode(FilterAll);
        idx = model_->indexForPath(path);
    }
    if (idx.isValid()) {
        QModelIndex p = idx.parent();
        while (p.isValid()) {
            treeView_->expand(p);
            p = p.parent();
        }
        treeView_->setCurrentIndex(idx);
        treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
        emit statusMessage(i18n::tr("语义冲突 %1 / %2：%3")
                               .arg(currentConflictIdx_ + 1)
                               .arg(conflictPaths_.size())
                               .arg(path));
    }
}

void StructuredMergePanel::expandChanged()
{
    treeView_->collapseAll();
    QVector<QModelIndex> toExpand;
    model_->collectChangedExpandIndexes(&toExpand);
    for (const QModelIndex& idx : toExpand) {
        treeView_->expand(idx);
    }
    if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
}

void StructuredMergePanel::collapseAll()
{
    treeView_->collapseAll();
    if (model_->rowCount() > 0) {
        treeView_->expand(model_->index(0, 0));
    }
}

void StructuredMergePanel::undo()
{
    if (undoStack_.isEmpty()) return;
    const QString prevPath = selectedPath();
    model_->setSource(nullptr, filterMode_, searchEdit_->text());
    HistorySnapshot snap = undoStack_.takeLast();
    redoStack_.append({std::move(result_.root), snap.label});
    result_.root = std::move(snap.rootCopy);
    semantic::rebuildMergedOutput(&result_);
    refreshModel(true, prevPath);
    emit mergedTextChanged(result_.mergedText, result_.conflictCount);
    emit statusMessage(i18n::tr("已撤销节点采纳（剩余 %1 处冲突）。").arg(result_.conflictCount));
}

void StructuredMergePanel::redo()
{
    if (redoStack_.isEmpty()) return;
    const QString prevPath = selectedPath();
    model_->setSource(nullptr, filterMode_, searchEdit_->text());
    HistorySnapshot snap = redoStack_.takeLast();
    undoStack_.append({std::move(result_.root), snap.label});
    result_.root = std::move(snap.rootCopy);
    semantic::rebuildMergedOutput(&result_);
    refreshModel(true, prevPath);
    emit mergedTextChanged(result_.mergedText, result_.conflictCount);
    emit statusMessage(i18n::tr("已重做节点采纳（剩余 %1 处冲突）。").arg(result_.conflictCount));
}

QString StructuredMergePanel::selectedPath() const
{
    const semantic::MergeNode* n = model_->nodeForIndex(treeView_->currentIndex());
    return n ? n->path : QString();
}

bool StructuredMergePanel::selectNodeByPath(const QString& path)
{
    const QModelIndex idx = model_->indexForPath(path);
    if (!idx.isValid()) return false;
    QModelIndex p = idx.parent();
    while (p.isValid()) {
        treeView_->expand(p);
        p = p.parent();
    }
    treeView_->setCurrentIndex(idx);
    treeView_->scrollTo(idx, QAbstractItemView::PositionAtCenter);
    updateSelectionDetails();
    return true;
}

void StructuredMergePanel::updateSummaryAndButtons()
{
    if (!result_.ok) {
        summaryLabel_->setText(i18n::tr("未加载"));
    } else {
        const int autoCount = result_.autoLeftCount + result_.autoRightCount + result_.autoBothSameCount;
        summaryLabel_->setText(i18n::tr("自动 %1 · 冲突 %2 · 已解 %3")
                                   .arg(autoCount)
                                   .arg(result_.conflictCount)
                                   .arg(result_.resolvedCount));
    }
    const bool loaded = result_.ok;
    const bool hasSel = loaded && treeView_->currentIndex().isValid();
    prevConflictBtn_->setEnabled(loaded && !conflictPaths_.isEmpty());
    nextConflictBtn_->setEnabled(loaded && !conflictPaths_.isEmpty());
    useBaseBtn_->setEnabled(hasSel && result_.hasBase);
    useLeftBtn_->setEnabled(hasSel);
    useRightBtn_->setEnabled(hasSel);
    useBothBtn_->setEnabled(hasSel);
    useBothRightBtn_->setEnabled(hasSel);
    resolveAllBtn_->setEnabled(loaded && result_.conflictCount > 0);
    undoBtn_->setEnabled(!undoStack_.isEmpty());
    redoBtn_->setEnabled(!redoStack_.isEmpty());
}

void StructuredMergePanel::updateSelectionDetails()
{
    if (!model_ || !treeView_ || !pathEdit_ || !reasonLabel_) return;
    const semantic::MergeNode* n = model_->nodeForIndex(treeView_->currentIndex());
    pathEdit_->setText(n ? n->path : QString());
    if (n && !n->conflictReason.isEmpty()) {
        reasonLabel_->setText(n->conflictReason);
        reasonLabel_->show();
    } else {
        reasonLabel_->clear();
        reasonLabel_->hide();
    }
    updateSummaryAndButtons();
}

void StructuredMergePanel::showContextMenu(const QPoint& pos)
{
    const QModelIndex idx = treeView_->indexAt(pos);
    if (!idx.isValid() || !result_.ok) return;
    if (!treeView_->selectionModel()->isSelected(idx)) {
        treeView_->setCurrentIndex(idx);
    }
    const semantic::MergeNode* n = model_->nodeForIndex(idx);
    if (!n) return;

    QMenu menu(this);
    connect(menu.addAction(i18n::tr("采用左侧 (L)")), &QAction::triggered, this, [this]() {
        applyChoiceToSelected(semantic::MergeChoice::Left);
    });
    if (result_.hasBase) {
        connect(menu.addAction(i18n::tr("采用基准 (B)")), &QAction::triggered, this, [this]() {
            applyChoiceToSelected(semantic::MergeChoice::Base);
        });
    }
    connect(menu.addAction(i18n::tr("采用右侧 (R)")), &QAction::triggered, this, [this]() {
        applyChoiceToSelected(semantic::MergeChoice::Right);
    });
    menu.addSeparator();
    connect(menu.addAction(i18n::tr("采用两侧（先左后右）")), &QAction::triggered, this, [this]() {
        applyChoiceToSelected(semantic::MergeChoice::BothLeftFirst);
    });
    connect(menu.addAction(i18n::tr("采用两侧（先右后左）")), &QAction::triggered, this, [this]() {
        applyChoiceToSelected(semantic::MergeChoice::BothRightFirst);
    });
    menu.addSeparator();
    connect(menu.addAction(i18n::tr("复制节点路径")), &QAction::triggered, this, [p = n->path, this]() {
        QApplication::clipboard()->setText(p);
        emit statusMessage(i18n::tr("已复制节点路径：") + p);
    });
    menu.exec(treeView_->viewport()->mapToGlobal(pos));
}
