#include "folderwidgets.h"
#include "apptheme.h"
#include "folderfilterbar.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "textimportancerulespanel.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QGridLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QTableView>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <memory>

namespace {


QColor spineSymbolColor(int kind, bool dark)
{
    const apptheme::Tokens tk = apptheme::tokens(dark);
    switch (kind) {
    case FolderStatusSpine::Equal:
        return tk.textMuted;
    case FolderStatusSpine::LeftToRight:
        return dark ? tk.accentText : tk.accent;
    case FolderStatusSpine::RightToLeft:
        return dark ? apptheme::blendOver(QColor(255, 255, 255, 115), apptheme::bookmarkColor(true))
                    : apptheme::bookmarkColor(false);
    case FolderStatusSpine::ErrorOrDelete:
        return dark ? tk.warning.lighter(118) : tk.warning;
    case FolderStatusSpine::Different:
    default:
        return tk.dangerText;
    }
}

} // namespace

FolderStatusSpine::FolderStatusSpine(PairedResultView* paired, QWidget* parent)
    : QWidget(parent),
      paired_(paired)
{
    setObjectName(QStringLiteral("folderStatusSpine"));
    setFixedWidth(36);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(i18n::tr("对比状态与同步方向脊柱列"));
    setToolTip(i18n::tr("状态与同步方向（= 相同，≠ 不同，→ 左到右，← 右到左，× 错误或删除）"));

    if (paired_ && paired_->leftView()) {
        QTableView* left = paired_->leftView();
        connect(left->verticalScrollBar(), &QScrollBar::valueChanged,
                this, QOverload<>::of(&QWidget::update));
        connect(left->verticalScrollBar(), &QScrollBar::rangeChanged,
                this, QOverload<>::of(&QWidget::update));
        if (left->horizontalHeader()) {
            connect(left->horizontalHeader(), &QHeaderView::geometriesChanged,
                    this, QOverload<>::of(&QWidget::update));
        }
    }
}

void FolderStatusSpine::bindModel()
{
    if (!paired_ || !paired_->leftView()) return;
    QTableView* left = paired_->leftView();
    if (QAbstractItemModel* model = left->model()) {
        connect(model, &QAbstractItemModel::modelReset,
                this, QOverload<>::of(&QWidget::update), Qt::UniqueConnection);
        connect(model, &QAbstractItemModel::layoutChanged,
                this, QOverload<>::of(&QWidget::update), Qt::UniqueConnection);
        connect(model, &QAbstractItemModel::dataChanged,
                this, QOverload<>::of(&QWidget::update), Qt::UniqueConnection);
        connect(model, &QAbstractItemModel::rowsInserted,
                this, QOverload<>::of(&QWidget::update), Qt::UniqueConnection);
        connect(model, &QAbstractItemModel::rowsRemoved,
                this, QOverload<>::of(&QWidget::update), Qt::UniqueConnection);
    }
    if (QItemSelectionModel* sel = left->selectionModel()) {
        connect(sel, &QItemSelectionModel::selectionChanged,
                this, QOverload<>::of(&QWidget::update), Qt::UniqueConnection);
        connect(sel, &QItemSelectionModel::currentRowChanged,
                this, QOverload<>::of(&QWidget::update), Qt::UniqueConnection);
    }
    update();
}

void FolderStatusSpine::setContextMenuCallback(ContextMenuCallback cb)
{
    contextMenuCallback_ = std::move(cb);
}

QString FolderStatusSpine::symbolAtRow(int row) const
{
    if (!paired_ || !paired_->leftView() || !paired_->leftView()->model()) {
        return QString();
    }
    QAbstractItemModel* model = paired_->leftView()->model();
    if (row < 0 || row >= model->rowCount()) {
        return QString();
    }
    return model->index(row, 0).data(PairedResultView::SpineSymbolRole).toString();
}

int FolderStatusSpine::headerHeight() const
{
    if (!paired_ || !paired_->leftView()) return 26;
    QTableView* left = paired_->leftView();
    if (left->viewport()) {
        return qMax(0, left->viewport()->geometry().top());
    }
    const int hh = left->horizontalHeader() && left->horizontalHeader()->isVisible()
        ? left->horizontalHeader()->height()
        : 0;
    return hh + left->frameWidth();
}

int FolderStatusSpine::rowAtY(int y) const
{
    if (!paired_ || !paired_->leftView() || !paired_->leftView()->model()) return -1;
    const int viewportY = y - headerHeight();
    if (viewportY < 0) return -1;
    return paired_->leftView()->rowAt(viewportY);
}

void FolderStatusSpine::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const QPalette pal = paired_ && paired_->leftView()
        ? paired_->leftView()->palette()
        : palette();
    const bool dark = apptheme::isDarkPalette(pal);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QColor borderColor = tk.borderOpaque;
    const QColor baseBg = tk.canvas;
    p.fillRect(rect(), baseBg);

    const int topY = headerHeight();
    if (topY > 0) {
        const QRect hdrRect(0, 0, width(), topY);
        p.fillRect(hdrRect, tk.surface);
        p.setPen(borderColor);
        p.drawLine(0, topY - 1, width() - 1, topY - 1);
        p.setPen(tk.textSecondary);
        QFont hdrFont = font();
        hdrFont.setWeight(QFont::DemiBold);
        p.setFont(hdrFont);
        p.drawText(hdrRect, Qt::AlignCenter, QString::fromUtf8("⇄"));
    }

    p.setPen(borderColor);
    p.drawLine(0, 0, 0, height() - 1);
    p.drawLine(width() - 1, 0, width() - 1, height() - 1);

    if (!paired_ || !paired_->leftView() || !paired_->leftView()->model()) return;
    QTableView* left = paired_->leftView();
    QAbstractItemModel* model = left->model();
    const int rows = model->rowCount();
    if (rows <= 0) return;

    const int vpHeight = left->viewport()->height();
    int firstRow = left->rowAt(0);
    if (firstRow < 0) firstRow = 0;
    int lastRow = left->rowAt(qMax(0, vpHeight - 1));
    if (lastRow < 0) lastRow = rows - 1;
    lastRow = qMin(rows - 1, lastRow + 1);

    QItemSelectionModel* sel = left->selectionModel();
    const int currentRow = left->currentIndex().row();
    QFont symFont = font();
    symFont.setBold(true);
    if (symFont.pointSize() > 0) {
        symFont.setPointSize(symFont.pointSize() + 1);
    }
    p.setFont(symFont);

    const int clipH = qMin(qMax(0, height() - topY), qMax(0, vpHeight));
    p.setClipRect(QRect(1, topY, qMax(0, width() - 2), clipH));
    for (int r = firstRow; r <= lastRow; ++r) {
        const int y = topY + left->rowViewportPosition(r);
        const int h = left->rowHeight(r);
        if (h <= 0 || y + h < topY || y >= topY + clipH) continue;
        const QRect rowRect(1, y, qMax(0, width() - 2), h);
        const QModelIndex idx = model->index(r, 0);
        const bool isSelected = sel && sel->isRowSelected(r, QModelIndex());
        const bool isCurrent = isSelected && r == currentRow;

        QColor fill = baseBg;
        if (isCurrent) {
            fill = apptheme::accentSoftColor(dark);
        } else if (isSelected) {
            fill = pal.color(QPalette::Highlight);
        } else {
            const QVariant bgVar = idx.data(Qt::BackgroundRole);
            if (bgVar.canConvert<QBrush>()) {
                const QColor c = bgVar.value<QBrush>().color();
                if (c.isValid()) fill = c;
            } else if (bgVar.canConvert<QColor>()) {
                const QColor c = bgVar.value<QColor>();
                if (c.isValid()) fill = c;
            }
        }
        if (r == hoveredRow_ && !isSelected) {
            fill = dark ? fill.lighter(118) : fill.darker(105);
        }
        p.fillRect(rowRect, fill);

        const QString symbol = idx.data(PairedResultView::SpineSymbolRole).toString();
        const int kind = idx.data(PairedResultView::SpineKindRole).toInt();
        if (!symbol.isEmpty()) {
            const QColor fg = (isSelected && !isCurrent)
                ? pal.color(QPalette::HighlightedText)
                : spineSymbolColor(kind, dark);
            p.setPen(fg);
            p.drawText(rowRect, Qt::AlignCenter, symbol);
        }
    }
}

void FolderStatusSpine::mousePressEvent(QMouseEvent* event)
{
    if (!event || event->button() != Qt::LeftButton || !paired_ || !paired_->leftView()
        || !paired_->leftView()->model()) {
        QWidget::mousePressEvent(event);
        return;
    }
    const int row = rowAtY(event->position().toPoint().y());
    if (row >= 0 && row < paired_->leftView()->model()->rowCount()) {
        const QModelIndex idx = paired_->leftView()->model()->index(row, 0);
        paired_->leftView()->setCurrentIndex(idx);
        paired_->leftView()->selectRow(row);
        update();
    }
}

void FolderStatusSpine::mouseMoveEvent(QMouseEvent* event)
{
    const int row = event ? rowAtY(event->position().toPoint().y()) : -1;
    if (row != hoveredRow_) {
        hoveredRow_ = row;
        update();
    }
}

void FolderStatusSpine::leaveEvent(QEvent*)
{
    if (hoveredRow_ != -1) {
        hoveredRow_ = -1;
        update();
    }
}

void FolderStatusSpine::contextMenuEvent(QContextMenuEvent* event)
{
    if (!event || !contextMenuCallback_) return;
    const int row = rowAtY(event->pos().y());
    if (row >= 0) {
        contextMenuCallback_(row, event->globalPos());
    }
}

bool FolderStatusSpine::event(QEvent* event)
{
    if (event && event->type() == QEvent::ToolTip && paired_ && paired_->leftView()
        && paired_->leftView()->model()) {
        auto* helpEvent = static_cast<QHelpEvent*>(event);
        const int row = rowAtY(helpEvent->pos().y());
        if (row >= 0) {
            const QString tip = paired_->leftView()->model()->index(row, 0)
                .data(Qt::ToolTipRole).toString();
            if (!tip.isEmpty()) {
                workflowux::showPlainToolTip(helpEvent->globalPos(), tip, this);
                return true;
            }
        }
        QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

FolderBreadcrumbBar::FolderBreadcrumbBar(QWidget* parent)
    : QWidget(parent),
      upButton_(new QToolButton(this)),
      trailHost_(new QWidget(this))
{
    setObjectName(QStringLiteral("folderBreadcrumbBar"));
    setMinimumHeight(26);

    upButton_->setObjectName(QStringLiteral("folderBreadcrumbUp"));
    upButton_->setText(i18n::tr("↑ 上级"));
    upButton_->setAutoRaise(true);
    upButton_->setToolTip(i18n::tr("返回上一级基准文件夹 (Alt+Up)"));
    upButton_->setEnabled(false);

    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(4, 1, 4, 1);
    outer->setSpacing(4);
    outer->addWidget(upButton_);

    trailLayout_ = new QHBoxLayout(trailHost_);
    trailLayout_->setContentsMargins(0, 0, 0, 0);
    trailLayout_->setSpacing(2);
    trailLayout_->addStretch(1);
    outer->addWidget(trailHost_, 1);

    connect(upButton_, &QToolButton::clicked, this, &FolderBreadcrumbBar::upRequested);
    hide();
}

void FolderBreadcrumbBar::setPathTrail(const QString& rootLabel,
                                       const QStringList& relativeSegments,
                                       bool canGoUp)
{
    upButton_->setEnabled(canGoUp);
    while (std::unique_ptr<QLayoutItem> item{trailLayout_->takeAt(0)}) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
    }
    segments_.clear();
    if (rootLabel.isEmpty() || relativeSegments.isEmpty()) {
        trailLayout_->addStretch(1);
        hide();
        return;
    }

    segments_.append(rootLabel);
    for (const QString& seg : relativeSegments) {
        if (!seg.trimmed().isEmpty()) {
            segments_.append(seg.trimmed());
        }
    }

    for (int i = 0; i < segments_.size(); ++i) {
        if (i > 0) {
            auto* sep = new QLabel(QString::fromUtf8("›"), trailHost_);
            sep->setEnabled(false);
            trailLayout_->addWidget(sep);
        }
        auto* btn = new QToolButton(trailHost_);
        btn->setObjectName(QStringLiteral("folderBreadcrumbSeg_%1").arg(i));
        btn->setAutoRaise(true);
        btn->setText(segments_.at(i));
        const bool isLast = (i + 1 == segments_.size());
        if (isLast) {
            QFont f = btn->font();
            f.setBold(true);
            btn->setFont(f);
            btn->setEnabled(false);
        } else {
            btn->setCursor(Qt::PointingHandCursor);
            btn->setToolTip(i18n::tr("切换到此级基准文件夹"));
            connect(btn, &QToolButton::clicked, this, [this, i]() {
                emit levelSelected(i);
            });
        }
        trailLayout_->addWidget(btn);
    }
    trailLayout_->addStretch(1);
    show();
}

namespace foldercomparewidgets {

namespace {
void setCmdIcon(QAbstractButton* button, apptheme::IconId iconId)
{
    if (!button) return;
    button->setIcon(apptheme::icon(iconId));
    button->setIconSize(QSize(16, 16));
}
} // namespace

void configureControlDefaults(const LayoutControls& c)
{
    c.leftEdit->setPlaceholderText(i18n::tr("左侧文件夹 A"));
    c.rightEdit->setPlaceholderText(i18n::tr("右侧文件夹 B"));
    c.leftEdit->setObjectName(QStringLiteral("folderLeftPath"));
    c.rightEdit->setObjectName(QStringLiteral("folderRightPath"));
    c.leftButton->setObjectName(QStringLiteral("folderLeftBrowse"));
    c.rightButton->setObjectName(QStringLiteral("folderRightBrowse"));
    c.includeEdit->setObjectName(QStringLiteral("folderIncludePatterns"));
    c.excludeEdit->setObjectName(QStringLiteral("folderExcludePatterns"));
    c.exactCheck->setObjectName(QStringLiteral("folderExactContent"));
    c.hiddenCheck->setObjectName(QStringLiteral("folderIncludeHidden"));
    c.emptyDirsCheck->setObjectName(QStringLiteral("folderCompareEmptyDirs"));
    c.startButton->setObjectName(QStringLiteral("folderStartButton"));
    c.cancelButton->setObjectName(QStringLiteral("folderCancelButton"));
    c.filterCombo->setObjectName(QStringLiteral("folderFilter"));
    c.exportButton->setObjectName(QStringLiteral("folderExportButton"));
    c.copyToLeftButton->setObjectName(QStringLiteral("folderCopyToLeftButton"));
    c.copyToRightButton->setObjectName(QStringLiteral("folderCopyToRightButton"));
    c.moveToLeftButton->setObjectName(QStringLiteral("folderMoveToLeftButton"));
    c.moveToRightButton->setObjectName(QStringLiteral("folderMoveToRightButton"));
    c.deleteLeftButton->setObjectName(QStringLiteral("folderDeleteLeftButton"));
    c.deleteRightButton->setObjectName(QStringLiteral("folderDeleteRightButton"));
    c.renameLeftButton->setObjectName(QStringLiteral("folderRenameLeftButton"));
    c.renameRightButton->setObjectName(QStringLiteral("folderRenameRightButton"));
    c.pauseOperationsButton->setObjectName(QStringLiteral("folderPauseOperationsButton"));
    c.retryOperationsButton->setObjectName(QStringLiteral("folderRetryOperationsButton"));
    c.resumeOperationsButton->setObjectName(QStringLiteral("folderResumeOperationsButton"));
    c.discardRecoveryButton->setObjectName(QStringLiteral("folderDiscardRecoveryButton"));
    c.syncButton->setObjectName(QStringLiteral("folderSyncButton"));
    c.allButton->setObjectName(QStringLiteral("folderShowAllButton"));
    c.differencesButton->setObjectName(QStringLiteral("folderShowDifferencesButton"));
    c.sameButton->setObjectName(QStringLiteral("folderShowSameButton"));
    c.structureButton->setObjectName(QStringLiteral("folderStructureButton"));
    c.filtersButton->setObjectName(QStringLiteral("folderFiltersButton"));
    c.expandButton->setObjectName(QStringLiteral("folderExpandButton"));
    c.collapseButton->setObjectName(QStringLiteral("folderCollapseButton"));
    c.refreshButton->setObjectName(QStringLiteral("folderRefreshButton"));
    c.logView->setObjectName(QStringLiteral("folderLog"));
    c.logView->setReadOnly(true);
    c.logView->setMaximumBlockCount(1000);
    c.logView->setMaximumHeight(82);
    c.logView->setPlaceholderText(i18n::tr("比较与文件操作日志"));
    c.logView->hide();
    c.statusLabel->setObjectName(QStringLiteral("folderStatus"));
    c.statusLabel->setProperty("statusRole", true);
    c.advancedButton->setObjectName(QStringLiteral("folderAdvancedToggle"));
    c.advancedButton->setCheckable(true);
    workflowux::setDisclosureButton(c.advancedButton, false, i18n::tr("高级选项"));
    c.advancedWidget->setObjectName(QStringLiteral("folderAdvancedOptions"));
    c.pairedResults->setObjectName(QStringLiteral("folderPairedResults"));
    c.pairedResults->setSideTitles(i18n::tr("左侧文件夹 A"), i18n::tr("右侧文件夹 B"));
    c.pairedResults->leftView()->setObjectName(QStringLiteral("folderResults"));
    c.pairedResults->rightView()->setObjectName(QStringLiteral("folderRightResults"));
    c.pairedResults->leftView()->setSelectionMode(QAbstractItemView::ExtendedSelection);
    c.pairedResults->rightView()->setSelectionMode(QAbstractItemView::ExtendedSelection);
    c.startButton->setProperty("primaryAction", false);
    c.cancelButton->setProperty("dangerAction", true);
    c.modifiedTimeCheck->setObjectName(QStringLiteral("folderCompareModifiedTime"));
    c.ignoreDstCheck->setObjectName(QStringLiteral("folderIgnoreDstHour"));
    c.rulesCompareCheck->setObjectName(QStringLiteral("folderCompareRules"));
    c.rulesIgnoreWsCheck->setObjectName(QStringLiteral("folderRulesIgnoreWs"));
    c.rulesIgnoreCaseCheck->setObjectName(QStringLiteral("folderRulesIgnoreCase"));
    c.rulesIgnoreEolCheck->setObjectName(QStringLiteral("folderRulesIgnoreEol"));
    c.rulesIgnoreCommentsCheck->setObjectName(QStringLiteral("folderRulesIgnoreComments"));
    c.rulesStructuredCheck->setObjectName(QStringLiteral("folderRulesStructured"));
    c.rulesIgnoreRegexEdit->setObjectName(QStringLiteral("folderRulesIgnoreRegex"));
    c.rulesIgnoreRegexEdit->setPlaceholderText(i18n::tr("不重要文本正则（分号分隔）"));
    c.rulesIgnoreWsCheck->setChecked(true);
    c.rulesIgnoreCaseCheck->setChecked(false);
    c.rulesIgnoreEolCheck->setChecked(true);
    c.rulesIgnoreCommentsCheck->setChecked(false);
    c.rulesStructuredCheck->setChecked(true);
    c.expandArchivesCheck->setObjectName(QStringLiteral("folderExpandArchives"));
    if (c.compareAttributesCheck) {
        c.compareAttributesCheck->setObjectName(QStringLiteral("folderCompareAttributes"));
        c.compareAttributesCheck->setChecked(false);
    }
    if (c.compareSymlinksCheck) {
        c.compareSymlinksCheck->setObjectName(QStringLiteral("folderCompareSymlinks"));
        c.compareSymlinksCheck->setChecked(false);
    }
    if (c.compareFileVersionsCheck) {
        c.compareFileVersionsCheck->setObjectName(QStringLiteral("folderCompareFileVersions"));
        c.compareFileVersionsCheck->setChecked(false);
    }
    c.modifiedTimeToleranceSpin->setObjectName(QStringLiteral("folderModifiedTimeTolerance"));
    c.touchButton->setObjectName(QStringLiteral("folderTouchButton"));
    c.touchButton->setVisible(false);
    c.modifiedTimeToleranceSpin->setRange(0, 315360000);
    c.modifiedTimeToleranceSpin->setSuffix(i18n::tr(" 秒"));
    c.modifiedTimeToleranceSpin->setValue(2);
    c.modifiedTimeCheck->setChecked(true);
    c.ignoreDstCheck->setChecked(true);
    c.exactCheck->setChecked(false);
    c.hiddenCheck->setChecked(true);
    c.emptyDirsCheck->setChecked(false);
    c.contentCompareButton->setObjectName(QStringLiteral("folderContentCompareButton"));
    c.contentCompareButton->setCheckable(true);
    c.contentCompareButton->setChecked(false);
    c.contentCompareButton->setToolTip(i18n::tr("开启后逐字节精确比对文件内容（默认按大小+修改时间 2 秒容差快速比较）"));
    if (c.previewToggleButton) {
        c.previewToggleButton->setObjectName(QStringLiteral("folderPreviewToggleButton"));
        c.previewToggleButton->setCheckable(true);
        c.previewToggleButton->setChecked(false);
        c.previewToggleButton->setToolTip(i18n::tr("展开或收起底部内联快速预览栏（默认折叠，记忆上次习惯）"));
    }
    c.filterCombo->addItems({i18n::tr("全部"), i18n::tr("仅差异和单侧"), i18n::tr("仅相同"), i18n::tr("仅左侧"),
                             i18n::tr("仅右侧"), i18n::tr("仅读取错误"), i18n::tr("左侧较新"), i18n::tr("右侧较新")});
    c.filterCombo->setVisible(false);
    for (QPushButton* button : {c.allButton, c.differencesButton, c.sameButton}) {
        button->setCheckable(true);
        button->setAutoExclusive(true);
        button->setProperty("filterPill", true);
    }
    c.allButton->setChecked(true);
    c.structureButton->setCheckable(true);
    c.structureButton->setChecked(true);
    for (QPushButton* button : {c.pauseOperationsButton, c.retryOperationsButton,
                                c.resumeOperationsButton, c.discardRecoveryButton}) {
        button->setEnabled(false);
    }
    for (QPushButton* menuCommand : {
             c.moveToLeftButton, c.moveToRightButton, c.deleteLeftButton, c.deleteRightButton,
             c.renameLeftButton, c.renameRightButton, c.pauseOperationsButton, c.retryOperationsButton,
             c.resumeOperationsButton, c.discardRecoveryButton}) {
        menuCommand->setVisible(false);
    }
}

QWidget* buildPathBar(const LayoutControls& c)
{
    auto* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    auto* leftPathLabel = new QLabel(i18n::tr("A"), c.owner);
    auto* rightPathLabel = new QLabel(i18n::tr("B"), c.owner);
    leftPathLabel->setObjectName(QStringLiteral("folderLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("folderRightPathSideBadge"));
    for (QLabel* label : {leftPathLabel, rightPathLabel}) {
        label->setAlignment(Qt::AlignCenter);
        label->setFixedWidth(24);
    }
    workflowux::configurePathField(leftPathLabel, c.leftEdit, c.leftButton, i18n::tr("左侧文件夹路径"));
    workflowux::configurePathField(rightPathLabel, c.rightEdit, c.rightButton, i18n::tr("右侧文件夹路径"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(c.leftEdit, 0, 1);
    paths->addWidget(c.leftButton, 0, 2);
    paths->addWidget(rightPathLabel, 0, 3);
    paths->addWidget(c.rightEdit, 0, 4);
    paths->addWidget(c.rightButton, 0, 5);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    auto* pathContent = new QWidget(c.owner);
    pathContent->setLayout(paths);
    return pathContent;
}

QWidget* buildAdvancedPanel(LayoutControls& c)
{
    auto* sessionAdvancedRow = new QWidget(c.owner);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    sessionAdvancedRow->setVisible(false);

    c.alignOverridesButton = new QPushButton(i18n::tr("对齐覆盖规则..."), c.owner);
    c.alignOverridesButton->setObjectName(QStringLiteral("folderAlignOverridesButton"));
    c.alignOverridesButton->setToolTip(i18n::tr("配置正则或通配符文件名映射，将不同名称的左右文件强制对齐比较"));
    c.advancedFiltersButton = new QPushButton(i18n::tr("高级过滤..."), c.owner);
    c.advancedFiltersButton->setObjectName(QStringLiteral("folderAdvancedFiltersButton"));
    c.advancedFiltersButton->setToolTip(i18n::tr("按文件大小范围、修改日期范围与文件属性筛选条目"));

    const auto makeRow = [](const QList<QWidget*>& ws) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);
        for (QWidget* x : ws) {
            if (x) l->addWidget(x);
        }
        l->addStretch(1);
        return w;
    };

    auto* dlg = new SessionRulesDialog(i18n::tr("文件夹比较规则"), c.owner);
    dlg->setObjectName(QStringLiteral("folderRulesDialog"));

    // Tab 1: Name Filters & Advanced Filter (hosts advancedWidget so findChild works)
    auto* t1Lay = new QVBoxLayout(c.advancedWidget);
    t1Lay->setContentsMargins(0, 0, 0, 0);
    t1Lay->setSpacing(10);
    auto* incRow = new QWidget;
    auto* incLay = new QHBoxLayout(incRow);
    incLay->setContentsMargins(0, 0, 0, 0);
    incLay->addWidget(new QLabel(i18n::tr("包含规则")));
    incLay->addWidget(c.includeEdit, 1);
    auto* excRow = new QWidget;
    auto* excLay = new QHBoxLayout(excRow);
    excLay->setContentsMargins(0, 0, 0, 0);
    excLay->addWidget(new QLabel(i18n::tr("排除规则")));
    excLay->addWidget(c.excludeEdit, 1);
    t1Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("名称与目录过滤"), {
        incRow,
        excRow,
        makeRow({c.hiddenCheck, c.emptyDirsCheck}),
        makeRow({c.ignoreFolderStructureCheck, c.advancedFiltersButton})
    }, c.advancedWidget));
    dlg->addTab(i18n::tr("名称过滤"), c.advancedWidget);

    // Tab 2: Comparison Criteria
    auto* t2 = new QWidget(dlg);
    auto* t2Lay = new QVBoxLayout(t2);
    t2Lay->setContentsMargins(0, 0, 0, 0);
    t2Lay->setSpacing(10);
    t2Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("时间与内容校验"), {
        makeRow({c.exactCheck}),
        makeRow({c.modifiedTimeCheck, new QLabel(i18n::tr("容差")), c.modifiedTimeToleranceSpin, c.ignoreDstCheck})
    }, t2));
    QList<QWidget*> proRow1;
    if (c.compareAttributesCheck) proRow1.append(c.compareAttributesCheck);
    if (c.compareSymlinksCheck) proRow1.append(c.compareSymlinksCheck);
    QList<QWidget*> proCards;
    if (!proRow1.isEmpty()) proCards.append(makeRow(proRow1));
    if (c.compareFileVersionsCheck) proCards.append(makeRow({c.compareFileVersionsCheck}));
    t2Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("扩展属性与版本"), proCards, t2));
    dlg->addTab(i18n::tr("比较维度"), t2);

    // Tab 3: Text Rules, Archives & Alignment Overrides
    auto* t3 = new QWidget(dlg);
    auto* t3Lay = new QVBoxLayout(t3);
    t3Lay->setContentsMargins(0, 0, 0, 0);
    t3Lay->setSpacing(10);
    t3Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("按文本规则比较内容"), {
        makeRow({c.rulesCompareCheck}),
        makeRow({c.rulesIgnoreWsCheck, c.rulesIgnoreCaseCheck, c.rulesIgnoreEolCheck}),
        makeRow({c.rulesIgnoreCommentsCheck}),
        makeRow({c.rulesStructuredCheck})
    }, t3));
    TextImportanceRulesPanel::BackingControls folderRulesBacking;
    folderRulesBacking.ignoreRegexBacking = c.rulesIgnoreRegexEdit;
    auto* folderImportancePanel = new TextImportanceRulesPanel(folderRulesBacking, dlg);
    folderImportancePanel->setObjectName(QStringLiteral("folderImportanceRulesPanel"));
    t3Lay->addWidget(folderImportancePanel);
    t3Lay->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("归档展开与对齐覆盖"), {
        makeRow({c.expandArchivesCheck}),
        makeRow({c.alignOverridesButton})
    }, t3));
    dlg->addTab(i18n::tr("文本规则与归档"), t3);

    c.rulesDialog = dlg;
    return sessionAdvancedRow;
}

void applyToolbarIcons(const LayoutControls& c)
{
    setCmdIcon(c.leftButton, apptheme::IconId::Open);
    setCmdIcon(c.rightButton, apptheme::IconId::Open);
    setCmdIcon(c.startButton, apptheme::IconId::Reload);
    setCmdIcon(c.cancelButton, apptheme::IconId::Cancel);
    setCmdIcon(c.allButton, apptheme::IconId::FilterAll);
    setCmdIcon(c.differencesButton, apptheme::IconId::FilterDiff);
    setCmdIcon(c.sameButton, apptheme::IconId::FilterSame);
    setCmdIcon(c.structureButton, apptheme::IconId::Structure);
    setCmdIcon(c.contentCompareButton, apptheme::IconId::TextCompare);
    setCmdIcon(c.previewToggleButton, apptheme::IconId::File);
    if (c.findInFilesButton) setCmdIcon(c.findInFilesButton, apptheme::IconId::Search);
    setCmdIcon(c.filtersButton, apptheme::IconId::Rules);
    setCmdIcon(c.expandButton, apptheme::IconId::ExpandAll);
    setCmdIcon(c.collapseButton, apptheme::IconId::CollapseAll);
    setCmdIcon(c.refreshButton, apptheme::IconId::Reload);
    setCmdIcon(c.exportButton, apptheme::IconId::Save);
    if (c.snapshotButton) setCmdIcon(c.snapshotButton, apptheme::IconId::FolderCompare);
    setCmdIcon(c.copyToLeftButton, apptheme::IconId::CopyLeft);
    setCmdIcon(c.copyToRightButton, apptheme::IconId::CopyRight);
    setCmdIcon(c.syncButton, apptheme::IconId::Sync);
}

ResponsiveCommandBar* buildCommandBar(const LayoutControls& c)
{
    auto* controls = new ResponsiveCommandBar(QStringLiteral("folderCommandBar"), c.owner);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveCompactWidth", 1040);
    controls->setProperty("responsiveWideWidth", 1360);
    auto* filterSeg = new SegmentedGroup(c.owner);
    filterSeg->setObjectName(QStringLiteral("folderFilterSegment"));
    filterSeg->setButtons({c.allButton, c.differencesButton, c.sameButton});
    controls->addWidget(filterSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(c.advancedButton, ResponsiveCommandBar::Essential, i18n::tr("规则"));
    if (c.previewToggleButton) {
        controls->addButton(c.previewToggleButton, ResponsiveCommandBar::Secondary);
    }
    if (c.findInFilesButton) {
        controls->addButton(c.findInFilesButton, ResponsiveCommandBar::Secondary);
    }
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    c.pairedResults->attachNav(controls);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(c.copyToLeftButton, ResponsiveCommandBar::Secondary);
    controls->addButton(c.copyToRightButton, ResponsiveCommandBar::Secondary);
    controls->addButton(c.syncButton, ResponsiveCommandBar::Secondary);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(c.startButton, ResponsiveCommandBar::Essential, i18n::tr("重新比较"));
    controls->addButton(c.cancelButton, ResponsiveCommandBar::Essential, i18n::tr("取消"));
    workflowux::bindReloadCancelSlot(c.startButton, c.cancelButton, false);
    // Low-frequency folder commands are organized cleanly in the "更多" overflow menu (BC5 core bar).
    controls->addButton(c.structureButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c.contentCompareButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c.filtersButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c.expandButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c.collapseButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c.refreshButton, ResponsiveCommandBar::OverflowOnly);
    if (c.snapshotButton) controls->addButton(c.snapshotButton, ResponsiveCommandBar::OverflowOnly);
    controls->addButton(c.exportButton, ResponsiveCommandBar::OverflowOnly);
    if (c.filterBar) {
        controls->addSeparator(ResponsiveCommandBar::Secondary);
        controls->addAuxiliaryWidget(c.filterBar, ResponsiveCommandBar::Secondary);
    }
    return controls;
}

void configurePairedTableViews(PairedResultView* pairedResults)
{
    pairedResults->setProperty("sessionSection", QStringLiteral("content"));
    const QFontMetrics monoFm(apptheme::monoFont(9));
    const int sizeColW = qMax(96, monoFm.horizontalAdvance(QStringLiteral("999.99 MB")) + 22);
    const int timeColW = qMax(164, monoFm.horizontalAdvance(QStringLiteral("2026-12-31 23:59:59")) + 22);
    for (QTableView* view : {pairedResults->leftView(), pairedResults->rightView()}) {
        const QFontMetrics fm = view->fontMetrics();
        const int maxStatusTextW = std::max({
            fm.horizontalAdvance(i18n::tr("右侧较新")),
            fm.horizontalAdvance(i18n::tr("左侧较新")),
            fm.horizontalAdvance(i18n::tr("仅右侧"))
        });
        // Account for leading decoration icon (16px) + icon gap + horizontal item padding.
        const int statusColW = qMax(88, maxStatusTextW + 44);
        view->verticalHeader()->setDefaultSectionSize(26);
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, statusColW);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->setColumnWidth(2, sizeColW);
        view->setColumnWidth(3, sizeColW);
        view->setColumnWidth(4, timeColW);
        view->setColumnWidth(5, timeColW);
        view->setColumnWidth(6, 96);
        view->setColumnWidth(7, 140);
    }
}

void applyRunningControls(const LayoutControls& c, bool running, bool hasEntries, bool opRunning)
{
    for (QWidget* w : {static_cast<QWidget*>(c.leftEdit), static_cast<QWidget*>(c.rightEdit),
                       static_cast<QWidget*>(c.leftButton), static_cast<QWidget*>(c.rightButton),
                       static_cast<QWidget*>(c.includeEdit), static_cast<QWidget*>(c.excludeEdit),
                       static_cast<QWidget*>(c.exactCheck), static_cast<QWidget*>(c.hiddenCheck),
                       static_cast<QWidget*>(c.emptyDirsCheck), static_cast<QWidget*>(c.modifiedTimeCheck),
                       static_cast<QWidget*>(c.ignoreDstCheck), static_cast<QWidget*>(c.rulesCompareCheck),
                       static_cast<QWidget*>(c.expandArchivesCheck), static_cast<QWidget*>(c.compareAttributesCheck),
                       static_cast<QWidget*>(c.compareSymlinksCheck), static_cast<QWidget*>(c.compareFileVersionsCheck),
                       static_cast<QWidget*>(c.alignOverridesButton), static_cast<QWidget*>(c.advancedFiltersButton),
                       static_cast<QWidget*>(c.modifiedTimeToleranceSpin)}) {
        if (w) w->setEnabled(!running);
    }
    const bool enableRulesSub = !running && c.rulesCompareCheck && c.rulesCompareCheck->isChecked();
    for (QCheckBox* sub : {c.rulesIgnoreWsCheck, c.rulesIgnoreCaseCheck, c.rulesIgnoreEolCheck,
                           c.rulesIgnoreCommentsCheck, c.rulesStructuredCheck}) {
        if (sub) sub->setEnabled(enableRulesSub);
    }
    if (c.rulesIgnoreRegexEdit) c.rulesIgnoreRegexEdit->setEnabled(enableRulesSub);
    if (c.filterBar) c.filterBar->setControlsEnabled(!running);
    if (c.touchButton) c.touchButton->setEnabled(!running && hasEntries);
    if (c.filterCombo) c.filterCombo->setEnabled(!running && hasEntries);
    for (QPushButton* button : {c.structureButton, c.filtersButton, c.expandButton, c.collapseButton, c.refreshButton}) {
        if (button) button->setEnabled(!running && (button == c.filtersButton || button == c.structureButton || hasEntries));
    }
    if (c.exportButton) c.exportButton->setEnabled(!running && hasEntries);
    if (c.findInFilesButton) c.findInFilesButton->setEnabled(!running && hasEntries);
    if (c.snapshotButton) c.snapshotButton->setEnabled(!running);
    workflowux::bindReloadCancelSlot(c.startButton, c.cancelButton, running);
    if (c.pauseOperationsButton) c.pauseOperationsButton->setEnabled(running && opRunning);
    if (c.retryOperationsButton) c.retryOperationsButton->setEnabled(false);
    if (c.resumeOperationsButton) c.resumeOperationsButton->setEnabled(false);
    if (c.discardRecoveryButton) c.discardRecoveryButton->setEnabled(false);
    if (running) {
        for (QPushButton* button : {c.copyToLeftButton, c.copyToRightButton, c.moveToLeftButton, c.moveToRightButton,
                                    c.deleteLeftButton, c.deleteRightButton, c.renameLeftButton, c.renameRightButton}) {
            if (button) button->setEnabled(false);
        }
        if (c.syncButton) c.syncButton->setEnabled(false);
    }
}

} // namespace foldercomparewidgets
