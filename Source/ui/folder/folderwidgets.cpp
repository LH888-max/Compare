#include "folderwidgets.h"
#include "apptheme.h"
#include "pairedresultview.h"

#include <QAbstractItemModel>
#include <QContextMenuEvent>
#include <QHeaderView>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTableView>
#include <QToolButton>
#include <QToolTip>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QColor spineSymbolColor(int kind, bool dark)
{
    switch (kind) {
    case FolderStatusSpine::Equal:
        return dark ? QColor(120, 134, 154) : QColor(148, 163, 184);
    case FolderStatusSpine::LeftToRight:
        return dark ? QColor(96, 165, 250) : QColor(37, 99, 235);
    case FolderStatusSpine::RightToLeft:
        return dark ? QColor(192, 132, 252) : QColor(126, 34, 206);
    case FolderStatusSpine::ErrorOrDelete:
        return dark ? QColor(251, 191, 36) : QColor(217, 119, 6);
    case FolderStatusSpine::Different:
    default:
        return dark ? QColor(248, 113, 113) : QColor(220, 38, 38);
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
    setAccessibleName(text("对比状态与同步方向脊柱列"));
    setToolTip(text("状态与同步方向（= 相同，≠ 不同，→ 左到右，← 右到左，× 错误或删除）"));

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
    const bool dark = pal.color(QPalette::Base).lightnessF() < 0.5;
    const QColor borderColor = dark ? QColor(58, 66, 80) : QColor(212, 220, 230);
    const QColor baseBg = dark ? QColor(28, 32, 40) : QColor(246, 248, 251);
    p.fillRect(rect(), baseBg);

    const int topY = headerHeight();
    if (topY > 0) {
        const QRect hdrRect(0, 0, width(), topY);
        p.fillRect(hdrRect, dark ? QColor(36, 42, 52) : QColor(238, 242, 247));
        p.setPen(borderColor);
        p.drawLine(0, topY - 1, width() - 1, topY - 1);
        p.setPen(dark ? QColor(196, 204, 218) : QColor(71, 85, 105));
        QFont hdrFont = font();
        hdrFont.setBold(true);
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
                QToolTip::showText(helpEvent->globalPos(), tip, this);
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
    setFixedHeight(26);

    upButton_->setObjectName(QStringLiteral("folderBreadcrumbUp"));
    upButton_->setText(text("↑ 上级"));
    upButton_->setAutoRaise(true);
    upButton_->setToolTip(text("返回上一级基准文件夹 (Alt+Up)"));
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
    while (QLayoutItem* item = trailLayout_->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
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
            btn->setToolTip(text("切换到此级基准文件夹"));
            connect(btn, &QToolButton::clicked, this, [this, i]() {
                emit levelSelected(i);
            });
        }
        trailLayout_->addWidget(btn);
    }
    trailLayout_->addStretch(1);
    show();
}
