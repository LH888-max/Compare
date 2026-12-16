#include "pairedresultview.h"
#include "apptheme.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QHeaderView>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdlib>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

class ResultItemDelegate : public QStyledItemDelegate {
public:
    explicit ResultItemDelegate(QObject* parent)
        : QStyledItemDelegate(parent)
    {
        setObjectName(QStringLiteral("pairedResultItemDelegate"));
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem adjusted(option);
        initStyleOption(&adjusted, index);
        const QBrush background = adjusted.backgroundBrush;
        const bool selected = option.state & QStyle::State_Selected;
        const QAbstractItemView* view = qobject_cast<const QAbstractItemView*>(option.widget);
        if (!view && option.widget) {
            view = qobject_cast<const QAbstractItemView*>(option.widget->parentWidget());
        }
        const bool current = selected && view && view->currentIndex().row() == index.row();
        const int missingSide = index.data(PairedResultView::MissingSideRole).toInt();
        const int viewSide = view ? view->property("pairedSide").toInt() : 0;
        const bool blankMissingPath = missingSide != 0 && missingSide == viewSide
            && index.column() == 1;
        if (blankMissingPath) {
            const bool dark = adjusted.palette.color(QPalette::Base).lightnessF() < 0.5;
            if (selected) {
                const QBrush additionalBrush = view ? view->palette().highlight()
                                                    : adjusted.palette.highlight();
                painter->fillRect(option.rect,
                                  current ? QBrush(apptheme::accentSoftColor(dark))
                                          : additionalBrush);
                if (current && option.rect.left() <= 1) {
                    painter->fillRect(QRect(option.rect.left(), option.rect.top(),
                                            3, option.rect.height()),
                                      apptheme::accentColor(dark));
                }
                painter->save();
                painter->setClipRect(option.rect);
                painter->setPen(QColor(71, 85, 105, 140));
                for (int x = option.rect.left() - option.rect.height();
                     x < option.rect.right(); x += 6) {
                    painter->drawLine(x, option.rect.bottom(),
                                      x + option.rect.height(), option.rect.top());
                }
                painter->restore();
            } else {
                painter->fillRect(
                    option.rect,
                    QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern));
            }
            return;
        }
        if (selected || background.style() != Qt::NoBrush) {
            const bool dark = adjusted.palette.color(QPalette::Base).lightnessF() < 0.5;
            const QBrush additionalBrush = view ? view->palette().highlight()
                                                : adjusted.palette.highlight();
            const QColor additionalText = view ? view->palette().color(QPalette::HighlightedText)
                                               : adjusted.palette.color(QPalette::HighlightedText);
            const QBrush fill = current ? QBrush(apptheme::accentSoftColor(dark))
                : selected ? additionalBrush
                           : background;
            const bool fillIsDark = fill.color().isValid() && fill.color().lightnessF() < 0.45;
            const QColor textColor = current
                ? (dark ? QColor(232, 236, 244) : QColor(30, 41, 59))
                : selected
                    ? additionalText
                    : (fillIsDark ? QColor(235, 240, 247) : QColor(24, 33, 47));
            adjusted.palette.setColor(QPalette::Text, textColor);
            adjusted.palette.setColor(QPalette::HighlightedText, textColor);
            painter->fillRect(option.rect, fill);
            if (current && option.rect.left() <= 1) {
                painter->fillRect(QRect(option.rect.left(), option.rect.top(),
                                        3, option.rect.height()),
                                  apptheme::accentColor(dark));
            }
            adjusted.backgroundBrush = Qt::NoBrush;
            adjusted.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
            adjusted.features &= ~QStyleOptionViewItem::Alternate;
        }
        const int badgeKind = index.data(PairedResultView::BadgeRole).toInt();
        if (badgeKind > PairedResultView::NoBadge && !adjusted.text.isEmpty()) {
            const bool dark = adjusted.palette.color(QPalette::Base).lightnessF() < 0.5;
            QColor pillBg;
            QColor pillBorder;
            QColor dotColor;
            QColor pillText;
            QString prefix = QString::fromUtf8("● ");
            switch (badgeKind) {
            case PairedResultView::EqualBadge:
                pillBg = dark ? QColor(22, 62, 44) : QColor(220, 252, 231);
                pillBorder = dark ? QColor(34, 120, 78) : QColor(134, 239, 172);
                dotColor = dark ? QColor(74, 222, 128) : QColor(22, 163, 74);
                pillText = dark ? QColor(187, 247, 208) : QColor(21, 128, 61);
                prefix = QString::fromUtf8("✓ ");
                break;
            case PairedResultView::LeftBadge:
                pillBg = dark ? QColor(28, 52, 86) : QColor(219, 234, 254);
                pillBorder = dark ? QColor(59, 108, 176) : QColor(147, 197, 253);
                dotColor = dark ? QColor(96, 165, 250) : QColor(37, 99, 235);
                pillText = dark ? QColor(191, 219, 254) : QColor(29, 78, 216);
                break;
            case PairedResultView::RightBadge:
                pillBg = dark ? QColor(54, 38, 86) : QColor(243, 232, 255);
                pillBorder = dark ? QColor(109, 76, 176) : QColor(216, 180, 254);
                dotColor = dark ? QColor(192, 132, 252) : QColor(147, 51, 234);
                pillText = dark ? QColor(233, 213, 255) : QColor(107, 33, 168);
                break;
            case PairedResultView::WarnBadge:
                pillBg = dark ? QColor(74, 54, 20) : QColor(254, 243, 199);
                pillBorder = dark ? QColor(146, 102, 28) : QColor(252, 211, 77);
                dotColor = dark ? QColor(251, 191, 36) : QColor(217, 119, 6);
                pillText = dark ? QColor(253, 230, 138) : QColor(146, 64, 14);
                break;
            case PairedResultView::DiffBadge:
            default:
                pillBg = dark ? QColor(82, 32, 40) : QColor(254, 226, 226);
                pillBorder = dark ? QColor(168, 62, 74) : QColor(252, 165, 165);
                dotColor = dark ? QColor(248, 113, 113) : QColor(220, 38, 38);
                pillText = dark ? QColor(254, 202, 202) : QColor(185, 28, 28);
                break;
            }
            const QRect pillRect = option.rect.adjusted(6, 3, -5, -3);
            if (pillRect.width() > 16 && pillRect.height() >= 12) {
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing, true);
                const qreal radius = pillRect.height() / 2.0;
                painter->setPen(QPen(pillBorder, 1.0));
                painter->setBrush(pillBg);
                painter->drawRoundedRect(pillRect, radius, radius);

                QFont badgeFont = adjusted.font;
                if (badgeFont.pointSize() > 8) {
                    badgeFont.setPointSize(badgeFont.pointSize() - 1);
                }
                badgeFont.setWeight(QFont::Medium);
                painter->setFont(badgeFont);
                const QString label = painter->fontMetrics().elidedText(
                    prefix + adjusted.text, Qt::ElideRight, pillRect.width() - 8);
                painter->setPen(pillText);
                painter->drawText(pillRect.adjusted(4, 0, -4, 0), Qt::AlignCenter, label);
                Q_UNUSED(dotColor);
                painter->restore();
                return;
            }
        }

        QStyle* style = adjusted.widget ? adjusted.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &adjusted, painter, adjusted.widget);

        if (!(option.state & QStyle::State_Selected)
            || background.style() == Qt::NoBrush
            || background.style() == Qt::SolidPattern) {
            return;
        }
        painter->save();
        painter->setClipRect(option.rect);
        painter->setPen(QColor(71, 85, 105, 190));
        for (int x = option.rect.left() - option.rect.height();
             x < option.rect.right(); x += 6) {
            painter->drawLine(x, option.rect.bottom(),
                              x + option.rect.height(), option.rect.top());
        }
        painter->restore();
    }

    bool helpEvent(QHelpEvent* event,
                   QAbstractItemView* view,
                   const QStyleOptionViewItem& option,
                   const QModelIndex& index) override
    {
        if (!event || !view || !index.isValid()
            || event->type() != QEvent::ToolTip) {
            return QStyledItemDelegate::helpEvent(event, view, option, index);
        }
        QString tooltip = index.data(Qt::ToolTipRole).toString();
        if (tooltip.isEmpty()) {
            QStyleOptionViewItem adjusted(option);
            initStyleOption(&adjusted, index);
            const QRect textRect = view->style()->subElementRect(
                QStyle::SE_ItemViewItemText, &adjusted, view);
            if (adjusted.fontMetrics.horizontalAdvance(adjusted.text)
                > textRect.width()) {
                tooltip = adjusted.text;
            }
        }
        if (tooltip.isEmpty()) {
            return false;
        }
        QToolTip::showText(event->globalPos(), tooltip, view, option.rect);
        return true;
    }
};

class EmptyTable : public QTableView {
public:
    explicit EmptyTable(QWidget* parent)
        : QTableView(parent), emptyStateText_(text("尚未开始比较"))
    {
        setProperty("emptyStateText", emptyStateText_);
        setAccessibleDescription(emptyStateText_);
    }

    void setEmptyText(const QString& emptyStateText)
    {
        emptyStateText_ = emptyStateText;
        setProperty("emptyStateText", emptyStateText_);
        setAccessibleDescription(emptyStateText_);
        viewport()->update();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QTableView::paintEvent(event);
        if (!model() || model()->rowCount() != 0 || emptyStateText_.isEmpty()) {
            return;
        }
        QPainter painter(viewport());
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(viewport()->rect().adjusted(24, 24, -24, -24),
                         Qt::AlignCenter | Qt::TextWordWrap,
                         emptyStateText_);
    }

private:
    QString emptyStateText_;
};

void configureTable(QTableView* table)
{
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setSortingEnabled(true);
    table->setWordWrap(false);
    table->setTextElideMode(Qt::ElideMiddle);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(28);
    table->horizontalHeader()->setMinimumSectionSize(48);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setItemDelegate(new ResultItemDelegate(table));
}

class RowDifferenceOverview : public QWidget {
public:
    explicit RowDifferenceOverview(QTableView* view, QWidget* parent)
        : QWidget(parent), view_(view), model_(0), role_(Qt::UserRole + 1)
    {
        setFixedWidth(18);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(text("差异概览"));
        setToolTip(text("差异概览：点击色块跳转到对应差异"));
        connect(view_->verticalScrollBar(), &QScrollBar::valueChanged,
                this, QOverload<>::of(&QWidget::update));
        connect(view_->verticalScrollBar(), &QScrollBar::rangeChanged,
                this, QOverload<>::of(&QWidget::update));
    }

    void setModel(QAbstractItemModel* model)
    {
        model_ = model;
        rebuildCache();
    }

    void setRole(int role)
    {
        role_ = role;
        rebuildCache();
    }

    void rebuildCache()
    {
        diffRows_.clear();
        totalRows_ = model_ ? model_->rowCount() : 0;
        if (model_ && totalRows_ > 0) {
            for (int row = 0; row < totalRows_; ++row) {
                if (model_->index(row, 0).data(role_).toBool()) {
                    diffRows_.append(row);
                }
            }
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const QPalette colors = view_->palette();
        painter.fillRect(rect(), colors.color(QPalette::Base));
        const QRect lane = rect().adjusted(5, 2, -5, -2);
        painter.fillRect(lane, colors.color(QPalette::AlternateBase));
        if (!model_ || totalRows_ <= 0) {
            return;
        }
        const int rows = totalRows_;
        const int current = view_->currentIndex().row();
        const bool dark = colors.color(QPalette::Base).lightnessF() < 0.5;
        const QColor curColor = apptheme::accentColor(dark);
        const QColor diffColor = dark ? QColor(248, 113, 113) : QColor(239, 68, 68);
        int lastY = -1;
        int currentY = -1;
        int currentH = 2;
        for (int row : diffRows_) {
            const int y = lane.top() + static_cast<int>(qint64(row) * lane.height() / rows);
            const int nextY = lane.top() + static_cast<int>(qint64(row + 1) * lane.height() / rows);
            const int h = (std::max)(2, nextY - y);
            if (row == current) {
                currentY = y;
                currentH = h;
                continue;
            }
            if (y == lastY && h <= 2) {
                continue;
            }
            lastY = y;
            painter.fillRect(lane.left(), y, lane.width(), h, diffColor);
        }
        if (currentY >= 0) {
            painter.fillRect(lane.left(), currentY, lane.width(), currentH, curColor);
        }
        QScrollBar* scroll = view_->verticalScrollBar();
        const qint64 range = qint64(scroll->maximum()) - scroll->minimum() + scroll->pageStep();
        if (range > 0) {
            const int top = lane.top() + static_cast<int>(
                (qint64(scroll->value()) - scroll->minimum()) * lane.height() / range);
            const int height = (std::max)(8, static_cast<int>(qint64(scroll->pageStep()) * lane.height() / range));
            painter.setPen(colors.color(QPalette::Mid));
            painter.drawRect(QRect(lane.left() - 2, top,
                                   lane.width() + 3,
                                   (std::min)(height, lane.bottom() - top + 1)));
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (!model_ || event->button() != Qt::LeftButton || totalRows_ <= 0 || diffRows_.isEmpty()) {
            return;
        }
        const QRect lane = rect().adjusted(5, 2, -5, -2);
        const int approximate = qBound(0,
            static_cast<int>(qint64(event->position().toPoint().y() - lane.top()) * totalRows_
                / (std::max)(1, lane.height())),
            totalRows_ - 1);
        auto it = std::lower_bound(diffRows_.cbegin(), diffRows_.cend(), approximate);
        int bestRow = -1;
        if (it == diffRows_.cbegin()) {
            bestRow = *it;
        } else if (it == diffRows_.cend()) {
            bestRow = diffRows_.last();
        } else {
            const int hi = *it;
            const int lo = *(it - 1);
            bestRow = (approximate - lo <= hi - approximate) ? lo : hi;
        }
        if (bestRow >= 0) {
            const QModelIndex index = model_->index(bestRow, 0);
            view_->setCurrentIndex(index);
            view_->selectRow(bestRow);
            view_->scrollTo(index, QAbstractItemView::PositionAtCenter);
        }
    }

private:
    QTableView* view_;
    QAbstractItemModel* model_;
    int role_;
    QVector<int> diffRows_;
    int totalRows_ = 0;
};

} // namespace

PairedResultView::PairedResultView(QWidget* parent)
    : QWidget(parent),
      navRow_(new QWidget(this)),
      titleRow_(new QWidget(this)),
      leftTitle_(new QLabel(text("左侧 A"), this)),
      rightTitle_(new QLabel(text("右侧 B"), this)),
      navigationLabel_(new QLabel(text("尚未开始比较"), this)),
      previousButton_(new QPushButton(text("上一处"), this)),
      nextButton_(new QPushButton(text("下一处"), this)),
      leftView_(new EmptyTable(this)),
      rightView_(new EmptyTable(this)),
      overview_(new RowDifferenceOverview(leftView_, this)),
      model_(0),
      differenceRole_(Qt::UserRole + 1),
      resultAvailable_(false)
{
    setObjectName(QStringLiteral("pairedResultView"));
    leftTitle_->setObjectName(QStringLiteral("pairedLeftTitle"));
    rightTitle_->setObjectName(QStringLiteral("pairedRightTitle"));
    navigationLabel_->setObjectName(QStringLiteral("pairedDifferencePosition"));
    previousButton_->setObjectName(QStringLiteral("pairedPreviousDifference"));
    nextButton_->setObjectName(QStringLiteral("pairedNextDifference"));
    leftView_->setObjectName(QStringLiteral("pairedLeftResults"));
    rightView_->setObjectName(QStringLiteral("pairedRightResults"));
    overview_->setObjectName(QStringLiteral("pairedDifferenceOverview"));
    previousButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    previousButton_->setIconSize(QSize(14, 14));
    nextButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    nextButton_->setIconSize(QSize(14, 14));
    previousButton_->setProperty("compactAction", true);
    nextButton_->setProperty("compactAction", true);
    workflowux::bindCustomShortcut(previousButton_, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    workflowux::bindCustomShortcut(nextButton_, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    previousButton_->setToolTip(text("上一处差异 (F7)"));
    nextButton_->setToolTip(text("下一处差异 (F8)"));
    previousButton_->setAccessibleName(text("上一处差异"));
    nextButton_->setAccessibleName(text("下一处差异"));
    navigationLabel_->setAccessibleName(text("差异位置"));
    leftView_->setAccessibleName(text("左侧比较结果"));
    rightView_->setAccessibleName(text("右侧比较结果"));
    previousButton_->setAutoDefault(false);
    nextButton_->setAutoDefault(false);
    leftTitle_->setStyleSheet(QStringLiteral("font-weight: 600;"));
    rightTitle_->setStyleSheet(QStringLiteral("font-weight: 600;"));

    configureTable(leftView_);
    configureTable(rightView_);
    leftView_->setProperty("pairedSide", 1);
    rightView_->setProperty("pairedSide", 2);

    QHBoxLayout* titles = new QHBoxLayout(titleRow_);
    titles->setContentsMargins(21, 0, 0, 0);
    titles->addWidget(leftTitle_, 1);
    titles->addWidget(rightTitle_, 1);

    splitter_ = new QSplitter(Qt::Horizontal, this);
    splitter_->setObjectName(QStringLiteral("pairedResultSplitter"));
    splitter_->setChildrenCollapsible(false);
    splitter_->setHandleWidth(6);
    splitter_->setOpaqueResize(true);
    splitter_->addWidget(leftView_);
    splitter_->addWidget(rightView_);
    splitter_->setStretchFactor(0, 1);
    splitter_->setStretchFactor(1, 1);

    QHBoxLayout* navigation = new QHBoxLayout(navRow_);
    navigation->setContentsMargins(0, 0, 0, 0);
    navigation->setSpacing(4);
    navigation->addWidget(nextButton_);
    navigation->addWidget(previousButton_);
    navigation->addWidget(navigationLabel_);
    navigation->addStretch(1);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(navRow_);
    layout->addWidget(titleRow_);
    QHBoxLayout* content = new QHBoxLayout;
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(3);
    content->addWidget(overview_);
    content->addWidget(splitter_, 1);
    layout->addLayout(content, 1);

    connect(previousButton_, &QPushButton::clicked,
            this, &PairedResultView::selectPreviousDifference);
    connect(nextButton_, &QPushButton::clicked,
            this, &PairedResultView::selectNextDifference);
    connect(leftView_, &QTableView::doubleClicked, this,
            [this](const QModelIndex& index) {
                emit rowActivated(index.row(), index.column());
            });
    connect(rightView_, &QTableView::doubleClicked, this,
            [this](const QModelIndex& index) {
                emit rowActivated(index.row(), index.column());
            });
    connect(leftView_->verticalScrollBar(), &QScrollBar::valueChanged,
            rightView_->verticalScrollBar(), &QScrollBar::setValue);
    connect(rightView_->verticalScrollBar(), &QScrollBar::valueChanged,
            leftView_->verticalScrollBar(), &QScrollBar::setValue);

    const auto copyRowText = [this](QTableView* view) {
        if (!model_ || !view) return;
        const QModelIndex cur = view->currentIndex();
        if (!cur.isValid()) return;
        const int viewSide = view->property("pairedSide").toInt();
        QStringList cells;
        for (int col = 0; col < model_->columnCount(); ++col) {
            if (view->isColumnHidden(col)) continue;
            const QModelIndex cellIdx = model_->index(cur.row(), col);
            const int missingSide = cellIdx.data(PairedResultView::MissingSideRole).toInt();
            if (col == 1 && missingSide != 0 && missingSide == viewSide) {
                cells.append(QString());
            } else {
                cells.append(cellIdx.data(Qt::DisplayRole).toString());
            }
        }
        if (QClipboard* cb = QApplication::clipboard()) {
            cb->setText(cells.join(QLatin1Char('\t')));
        }
    };
    for (QTableView* view : {leftView_, rightView_}) {
        view->setContextMenuPolicy(Qt::CustomContextMenu);
        for (Qt::Key key : {Qt::Key_Return, Qt::Key_Enter}) {
            QShortcut* actSc = new QShortcut(QKeySequence(key), view);
            actSc->setContext(Qt::WidgetWithChildrenShortcut);
            connect(actSc, &QShortcut::activated, this, [this, view]() {
                const QModelIndex cur = view->currentIndex();
                if (cur.isValid()) {
                    emit rowActivated(cur.row(), cur.column());
                }
            });
        }
        QShortcut* copySc = new QShortcut(QKeySequence::Copy, view);
        copySc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(copySc, &QShortcut::activated, this, [view, copyRowText]() {
            copyRowText(view);
        });
        connect(view, &QWidget::customContextMenuRequested, this,
                [this, view, copyRowText](const QPoint& pos) {
            if (!model_) return;
            const QModelIndex idx = view->indexAt(pos);
            const int viewSide = view->property("pairedSide").toInt();
            QMenu menu(view);
            if (idx.isValid() && menuHook_) {
                menuHook_(menu, idx.row(), viewSide);
                if (!menu.actions().isEmpty()) {
                    menu.addSeparator();
                }
            }
            if (idx.isValid()) {
                const int missingSide = idx.data(PairedResultView::MissingSideRole).toInt();
                const QString cellText = (idx.column() == 1 && missingSide != 0 && missingSide == viewSide)
                    ? QString() : idx.data(Qt::DisplayRole).toString();
                QAction* copyCell = menu.addAction(text("复制单元格"));
                copyCell->setEnabled(!cellText.isEmpty());
                connect(copyCell, &QAction::triggered, this, [cellText]() {
                    if (QClipboard* cb = QApplication::clipboard()) {
                        cb->setText(cellText);
                    }
                });
                QAction* copyRow = menu.addAction(text("复制整行 (Ctrl+C)"));
                connect(copyRow, &QAction::triggered, this, [view, copyRowText]() {
                    copyRowText(view);
                });
                menu.addSeparator();
            }
            QAction* prevAct = menu.addAction(text("上一处差异 (F7)"));
            prevAct->setEnabled(previousButton_->isEnabled());
            connect(prevAct, &QAction::triggered, this, &PairedResultView::selectPreviousDifference);
            QAction* nextAct = menu.addAction(text("下一处差异 (F8)"));
            nextAct->setEnabled(nextButton_->isEnabled());
            connect(nextAct, &QAction::triggered, this, &PairedResultView::selectNextDifference);
            menu.exec(view->viewport()->mapToGlobal(pos));
        });
    }
    refreshNavigation();
}

void PairedResultView::setModel(QAbstractItemModel* model)
{
    model_ = model;
    leftView_->setModel(model);
    rightView_->setModel(model);
    if (model) {
        QItemSelectionModel* selection = new QItemSelectionModel(model, this);
        leftView_->setSelectionModel(selection);
        rightView_->setSelectionModel(selection);
        connect(selection, &QItemSelectionModel::selectionChanged,
                this, &PairedResultView::updateNavigationLabel);
        connect(selection, &QItemSelectionModel::selectionChanged,
                overview_, QOverload<>::of(&QWidget::update));
        connect(model, &QAbstractItemModel::modelReset, this, &PairedResultView::refreshNavigation);
        connect(model, &QAbstractItemModel::layoutChanged,
                this, &PairedResultView::refreshNavigation);
        connect(model, &QAbstractItemModel::rowsInserted,
                this, &PairedResultView::refreshNavigation);
        connect(model, &QAbstractItemModel::rowsRemoved,
                this, &PairedResultView::refreshNavigation);
        connect(model, &QAbstractItemModel::dataChanged,
                this, &PairedResultView::refreshNavigation);
    }
    static_cast<RowDifferenceOverview*>(overview_)->setModel(model);
    refreshNavigation();
}

void PairedResultView::setSideTitles(const QString& leftTitle,
                                     const QString& rightTitle)
{
    leftTitle_->setText(leftTitle);
    rightTitle_->setText(rightTitle);
    leftView_->setAccessibleName(leftTitle + text("结果"));
    rightView_->setAccessibleName(rightTitle + text("结果"));
}

void PairedResultView::setVisibleColumns(const QList<int>& leftColumns,
                                         const QList<int>& rightColumns)
{
    if (!model_) {
        return;
    }
    for (int column = 0; column < model_->columnCount(); ++column) {
        leftView_->setColumnHidden(column, !leftColumns.contains(column));
        rightView_->setColumnHidden(column, !rightColumns.contains(column));
    }
}

void PairedResultView::setDifferenceRole(int role)
{
    differenceRole_ = role;
    static_cast<RowDifferenceOverview*>(overview_)->setRole(role);
    refreshNavigation();
}

void PairedResultView::setEmptyText(const QString& emptyStateText)
{
    resultAvailable_ = true;
    static_cast<EmptyTable*>(leftView_)->setEmptyText(emptyStateText);
    static_cast<EmptyTable*>(rightView_)->setEmptyText(emptyStateText);
}
void PairedResultView::setResultAvailable(bool available)
{
    resultAvailable_ = available;
    updateNavigationLabel();
}

void PairedResultView::refreshNavigation()
{
    static_cast<RowDifferenceOverview*>(overview_)->rebuildCache();
    updateNavigationLabel();
}

void PairedResultView::selectFirstDifference()
{
    const QList<int> rows = differenceRows();
    if (rows.isEmpty()) {
        return;
    }
    selectRow(rows.first());
}

bool PairedResultView::selectRow(int row)
{
    if (!model_ || row < 0 || row >= model_->rowCount()) {
        return false;
    }
    const QModelIndex index = model_->index(row, 0);
    leftView_->setCurrentIndex(index);
    leftView_->selectRow(row);
    leftView_->scrollTo(index, QAbstractItemView::PositionAtCenter);
    rightView_->scrollTo(index, QAbstractItemView::PositionAtCenter);
    updateNavigationLabel();
    return true;
}

void PairedResultView::setMenuHook(MenuHook hook) { menuHook_ = std::move(hook); }
void PairedResultView::setCenterWidget(QWidget* widget)
{
    if (centerWidget_ == widget || !splitter_) return;
    if (centerWidget_) {
        centerWidget_->hide();
        centerWidget_->setParent(nullptr);
    }
    centerWidget_ = widget;
    if (!widget) return;
    splitter_->setHandleWidth(3);
    splitter_->insertWidget(1, widget);
    splitter_->setCollapsible(1, false);
    splitter_->setStretchFactor(0, 1);
    splitter_->setStretchFactor(1, 0);
    splitter_->setStretchFactor(2, 1);
}

void PairedResultView::attachNav(ResponsiveCommandBar* bar)
{
    if (!bar) {
        return;
    }
    if (QLayout* navLayout = navRow_->layout()) {
        navLayout->removeWidget(nextButton_);
        navLayout->removeWidget(previousButton_);
        navLayout->removeWidget(navigationLabel_);
    }
    navRow_->hide();
    titleRow_->hide();
    bar->addButton(nextButton_, ResponsiveCommandBar::Essential, text("下一处"));
    bar->addButton(previousButton_, ResponsiveCommandBar::Essential, text("上一处"));
    bar->addAuxiliaryWidget(navigationLabel_, ResponsiveCommandBar::Secondary);
    workflowux::setShellAction(nextButton_, workflowux::ShellNextDifference);
    workflowux::setShellAction(previousButton_, workflowux::ShellPreviousDifference);
}

QTableView* PairedResultView::leftView() const { return leftView_; }
QTableView* PairedResultView::rightView() const { return rightView_; }
void PairedResultView::selectPreviousDifference() { selectDifference(-1); }
void PairedResultView::selectNextDifference() { selectDifference(1); }

QList<int> PairedResultView::differenceRows() const
{
    QList<int> rows;
    if (!model_) {
        return rows;
    }
    for (int row = 0; row < model_->rowCount(); ++row) {
        if (model_->index(row, 0).data(differenceRole_).toBool()) {
            rows.append(row);
        }
    }
    return rows;
}

void PairedResultView::selectDifference(int direction)
{
    const QList<int> rows = differenceRows();
    if (rows.isEmpty()) {
        return;
    }
    const int current = leftView_->currentIndex().row();
    int target = direction > 0 ? rows.first() : rows.last();
    if (current >= 0) {
        if (direction > 0) {
            for (int row : rows) {
                if (row > current) {
                    target = row;
                    break;
                }
            }
        } else {
            for (auto it = rows.crbegin(); it != rows.crend(); ++it) {
                if (*it < current) {
                    target = *it;
                    break;
                }
            }
        }
    }
    const QModelIndex index = model_->index(target, 0);
    leftView_->setCurrentIndex(index);
    leftView_->selectRow(target);
    leftView_->scrollTo(index, QAbstractItemView::PositionAtCenter);
    rightView_->scrollTo(index, QAbstractItemView::PositionAtCenter);
}

void PairedResultView::updateNavigationLabel()
{
    const QList<int> rows = differenceRows();
    previousButton_->setEnabled(!rows.isEmpty());
    nextButton_->setEnabled(!rows.isEmpty());
    if (rows.isEmpty()) {
        navigationLabel_->setText(resultAvailable_
                                      ? text("没有差异")
                                      : text("尚未开始比较"));
        return;
    }
    const int current = leftView_->currentIndex().row();
    const int position = rows.indexOf(current);
    navigationLabel_->setText(position >= 0
        ? text("差异 %1 / %2").arg(position + 1).arg(rows.size())
        : text("共 %1 处差异").arg(rows.size()));
}
