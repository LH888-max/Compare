#include "cmdpalette.h"
#include "i18n.h"

#include <QApplication>
#include <QEasingCurve>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPropertyAnimation>
#include <QScreen>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace {

constexpr int kTitleRole = Qt::UserRole + 10;
constexpr int kCategoryRole = Qt::UserRole + 11;
constexpr int kShortcutRole = Qt::UserRole + 12;
constexpr int kIconNameRole = Qt::UserRole + 13;


bool isSubsequence(const QString& needle, const QString& haystack)
{
    int ni = 0;
    for (int hi = 0; hi < haystack.size() && ni < needle.size(); ++hi) {
        if (haystack.at(hi) == needle.at(ni)) ++ni;
    }
    return ni == needle.size();
}

bool matchesQuery(const CmdItem& item, const QString& needle)
{
    if (needle.isEmpty()) return true;
    const QString haystack = (item.title + QLatin1Char(' ')
                              + item.category + QLatin1Char(' ')
                              + item.keywords + QLatin1Char(' ')
                              + item.shortcut).toLower();
    const QStringList terms = needle.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& term : terms) {
        if (!haystack.contains(term) && !(term.size() >= 2 && isSubsequence(term, haystack))) {
            return false;
        }
    }
    return true;
}

class SpotlightItemDelegate final : public QStyledItemDelegate {
public:
    explicit SpotlightItemDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        return QSize(0, 38);
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        if (!painter || !index.isValid()) {
            return;
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const bool dark = apptheme::isDark();
        const apptheme::Tokens tk = apptheme::tokens(dark);
        const bool selected = (option.state & QStyle::State_Selected) != 0;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;

        const QRectF rowRect = QRectF(option.rect).adjusted(4.0, 2.0, -4.0, -2.0);
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(tk.accentFill);
            painter->drawRoundedRect(rowRect, 8.0, 8.0);
        } else if (hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(tk.segmentedTrack);
            painter->drawRoundedRect(rowRect, 8.0, 8.0);
        }

        const QString iconName = index.data(kIconNameRole).toString();
        const QString title = index.data(kTitleRole).toString();
        const QString category = index.data(kCategoryRole).toString();
        const QString shortcut = index.data(kShortcutRole).toString();

        // Left icon
        const int iconSize = 16;
        const qreal iconX = rowRect.left() + 12.0;
        const qreal iconY = rowRect.center().y() - iconSize / 2.0;
        const QColor iconColor = selected ? QColor(Qt::white) : tk.textSecondary;
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        const QPixmap pm = apptheme::renderIcon(iconName, QSize(iconSize, iconSize), iconColor, dpr);
        painter->drawPixmap(QRectF(iconX, iconY, iconSize, iconSize), pm, QRectF(pm.rect()));

        qreal rightEdge = rowRect.right() - 12.0;

        // Right-aligned monospace shortcut keycap badge (reserve consistent slot so category pills align vertically)
        constexpr qreal kMinShortcutSlot = 92.0;
        const qreal baseRight = rightEdge;
        if (!shortcut.isEmpty()) {
            QFont keyFont = apptheme::monoFont(8);
            keyFont.setWeight(QFont::DemiBold);
            const QFontMetrics kfm(keyFont);
            const int kw = kfm.horizontalAdvance(shortcut) + 12;
            const int kh = 20;
            const QRectF keyRect(rightEdge - kw, rowRect.center().y() - kh / 2.0, kw, kh);
            painter->setPen(QPen(selected ? QColor(255, 255, 255, 72) : tk.border, 1.0));
            painter->setBrush(selected ? QColor(255, 255, 255, 42) : tk.sunken);
            painter->drawRoundedRect(keyRect, 5.0, 5.0);
            painter->setFont(keyFont);
            painter->setPen(selected ? QColor(Qt::white) : tk.textSecondary);
            painter->drawText(keyRect, Qt::AlignCenter, shortcut);
            rightEdge = qMin(keyRect.left() - 8.0, baseRight - kMinShortcutSlot);
        } else {
            rightEdge = baseRight - kMinShortcutSlot;
        }

        // Category pill next to right edge
        if (!category.isEmpty()) {
            QFont catFont = option.font;
            catFont.setPointSizeF(qMax(7.5, option.font.pointSizeF() - 1.0));
            const QFontMetrics cfm(catFont);
            const int cw = cfm.horizontalAdvance(category) + 12;
            const int ch = 19;
            if (rightEdge - cw > iconX + iconSize + 100.0) {
                const QRectF catRect(rightEdge - cw, rowRect.center().y() - ch / 2.0, cw, ch);
                painter->setPen(Qt::NoPen);
                painter->setBrush(selected ? QColor(255, 255, 255, 36) : tk.segmentedTrack);
                painter->drawRoundedRect(catRect, 5.0, 5.0);
                painter->setFont(catFont);
                painter->setPen(selected ? QColor(255, 255, 255, 235) : tk.textSecondary);
                painter->drawText(catRect, Qt::AlignCenter, category);
                rightEdge = catRect.left() - 10.0;
            }
        }

        // Title text
        QFont titleFont = option.font;
        titleFont.setWeight(selected ? QFont::DemiBold : QFont::Medium);
        painter->setFont(titleFont);
        painter->setPen(selected ? QColor(Qt::white) : tk.textPrimary);
        const QRectF titleRect(iconX + iconSize + 10.0, rowRect.top(),
                               qMax(0.0, rightEdge - (iconX + iconSize + 10.0)), rowRect.height());
        const QString elided = painter->fontMetrics().elidedText(
            title, Qt::ElideRight, qRound(titleRect.width()));
        painter->drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, elided);

        painter->restore();
    }
};

} // namespace

CmdPalette::CmdPalette(QWidget* parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
      searchEdit_(new QLineEdit(this)),
      listWidget_(new QListWidget(this))
{
    setObjectName(QStringLiteral("cmdPaletteDialog"));
    setProperty("bfcThemeAware", true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(false);
    setMinimumWidth(596);
    setMaximumWidth(680);

    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 12, 18, 22);

    auto* card = new QFrame(this);
    card->setObjectName(QStringLiteral("cmdPaletteCard"));
    shadowEffect_ = new QGraphicsDropShadowEffect(card);
    shadowEffect_->setBlurRadius(28);
    shadowEffect_->setOffset(0, 8);
    shadowEffect_->setColor(tk.shadow);
    card->setGraphicsEffect(shadowEffect_);

    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 8);
    cardLayout->setSpacing(0);

    // Top borderless Spotlight search header
    auto* searchWrap = new QWidget(card);
    auto* searchRow = new QHBoxLayout(searchWrap);
    searchRow->setContentsMargins(16, 10, 14, 10);
    searchRow->setSpacing(10);

    searchIconLabel_ = new QLabel(searchWrap);
    searchIconLabel_->setPixmap(apptheme::renderIcon(
        QStringLiteral("search"), QSize(18, 18), tk.textSecondary, devicePixelRatioF()));
    searchEdit_->setObjectName(QStringLiteral("cmdPaletteSearch"));
    searchEdit_->setPlaceholderText(i18n::tr("搜索命令、工作流或最近会话…"));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->installEventFilter(this);

    auto* escBadge = new QLabel(QStringLiteral("Esc"), searchWrap);
    escBadge->setProperty("role", QStringLiteral("keyCap"));
    escBadge->setFont(apptheme::monoFont(8));

    searchRow->addWidget(searchIconLabel_);
    searchRow->addWidget(searchEdit_, 1);
    searchRow->addWidget(escBadge);
    cardLayout->addWidget(searchWrap);

    auto* divider = new QFrame(card);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Plain);
    cardLayout->addWidget(divider);

    listWidget_->setObjectName(QStringLiteral("cmdPaletteList"));
    listWidget_->setFrameShape(QFrame::NoFrame);
    listWidget_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    listWidget_->setMinimumHeight(252);
    listWidget_->setMaximumHeight(352);
    listWidget_->setSelectionMode(QAbstractItemView::SingleSelection);
    listWidget_->setMouseTracking(true);
    listWidget_->setItemDelegate(new SpotlightItemDelegate(listWidget_));
    cardLayout->addWidget(listWidget_, 1);

    auto* bottomDivider = new QFrame(card);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Plain);
    cardLayout->addWidget(bottomDivider);

    auto* hintRow = new QHBoxLayout;
    hintRow->setContentsMargins(16, 6, 16, 0);
    auto* hint = new QLabel(i18n::tr("↑↓ 选择   ·   Enter 执行   ·   支持拼音首字母（wb / wjj / sz）"), card);
    hint->setProperty("role", QStringLiteral("mutedHint"));
    hint->setWordWrap(true);
    hintRow->addWidget(hint);
    cardLayout->addLayout(hintRow);

    outer->addWidget(card);

    showAnim_ = new QPropertyAnimation(this, "windowOpacity", this);
    showAnim_->setDuration(120);
    showAnim_->setEasingCurve(QEasingCurve::OutCubic);

    connect(searchEdit_, &QLineEdit::textChanged, this, &CmdPalette::rebuildList);
    connect(listWidget_, &QListWidget::itemActivated, this, [this](QListWidgetItem*) {
        runCurrent();
    });
}

void CmdPalette::setItems(const QVector<CmdItem>& items)
{
    items_ = items;
    rebuildList(searchEdit_->text());
}

void CmdPalette::applyTheme()
{
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    if (shadowEffect_) {
        shadowEffect_->setColor(tk.shadow);
    }
    if (searchIconLabel_) {
        searchIconLabel_->setPixmap(apptheme::renderIcon(
            QStringLiteral("search"), QSize(18, 18), tk.textSecondary, devicePixelRatioF()));
    }
    if (listWidget_ && listWidget_->viewport()) {
        listWidget_->viewport()->update();
    }
    update();
}

void CmdPalette::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) {
        applyTheme();
    }
}

void CmdPalette::openCentered(QWidget* anchor)
{
    applyTheme();
    searchEdit_->clear();
    rebuildList(QString());
    adjustSize();
    if (anchor) {
        const QPoint topLeft = anchor->mapToGlobal(QPoint(0, 0));
        int x = topLeft.x() + (anchor->width() - width()) / 2;
        int y = topLeft.y() + qMin(96, qMax(46, anchor->height() / 7));
        QScreen* scr = anchor->screen();
        if (!scr) scr = QGuiApplication::screenAt(anchor->mapToGlobal(anchor->rect().center()));
        if (!scr) scr = QGuiApplication::primaryScreen();
        if (scr) {
            const QRect avail = scr->availableGeometry();
            x = qBound(avail.left(), x, qMax(avail.left(), avail.right() - width() + 1));
            y = qBound(avail.top(), y, qMax(avail.top(), avail.bottom() - height() + 1));
        }
        move(x, y);
    }
    const bool allowAnim = QGuiApplication::platformName() != QLatin1String("offscreen");
    if (allowAnim && showAnim_) {
        showAnim_->stop();
        setWindowOpacity(0.0);
        show();
        raise();
        activateWindow();
        showAnim_->setStartValue(0.0);
        showAnim_->setEndValue(1.0);
        showAnim_->start();
    } else {
        setWindowOpacity(1.0);
        show();
        raise();
        activateWindow();
    }
    searchEdit_->setFocus(Qt::PopupFocusReason);
}

bool CmdPalette::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == searchEdit_ && event->type() == QEvent::KeyPress) {
        QKeyEvent* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            reject();
            return true;
        }
        if (ke->key() == Qt::Key_Down) {
            if (listWidget_->count() > 0) {
                const int next = qMin(listWidget_->count() - 1, listWidget_->currentRow() + 1);
                listWidget_->setCurrentRow(next);
            }
            return true;
        }
        if (ke->key() == Qt::Key_Up) {
            if (listWidget_->count() > 0) {
                const int prev = qMax(0, listWidget_->currentRow() - 1);
                listWidget_->setCurrentRow(prev);
            }
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            runCurrent();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void CmdPalette::rebuildList(const QString& query)
{
    listWidget_->clear();
    visibleIndices_.clear();
    const QString needle = query.trimmed().toLower();
    for (int i = 0; i < items_.size(); ++i) {
        const CmdItem& item = items_.at(i);
        if (!matchesQuery(item, needle)) continue;
        visibleIndices_.append(i);
        auto* row = new QListWidgetItem(listWidget_);
        row->setData(Qt::UserRole, item.id);
        row->setData(kTitleRole, item.title);
        row->setData(kCategoryRole, item.category);
        row->setData(kShortcutRole, item.shortcut);
        row->setData(kIconNameRole, apptheme::iconName(item.icon));
        row->setSizeHint(QSize(0, 38));
        listWidget_->addItem(row);
    }
    if (listWidget_->count() > 0) {
        listWidget_->setCurrentRow(0);
    } else {
        auto* emptyRow = new QListWidgetItem(listWidget_);
        emptyRow->setFlags(Qt::NoItemFlags);
        emptyRow->setData(kTitleRole, i18n::tr("没有匹配的命令、工作流或最近会话"));
        emptyRow->setData(kCategoryRole, i18n::tr("0 命中"));
        emptyRow->setData(kShortcutRole, QString());
        emptyRow->setData(kIconNameRole, QStringLiteral("search"));
        emptyRow->setSizeHint(QSize(0, 38));
        listWidget_->addItem(emptyRow);
    }
}

void CmdPalette::runCurrent()
{
    const int row = listWidget_->currentRow();
    if (row < 0 || row >= visibleIndices_.size()) {
        reject();
        return;
    }
    const std::function<void()> fn = items_.at(visibleIndices_.at(row)).run;
    accept();
    if (fn) fn();
}
