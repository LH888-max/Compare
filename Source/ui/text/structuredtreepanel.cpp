#include "structuredtreepanel.h"

#include "apptheme.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QBrush>
#include <QClipboard>
#include <QColor>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPushButton>
#include <QShowEvent>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <memory>
#include <vector>

namespace {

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

struct TreeItem {
    const semantic::DiffNode* data = nullptr;
    TreeItem* parent = nullptr;
    std::vector<std::unique_ptr<TreeItem>> children;
    int rowInParent = 0;
};

bool matchesFilter(const semantic::DiffNode& node, int filterMode)
{
    switch (filterMode) {
    case 0: return true;
    case 1: return node.status != semantic::DiffStatus::Equal;
    case 2: return node.status == semantic::DiffStatus::LeftOnly;
    case 3: return node.status == semantic::DiffStatus::RightOnly;
    case 4: return node.status == semantic::DiffStatus::Equal;
    default: return true;
    }
}

bool selfMatchesSearch(const semantic::DiffNode& node, const QString& needle)
{
    if (needle.isEmpty()) return true;
    return node.key.contains(needle, Qt::CaseInsensitive)
        || node.path.contains(needle, Qt::CaseInsensitive)
        || node.leftValue.contains(needle, Qt::CaseInsensitive)
        || node.rightValue.contains(needle, Qt::CaseInsensitive);
}

bool buildFilteredTree(const semantic::DiffNode& src,
                       TreeItem* parentItem,
                       int filterMode,
                       const QString& needle,
                       bool isRoot,
                       std::unique_ptr<TreeItem>* outItem)
{
    auto item = std::make_unique<TreeItem>();
    item->data = &src;
    item->parent = parentItem;

    const bool selfSearch = selfMatchesSearch(src, needle);
    bool anyChildKept = false;
    for (const semantic::DiffNode& child : src.children) {
        std::unique_ptr<TreeItem> childItem;
        if (buildFilteredTree(child, item.get(), filterMode, needle, false, &childItem)) {
            childItem->rowInParent = static_cast<int>(item->children.size());
            item->children.push_back(std::move(childItem));
            anyChildKept = true;
        }
    }

    const bool keepStatus = matchesFilter(src, filterMode);
    const bool keep = isRoot || anyChildKept || (keepStatus && selfSearch);
    if (!keep) return false;
    *outItem = std::move(item);
    return true;
}

} // namespace

class SemanticDiffModel : public QAbstractItemModel {
public:
    explicit SemanticDiffModel(QObject* parent = nullptr)
        : QAbstractItemModel(parent)
    {
    }

    void setSource(const semantic::DiffResult* result, int filterMode, const QString& needle)
    {
        beginResetModel();
        root_.reset();
        if (result && result->ok) {
            std::unique_ptr<TreeItem> built;
            if (buildFilteredTree(result->root, nullptr, filterMode, needle.trimmed(), true, &built)) {
                root_ = std::move(built);
            }
        }
        endResetModel();
    }

    void setDarkMode(bool dark)
    {
        if (dark_ == dark) return;
        dark_ = dark;
        if (root_) {
            emit dataChanged(index(0, 0), index(rowCount() - 1, 4),
                             {Qt::BackgroundRole, Qt::ForegroundRole});
        }
    }

    const semantic::DiffNode* nodeForIndex(const QModelIndex& idx) const
    {
        if (!idx.isValid()) return nullptr;
        auto* item = static_cast<const TreeItem*>(idx.internalPointer());
        return item ? item->data : nullptr;
    }

    QModelIndex indexForSteps(const QVector<semantic::PathStep>& steps) const
    {
        if (!root_) return QModelIndex();
        return findStepsRecursive(root_.get(), steps);
    }

    QModelIndex indexForPath(const QString& path) const
    {
        if (!root_) return QModelIndex();
        return findPathRecursive(root_.get(), path);
    }

    void collectDiffExpandIndexes(QVector<QModelIndex>* out) const
    {
        if (!root_ || !out) return;
        collectExpandRec(root_.get(), out);
    }

    QModelIndex index(int row, int column, const QModelIndex& parent = QModelIndex()) const override
    {
        if (!root_ || row < 0 || column < 0 || column >= 5) return QModelIndex();
        if (!parent.isValid()) {
            return row == 0 ? createIndex(0, column, root_.get()) : QModelIndex();
        }
        auto* pItem = static_cast<TreeItem*>(parent.internalPointer());
        if (!pItem || row >= static_cast<int>(pItem->children.size())) return QModelIndex();
        return createIndex(row, column, pItem->children.at(static_cast<size_t>(row)).get());
    }

    QModelIndex parent(const QModelIndex& child) const override
    {
        if (!child.isValid() || !root_) return QModelIndex();
        auto* item = static_cast<TreeItem*>(child.internalPointer());
        if (!item || !item->parent) return QModelIndex();
        TreeItem* p = item->parent;
        return createIndex(p->rowInParent, 0, p);
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        if (!root_) return 0;
        if (!parent.isValid()) return 1;
        auto* item = static_cast<TreeItem*>(parent.internalPointer());
        return item ? static_cast<int>(item->children.size()) : 0;
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        Q_UNUSED(parent);
        return 5;
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
        switch (section) {
        case 0: return zh("节点");
        case 1: return zh("状态");
        case 2: return zh("左侧值");
        case 3: return zh("右侧值");
        case 4: return zh("类型");
        default: return QVariant();
        }
    }

    QVariant data(const QModelIndex& idx, int role) const override
    {
        if (!idx.isValid()) return QVariant();
        auto* item = static_cast<TreeItem*>(idx.internalPointer());
        if (!item || !item->data) return QVariant();
        const semantic::DiffNode& n = *item->data;

        if (role == Qt::DisplayRole) {
            switch (idx.column()) {
            case 0:
                if (!n.children.isEmpty() && n.leafDiffCount > 0) {
                    return QStringLiteral("%1  (%2)").arg(n.key).arg(n.leafDiffCount);
                }
                return n.key;
            case 1: return semantic::statusLabel(n.status);
            case 2: return n.leftValue;
            case 3: return n.rightValue;
            case 4: return n.displayType;
            default: return QVariant();
            }
        }
        if (role == Qt::ToolTipRole) {
            if (idx.column() == 0) return n.path;
            if (idx.column() == 2) return n.leftValue;
            if (idx.column() == 3) return n.rightValue;
        }
        if (role == Qt::TextAlignmentRole) {
            if (idx.column() == 1 || idx.column() == 4) {
                return static_cast<int>(Qt::AlignCenter);
            }
        }
        if (role == Qt::BackgroundRole) {
            switch (n.status) {
            case semantic::DiffStatus::Modified:
                return QBrush(dark_ ? QColor(88, 66, 24, 150) : QColor(255, 244, 206));
            case semantic::DiffStatus::LeftOnly:
                return QBrush(dark_ ? QColor(96, 40, 44, 150) : QColor(255, 232, 232));
            case semantic::DiffStatus::RightOnly:
                return QBrush(dark_ ? QColor(30, 82, 56, 150) : QColor(229, 247, 234));
            case semantic::DiffStatus::Equal:
                return QVariant();
            }
        }
        if (role == Qt::ForegroundRole) {
            if (idx.column() == 1) {
                switch (n.status) {
                case semantic::DiffStatus::Modified:
                    return QBrush(dark_ ? QColor(255, 204, 102) : QColor(153, 84, 0));
                case semantic::DiffStatus::LeftOnly:
                    return QBrush(dark_ ? QColor(255, 138, 138) : QColor(180, 35, 24));
                case semantic::DiffStatus::RightOnly:
                    return QBrush(dark_ ? QColor(126, 231, 135) : QColor(24, 121, 78));
                case semantic::DiffStatus::Equal:
                    return QBrush(dark_ ? QColor(150, 156, 165) : QColor(115, 122, 132));
                }
            }
            if (n.status == semantic::DiffStatus::Equal && idx.column() == 4) {
                return QBrush(dark_ ? QColor(150, 156, 165) : QColor(115, 122, 132));
            }
        }
        return QVariant();
    }

private:
    static bool stepsEqual(const QVector<semantic::PathStep>& a,
                           const QVector<semantic::PathStep>& b)
    {
        if (a.size() != b.size()) return false;
        for (int i = 0; i < a.size(); ++i) {
            const auto& x = a.at(i);
            const auto& y = b.at(i);
            if (x.kind != y.kind || x.index != y.index || x.name != y.name
                || x.matchAttr != y.matchAttr || x.matchValue != y.matchValue
                || x.matchAttr2 != y.matchAttr2 || x.matchValue2 != y.matchValue2) {
                return false;
            }
        }
        return true;
    }

    QModelIndex findStepsRecursive(TreeItem* item, const QVector<semantic::PathStep>& steps) const
    {
        if (!item || !item->data) return QModelIndex();
        if (stepsEqual(item->data->steps, steps)) {
            return createIndex(item->rowInParent, 0, item);
        }
        for (const auto& ch : item->children) {
            const QModelIndex hit = findStepsRecursive(ch.get(), steps);
            if (hit.isValid()) return hit;
        }
        return QModelIndex();
    }

    QModelIndex findPathRecursive(TreeItem* item, const QString& path) const
    {
        if (!item || !item->data) return QModelIndex();
        if (item->data->path == path) {
            return createIndex(item->rowInParent, 0, item);
        }
        for (const auto& ch : item->children) {
            const QModelIndex hit = findPathRecursive(ch.get(), path);
            if (hit.isValid()) return hit;
        }
        return QModelIndex();
    }

    void collectExpandRec(TreeItem* item, QVector<QModelIndex>* out) const
    {
        if (!item || !item->data) return;
        if (item->data->status != semantic::DiffStatus::Equal && !item->children.empty()) {
            out->append(createIndex(item->rowInParent, 0, item));
            for (const auto& ch : item->children) {
                collectExpandRec(ch.get(), out);
            }
        }
    }

    std::unique_ptr<TreeItem> root_;
    bool dark_ = false;
};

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
    mergeL2RBtn_->setToolTip(zh("将选中节点或子树从左侧合并到右侧"));
    connect(mergeL2RBtn_, &QToolButton::clicked, this, [this]() { mergeSelected(true); });
    tb->addWidget(mergeL2RBtn_);

    mergeR2LBtn_ = new QToolButton(toolbar);
    mergeR2LBtn_->setObjectName(QStringLiteral("structuredMergeR2LBtn"));
    mergeR2LBtn_->setText(zh("B→A"));
    mergeR2LBtn_->setAutoRaise(true);
    mergeR2LBtn_->setToolTip(zh("将选中节点或子树从右侧合并到左侧"));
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
    treeView_->setSelectionMode(QAbstractItemView::SingleSelection);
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
    pathEdit_->setPlaceholderText(zh("选中任意节点以查看 JSONPath / XPath"));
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
    const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    model_->setDarkMode(dark);
    errorBanner_->setStyleSheet(dark
        ? QStringLiteral("background:#4a2b2c;color:#ffd0d0;border-bottom:1px solid #6b383a;")
        : QStringLiteral("background:#fff1f0;color:#a8071a;border-bottom:1px solid #ffa39e;"));
    // Keep selection highlight translucent so diff tint stays legible
    treeView_->setStyleSheet(dark
        ? QStringLiteral("QTreeView::item { height: 24px; } "
                         "QTreeView::item:selected { background: rgba(76, 154, 255, 0.34); color: #ffffff; }")
        : QStringLiteral("QTreeView::item { height: 24px; } "
                         "QTreeView::item:selected { background: rgba(0, 120, 212, 0.20); color: #111111; }"));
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

    if (eff == textcompare::StructuredFormat::None) {
        errorBanner_->setText(zh("当前文件不是支持的 JSON / YAML / TOML / XML / INI 结构化格式，请在高级规则中手动指定格式或切回纯文本视图。"));
        errorBanner_->show();
        formatBadge_->setText(zh("不支持"));
        model_->setSource(nullptr, filterMode_, searchEdit_->text());
        updateSummaryAndButtons();
        emit dirtyChanged(false, false);
        return false;
    }

    formatBadge_->setText(formatShortName(eff));
    const bool okL = semantic::parseDocument(leftText, eff, &leftDoc_);
    const bool okR = semantic::parseDocument(rightText, eff, &rightDoc_);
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
    leftDoc_ = semantic::Document();
    rightDoc_ = semantic::Document();
    diffResult_ = semantic::DiffResult();
    diffPaths_.clear();
    undoStack_.clear();
    redoStack_.clear();
    leftDirty_ = false;
    rightDirty_ = false;
    currentDiffIdx_ = -1;
    errorBanner_->hide();
    model_->setSource(nullptr, filterMode_, QString());
    pathEdit_->clear();
    updateSummaryAndButtons();
}

void StructuredTreePanel::markSideSaved(bool rightSide)
{
    if (rightSide) rightDirty_ = false;
    else leftDirty_ = false;
    updateSummaryAndButtons();
    emit dirtyChanged(leftDirty_, rightDirty_);
}

bool StructuredTreePanel::serializedText(bool rightSide, QString* out, QString* error) const
{
    const semantic::Document& doc = rightSide ? rightDoc_ : leftDoc_;
    if (!doc.ok) {
        if (error) *error = zh("当前文档未完成结构化解析。");
        return false;
    }
    return semantic::serializeDocument(doc, out, error);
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
    if (!searchEdit_->text().trimmed().isEmpty() || filterMode_ != FilterAll) {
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
    const semantic::DiffNode* node = model_->nodeForIndex(treeView_->currentIndex());
    if (!node) {
        emit statusMessage(zh("请先在语义树中选中要合并的节点。"));
        return false;
    }
    const HistoryEntry snapshot{leftDoc_, rightDoc_, leftDirty_, rightDirty_};
    semantic::Document& target = leftToRight ? rightDoc_ : leftDoc_;
    const semantic::Document& source = leftToRight ? leftDoc_ : rightDoc_;
    QString err;
    if (!semantic::applySubtreeMerge(&target, source, node->steps, &err)) {
        emit statusMessage(zh("节点合并失败：") + err);
        return false;
    }
    undoStack_.append(snapshot);
    if (undoStack_.size() > 20) undoStack_.removeFirst();
    redoStack_.clear();
    if (leftToRight) rightDirty_ = true;
    else leftDirty_ = true;

    const QString mergedPath = node->path;
    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    emit statusMessage(zh("已将 %1 从%2合并到%3（可点击“撤销”还原，点击“%4”写入磁盘）。")
                           .arg(mergedPath)
                           .arg(leftToRight ? zh("左侧") : zh("右侧"))
                           .arg(leftToRight ? zh("右侧") : zh("左侧"))
                           .arg(leftToRight ? zh("保存右") : zh("保存左")));
    return true;
}

void StructuredTreePanel::undo()
{
    if (undoStack_.isEmpty()) return;
    redoStack_.append(HistoryEntry{leftDoc_, rightDoc_, leftDirty_, rightDirty_});
    if (redoStack_.size() > 20) redoStack_.removeFirst();
    HistoryEntry prev = undoStack_.takeLast();
    leftDoc_ = std::move(prev.leftDoc);
    rightDoc_ = std::move(prev.rightDoc);
    leftDirty_ = prev.leftDirty;
    rightDirty_ = prev.rightDirty;
    rebuildDiff(true);
    emit dirtyChanged(leftDirty_, rightDirty_);
    emit statusMessage(zh("已撤销上一步语义合并操作。"));
}

void StructuredTreePanel::redo()
{
    if (redoStack_.isEmpty()) return;
    undoStack_.append(HistoryEntry{leftDoc_, rightDoc_, leftDirty_, rightDirty_});
    if (undoStack_.size() > 20) undoStack_.removeFirst();
    HistoryEntry next = redoStack_.takeLast();
    leftDoc_ = std::move(next.leftDoc);
    rightDoc_ = std::move(next.rightDoc);
    leftDirty_ = next.leftDirty;
    rightDirty_ = next.rightDirty;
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
    const semantic::DiffNode* node = model_->nodeForIndex(treeView_->currentIndex());
    const bool hasNode = (node != nullptr && diffResult_.ok);
    mergeL2RBtn_->setEnabled(hasNode);
    mergeR2LBtn_->setEnabled(hasNode);
    pathEdit_->setText(node ? node->path : QString());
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
    treeView_->setCurrentIndex(idx);
    const semantic::DiffNode* node = model_->nodeForIndex(idx);
    if (!node) return;

    QMenu menu(this);
    QAction* actL2R = menu.addAction(zh("将当前节点/子树合并到右侧 (A→B)"));
    actL2R->setEnabled(diffResult_.ok);
    connect(actL2R, &QAction::triggered, this, [this]() { mergeSelected(true); });

    QAction* actR2L = menu.addAction(zh("将当前节点/子树合并到左侧 (B→A)"));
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
