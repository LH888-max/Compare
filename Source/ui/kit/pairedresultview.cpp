#include "pairedresultview.h"
#include "pairedresultview_overview.h"
#include "apptheme.h"
#include "emptystateoverlay.h"
#include "responsivecommandbar.h"
#include "smoothscroll.h"
#include "toastwidget.h"
#include "workflowux.h"
#include "i18n.h"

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
#include <QResizeEvent>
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
            const bool dark = apptheme::isDarkPalette(adjusted.palette);
            if (selected) {
                const QBrush additionalBrush = view ? view->palette().highlight()
                                                    : adjusted.palette.highlight();
                painter->fillRect(option.rect,
                                  current ? QBrush(apptheme::accentSoftColor(dark))
                                          : additionalBrush);
                if (current && option.rect.left() <= 1) {
                    QColor edge = apptheme::accentColor(dark);
                    edge.setAlpha(dark ? 160 : 120);
                    painter->setPen(edge);
                    painter->drawLine(option.rect.topLeft(), option.rect.topRight());
                    painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
                }
                painter->save();
                painter->setClipRect(option.rect);
                QColor hatchPen = apptheme::tokens(dark).borderStrong;
                hatchPen.setAlpha(dark ? 84 : 68);
                painter->setPen(hatchPen);
                for (int x = option.rect.left() - option.rect.height();
                     x < option.rect.right(); x += 10) {
                    painter->drawLine(x, option.rect.bottom(),
                                      x + option.rect.height(), option.rect.top());
                }
                painter->restore();
            } else {
                painter->fillRect(option.rect, apptheme::missingHatchBrush(dark));
            }
            return;
        }
        if (selected || background.style() != Qt::NoBrush) {
            const bool dark = apptheme::isDarkPalette(adjusted.palette);
            const bool hasRowBg = background.style() != Qt::NoBrush
                && background.color().isValid()
                && background.color().alpha() > 0;
            const QBrush additionalBrush = view ? view->palette().highlight()
                                                : adjusted.palette.highlight();
            const QColor additionalText = view ? view->palette().color(QPalette::HighlightedText)
                                               : adjusted.palette.color(QPalette::HighlightedText);
            const QColor accent = apptheme::accentColor(dark);
            const auto blendTint = [](const QColor& base, const QColor& overlay, qreal ratio) {
                const qreal t = std::clamp(ratio, 0.0, 1.0);
                return QColor(
                    qRound((base.redF() * (1.0 - t) + overlay.redF() * t) * 255.0),
                    qRound((base.greenF() * (1.0 - t) + overlay.greenF() * t) * 255.0),
                    qRound((base.blueF() * (1.0 - t) + overlay.blueF() * t) * 255.0));
            };
            QBrush fill;
            if (current) {
                fill = hasRowBg
                    ? QBrush(blendTint(background.color(), accent, dark ? 0.22 : 0.14))
                    : QBrush(apptheme::accentSoftColor(dark));
            } else if (selected) {
                fill = hasRowBg
                    ? QBrush(blendTint(background.color(), accent, dark ? 0.16 : 0.10))
                    : additionalBrush;
            } else {
                fill = background;
            }
            const bool fillIsDark = apptheme::isDarkColor(fill.color(), 0.45);
            const apptheme::Tokens tk = apptheme::tokens(dark);
            const QColor contrastInk = apptheme::tokens(fillIsDark).textPrimary;
            const QColor textColor = current
                ? tk.textPrimary
                : selected
                    ? (hasRowBg ? contrastInk : additionalText)
                    : contrastInk;
            adjusted.palette.setColor(QPalette::Text, textColor);
            adjusted.palette.setColor(QPalette::HighlightedText, textColor);
            painter->fillRect(option.rect, fill);
            if (current) {
                QColor focusEdge = accent;
                focusEdge.setAlpha(dark ? 160 : 120);
                painter->setPen(focusEdge);
                painter->drawLine(option.rect.topLeft(), option.rect.topRight());
                painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
            }
            adjusted.backgroundBrush = Qt::NoBrush;
            adjusted.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
            adjusted.features &= ~QStyleOptionViewItem::Alternate;
        }
        const int badgeKind = index.data(PairedResultView::BadgeRole).toInt();
        if (badgeKind > PairedResultView::NoBadge && !adjusted.text.isEmpty()) {
            const bool dark = apptheme::isDarkPalette(adjusted.palette);
            const apptheme::Tokens tk = apptheme::tokens(dark);
            QColor pillBg;
            QColor pillBorder;
            QColor pillText;
            QString prefix = QString::fromUtf8("● ");
            const auto tintPill = [&](const QColor& base, qreal bgAlpha, qreal borderAlpha) {
                QColor b = base; b.setAlphaF(bgAlpha);
                QColor br = base; br.setAlphaF(borderAlpha);
                pillBg = apptheme::blendOver(b, tk.surface);
                pillBorder = apptheme::blendOver(br, tk.surface);
            };
            switch (badgeKind) {
            case PairedResultView::EqualBadge:
                pillBg = tk.sunken;
                pillBorder = apptheme::blendOver(tk.borderStrong, tk.surface);
                pillText = tk.textSecondary;
                prefix = QStringLiteral("= ");
                break;
            case PairedResultView::LeftBadge:
                tintPill(tk.warning, dark ? 0.24 : 0.16, dark ? 0.56 : 0.44);
                pillText = dark ? tk.warning.lighter(122) : tk.warning.darker(160);
                break;
            case PairedResultView::RightBadge:
                tintPill(tk.accent, dark ? 0.24 : 0.14, dark ? 0.55 : 0.42);
                pillText = dark ? tk.accentText : tk.accentFill;
                break;
            case PairedResultView::WarnBadge:
                tintPill(tk.warning, dark ? 0.24 : 0.16, dark ? 0.58 : 0.46);
                pillText = dark ? tk.warning.lighter(122) : tk.warning.darker(160);
                break;
            case PairedResultView::DiffBadge:
            default:
                tintPill(tk.danger, dark ? 0.24 : 0.14, dark ? 0.55 : 0.42);
                pillText = tk.dangerText;
                break;
            }
            const QRect pillRect = option.rect.adjusted(6, 3, -6, -3);
            if (pillRect.width() > 16 && pillRect.height() >= 12) {
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing, true);
                const qreal radius = pillRect.height() / 2.0;
                // Clean translucent card backing so badge stays crisp even over tinted diff rows
                QColor backing = dark ? tk.canvas : tk.surface;
                backing.setAlpha(dark ? 175 : 210);
                painter->setPen(QPen(pillBorder, 0.75));
                painter->setBrush(backing);
                painter->drawRoundedRect(QRectF(pillRect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
                QColor subtleTint = pillBg;
                subtleTint.setAlpha(dark ? 90 : 75);
                painter->setPen(Qt::NoPen);
                painter->setBrush(subtleTint);
                painter->drawRoundedRect(QRectF(pillRect).adjusted(1.0, 1.0, -1.0, -1.0), radius - 0.5, radius - 0.5);

                QFont badgeFont = adjusted.font;
                if (badgeFont.pointSize() > 8) {
                    badgeFont.setPointSize(badgeFont.pointSize() - 1);
                }
                badgeFont.setWeight(QFont::DemiBold);
                painter->setFont(badgeFont);
                const QString label = painter->fontMetrics().elidedText(
                    prefix + adjusted.text, Qt::ElideRight, pillRect.width() - 8);
                painter->setPen(pillText);
                painter->drawText(pillRect.adjusted(4, 0, -4, 0), Qt::AlignCenter, label);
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
        const bool dark = apptheme::isDarkPalette(adjusted.palette);
        painter->save();
        painter->setClipRect(option.rect);
        QColor selHatchPen = apptheme::tokens(dark).borderStrong;
        selHatchPen.setAlpha(dark ? 84 : 68);
        painter->setPen(selHatchPen);
        for (int x = option.rect.left() - option.rect.height();
             x < option.rect.right(); x += 10) {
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
        workflowux::showPlainToolTip(event->globalPos(), tooltip, view, option.rect);
        return true;
    }
};

class EmptyTable : public QTableView {
public:
    explicit EmptyTable(QWidget* parent)
        : QTableView(parent),
          emptyStateText_(i18n::tr("尚未开始比较")),
          overlay_(new EmptyStateOverlay(viewport()))
    {
        setProperty("emptyStateText", emptyStateText_);
        setAccessibleDescription(emptyStateText_);
        overlay_->setIcon(apptheme::IconId::FolderCompare);
        overlay_->setTitle(emptyStateText_);
        overlay_->setDescription(i18n::tr("选择或拖入左右路径即可自动开始比较"));
        overlay_->attachTo(viewport());
        syncOverlay();
    }

    void setEmptyText(const QString& emptyStateText)
    {
        emptyStateText_ = emptyStateText;
        setProperty("emptyStateText", emptyStateText_);
        setAccessibleDescription(emptyStateText_);
        if (overlay_) {
            overlay_->setTitle(emptyStateText_);
        }
        syncOverlay();
        viewport()->update();
    }

    void setOverlayEnabled(bool enabled)
    {
        overlayEnabled_ = enabled;
        syncOverlay();
    }

    void setModel(QAbstractItemModel* model) override
    {
        if (QAbstractItemModel* prev = this->model()) {
            disconnect(prev, nullptr, this, nullptr);
        }
        QTableView::setModel(model);
        if (model) {
            connect(model, &QAbstractItemModel::modelReset, this, [this]() { syncOverlay(); });
            connect(model, &QAbstractItemModel::rowsInserted, this, [this]() { syncOverlay(); });
            connect(model, &QAbstractItemModel::rowsRemoved, this, [this]() { syncOverlay(); });
            connect(model, &QAbstractItemModel::layoutChanged, this, [this]() { syncOverlay(); });
        }
        syncOverlay();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QTableView::resizeEvent(event);
        syncOverlay();
    }

private:
    void syncOverlay()
    {
        if (!overlay_) return;
        const bool isEmpty = overlayEnabled_ && (!model() || model()->rowCount() == 0) && !emptyStateText_.isEmpty();
        const QRect vp = viewport() ? viewport()->rect() : QRect();
        overlay_->setVisible(isEmpty && vp.width() > 140 && vp.height() > 120);
        if (overlay_->isVisible()) {
            overlay_->raise();
        }
    }

    QString emptyStateText_;
    EmptyStateOverlay* overlay_ = nullptr;
    bool overlayEnabled_ = true;
};

void configureTable(QTableView* table)
{
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setSortingEnabled(true);
    table->setWordWrap(false);
    table->setTextElideMode(Qt::ElideMiddle);
    table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table->verticalHeader()->setDefaultSectionSize(26);
    table->horizontalHeader()->setMinimumSectionSize(44);
    table->horizontalHeader()->setStretchLastSection(false);
    table->setItemDelegate(new ResultItemDelegate(table));
}

using pairedresultview_detail::RowDifferenceOverview;

} // namespace

PairedResultView::PairedResultView(QWidget* parent)
    : QWidget(parent),
      navRow_(new QWidget(this)),
      titleRow_(new QWidget(this)),
      leftTitle_(new QLabel(i18n::tr("左侧 A"), this)),
      rightTitle_(new QLabel(i18n::tr("右侧 B"), this)),
      navigationLabel_(new QLabel(i18n::tr("尚未开始比较"), this)),
      previousButton_(new QPushButton(i18n::tr("上一处"), this)),
      nextButton_(new QPushButton(i18n::tr("下一处"), this)),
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
    QWidget* shortcutScope = parent ? parent : this;
    setProperty("pairedShortcutScope", QVariant::fromValue<QObject*>(shortcutScope));
    auto* prevSc = new QShortcut(QKeySequence(Qt::Key_F7), shortcutScope);
    prevSc->setObjectName(QStringLiteral("pairedPrevDiffShortcut"));
    prevSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(prevSc, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    connect(prevSc, &QShortcut::activated, this, [this]() {
        if (previousButton_ && previousButton_->isEnabled()) previousButton_->click();
    });
    auto* nextSc = new QShortcut(QKeySequence(Qt::Key_F8), shortcutScope);
    nextSc->setObjectName(QStringLiteral("pairedNextDiffShortcut"));
    nextSc->setContext(Qt::WidgetWithChildrenShortcut);
    workflowux::bindCustomShortcut(nextSc, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    connect(nextSc, &QShortcut::activated, this, [this]() {
        if (nextButton_ && nextButton_->isEnabled()) nextButton_->click();
    });
    previousButton_->setToolTip(i18n::tr("上一处差异 (F7)"));
    nextButton_->setToolTip(i18n::tr("下一处差异 (F8)"));
    previousButton_->setAccessibleName(i18n::tr("上一处差异"));
    nextButton_->setAccessibleName(i18n::tr("下一处差异"));
    navigationLabel_->setAccessibleName(i18n::tr("差异位置"));
    leftView_->setAccessibleName(i18n::tr("左侧比较结果"));
    rightView_->setAccessibleName(i18n::tr("右侧比较结果"));
    previousButton_->setAutoDefault(false);
    nextButton_->setAutoDefault(false);
    leftTitle_->setProperty("paneHeader", true);
    rightTitle_->setProperty("paneHeader", true);

    configureTable(leftView_);
    configureTable(rightView_);
    leftView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    smoothscroll::install(leftView_);
    smoothscroll::install(rightView_);
    smoothscroll::linkPair(leftView_->verticalScrollBar(), rightView_->verticalScrollBar());
    leftView_->setProperty("pairedSide", 1);
    rightView_->setProperty("pairedSide", 2);

    QHBoxLayout* titles = new QHBoxLayout(titleRow_);
    titles->setContentsMargins(21, 0, 0, 0);
    titles->addWidget(leftTitle_, 1);
    titles->addWidget(rightTitle_, 1);
    // v9.4.0 BC5 restraint: path bar directly above already labels A/B sides; keep titleRow_ hidden.
    titleRow_->setVisible(false);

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
    navigation->addWidget(previousButton_);
    navigation->addWidget(nextButton_);
    navigation->addWidget(navigationLabel_);
    navigation->addStretch(1);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(navRow_);
    layout->addWidget(titleRow_);
    QHBoxLayout* content = new QHBoxLayout;
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(0);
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
            ToastWidget::showToast(this, i18n::tr("已复制当前行到剪贴板"));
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
                QAction* copyCell = menu.addAction(i18n::tr("复制单元格"));
                copyCell->setEnabled(!cellText.isEmpty());
                connect(copyCell, &QAction::triggered, this, [this, cellText]() {
                    if (QClipboard* cb = QApplication::clipboard()) {
                        cb->setText(cellText);
                        ToastWidget::showToast(this, i18n::tr("已复制单元格到剪贴板"));
                    }
                });
                QAction* copyRow = menu.addAction(i18n::tr("复制整行 (Ctrl+C)"));
                connect(copyRow, &QAction::triggered, this, [view, copyRowText]() {
                    copyRowText(view);
                });
                menu.addSeparator();
            }
            QAction* prevAct = menu.addAction(i18n::tr("上一处差异 (F7)"));
            prevAct->setEnabled(previousButton_->isEnabled());
            connect(prevAct, &QAction::triggered, this, &PairedResultView::selectPreviousDifference);
            QAction* nextAct = menu.addAction(i18n::tr("下一处差异 (F8)"));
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
    leftView_->setAccessibleName(leftTitle + i18n::tr("结果"));
    rightView_->setAccessibleName(rightTitle + i18n::tr("结果"));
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

void PairedResultView::setEmptyText(const QString& emptyStateText)
{
    resultAvailable_ = true;
    static_cast<EmptyTable*>(leftView_)->setEmptyText(emptyStateText);
    static_cast<EmptyTable*>(rightView_)->setEmptyText(emptyStateText);
}

void PairedResultView::setEmptyOverlayEnabled(bool enabled)
{
    static_cast<EmptyTable*>(leftView_)->setOverlayEnabled(enabled);
    static_cast<EmptyTable*>(rightView_)->setOverlayEnabled(enabled);
}
void PairedResultView::setResultAvailable(bool available)
{
    resultAvailable_ = available;
    updateNavigationLabel();
}

void PairedResultView::setTotalDifferenceCount(int total)
{
    totalDifferenceCount_ = total;
    updateNavigationLabel();
}

void PairedResultView::refreshNavigation()
{
    rebuildDifferenceRows();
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
    const int prevVal = leftView_->verticalScrollBar()->value();
    leftView_->scrollTo(index, QAbstractItemView::PositionAtCenter);
    const int targetVal = leftView_->verticalScrollBar()->value();
    if (prevVal != targetVal && apptheme::smoothScrolling()) {
        leftView_->verticalScrollBar()->setValue(prevVal);
        smoothscroll::animateTo(leftView_->verticalScrollBar(), targetVal);
    } else {
        rightView_->scrollTo(index, QAbstractItemView::PositionAtCenter);
    }
    updateNavigationLabel();
    return true;
}

void PairedResultView::setMenuHook(MenuHook hook) { menuHook_ = std::move(hook); }
void PairedResultView::setBeforeNavigateHook(std::function<bool()> hook)
{
    beforeNavigateHook_ = std::move(hook);
    updateNavigationLabel();
}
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

void PairedResultView::setSplitRatio(int leftWeight, int rightWeight)
{
    if (!splitter_ || leftWeight <= 0 || rightWeight <= 0) return;
    const int rightIdx = centerWidget_ ? 2 : 1;
    splitter_->setStretchFactor(0, leftWeight);
    splitter_->setStretchFactor(rightIdx, rightWeight);
    if (centerWidget_) {
        splitter_->setSizes({leftWeight * 100, centerWidget_->width(), rightWeight * 100});
    } else {
        splitter_->setSizes({leftWeight * 100, rightWeight * 100});
    }
}

void PairedResultView::persistLayout(const QString& keyPrefix)
{
    if (keyPrefix.isEmpty()) return;
    workflowux::persistSplitter(splitter_, keyPrefix + QStringLiteral("_split"));
    if (leftView_ && leftView_->horizontalHeader()) {
        workflowux::persistHeaderWidths(leftView_->horizontalHeader(),
                                        keyPrefix + QStringLiteral("_left_hdr"));
    }
    if (rightView_ && rightView_->horizontalHeader()) {
        workflowux::persistHeaderWidths(rightView_->horizontalHeader(),
                                        keyPrefix + QStringLiteral("_right_hdr"));
    }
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
    bar->addButton(previousButton_, ResponsiveCommandBar::Essential, i18n::tr("上一处"));
    bar->addButton(nextButton_, ResponsiveCommandBar::Essential, i18n::tr("下一处"));
    bar->addAuxiliaryWidget(navigationLabel_, ResponsiveCommandBar::Secondary);
    workflowux::setShellAction(previousButton_, workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextButton_, workflowux::ShellNextDifference);
}

void PairedResultView::setShortcutsEnabled(bool enabled)
{
    QObject* scope = property("pairedShortcutScope").value<QObject*>();
    if (!scope) scope = parentWidget() ? static_cast<QObject*>(parentWidget()) : static_cast<QObject*>(this);
    if (auto* prevSc = scope->findChild<QShortcut*>(QStringLiteral("pairedPrevDiffShortcut"),
                                                    Qt::FindDirectChildrenOnly)) {
        prevSc->setEnabled(enabled);
    }
    if (auto* nextSc = scope->findChild<QShortcut*>(QStringLiteral("pairedNextDiffShortcut"),
                                                    Qt::FindDirectChildrenOnly)) {
        nextSc->setEnabled(enabled);
    }
}

QTableView* PairedResultView::leftView() const { return leftView_; }
QTableView* PairedResultView::rightView() const { return rightView_; }
void PairedResultView::selectPreviousDifference() { selectDifference(-1); }
void PairedResultView::selectNextDifference() { selectDifference(1); }

void PairedResultView::rebuildDifferenceRows()
{
    differenceRows_.clear();
    if (!model_) {
        return;
    }
    const int rowCount = model_->rowCount();
    for (int row = 0; row < rowCount; ++row) {
        if (model_->index(row, 0).data(differenceRole_).toBool()) {
            differenceRows_.append(row);
        }
    }
}

const QList<int>& PairedResultView::differenceRows() const
{
    return differenceRows_;
}

void PairedResultView::selectDifference(int direction)
{
    if (beforeNavigateHook_ && beforeNavigateHook_()) {
        rebuildDifferenceRows();
        static_cast<RowDifferenceOverview*>(overview_)->rebuildCache();
        updateNavigationLabel();
    }
    const QList<int>& rows = differenceRows();
    if (rows.isEmpty()) {
        return;
    }
    const int current = leftView_->currentIndex().row();
    int target = direction > 0 ? rows.first() : rows.last();
    if (current >= 0) {
        if (direction > 0) {
            const auto it = std::upper_bound(rows.cbegin(), rows.cend(), current);
            if (it != rows.cend()) {
                target = *it;
            }
        } else {
            const auto it = std::lower_bound(rows.cbegin(), rows.cend(), current);
            if (it != rows.cbegin()) {
                target = *(it - 1);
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
    const QList<int>& rows = differenceRows();
    const bool hasHiddenDiffs = rows.isEmpty() && beforeNavigateHook_ && totalDifferenceCount_ > 0;
    previousButton_->setEnabled(!rows.isEmpty() || hasHiddenDiffs);
    nextButton_->setEnabled(!rows.isEmpty() || hasHiddenDiffs);
    if (rows.isEmpty()) {
        if (hasHiddenDiffs) {
            navigationLabel_->setText(i18n::tr("共 %1 处差异%2")
                                          .arg(totalDifferenceCount_)
                                          .arg(QString()));
            return;
        }
        navigationLabel_->setText(resultAvailable_
                                      ? i18n::tr("没有差异")
                                      : i18n::tr("尚未开始比较"));
        return;
    }
    const int current = leftView_->currentIndex().row();
    const auto it = std::lower_bound(rows.cbegin(), rows.cend(), current);
    const int position = (it != rows.cend() && *it == current)
        ? static_cast<int>(it - rows.cbegin())
        : -1;
    const QString totalSuffix = (totalDifferenceCount_ > rows.size())
        ? i18n::tr("（共 %1）").arg(totalDifferenceCount_)
        : QString();
    navigationLabel_->setText(position >= 0
        ? i18n::tr("差异 %1 / %2%3").arg(position + 1).arg(rows.size()).arg(totalSuffix)
        : i18n::tr("共 %1 处差异%2").arg(rows.size()).arg(totalSuffix));
}
