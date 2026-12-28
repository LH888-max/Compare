#include "textcomparewidgets.h"

#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "textpreviewedit.h"
#include "textsessioncodec.h"
#include "textvisualhighlighter.h"
#include "workflowux.h"

#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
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

TextTitle::TextTitle(QWidget* parent)
    : QWidget(parent),
      iconLabel_(new QLabel(this)),
      titleLabel_(new QLabel(this)),
      minimizeButton_(new QToolButton(this)),
      maximizeButton_(new QToolButton(this)),
      closeButton_(new QToolButton(this)),
      dragging_(false)
{
    setObjectName(QStringLiteral("textCustomTitleBar"));
    setFixedHeight(30);
    setAutoFillBackground(true);
    iconLabel_->setObjectName(QStringLiteral("textCustomTitleIcon"));
    titleLabel_->setObjectName(QStringLiteral("textCustomTitle"));
    minimizeButton_->setObjectName(QStringLiteral("textTitleMinimize"));
    maximizeButton_->setObjectName(QStringLiteral("textTitleMaximize"));
    closeButton_->setObjectName(QStringLiteral("textTitleClose"));
    iconLabel_->setFixedSize(24, 24);
    iconLabel_->setAlignment(Qt::AlignCenter);
    titleLabel_->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    titleLabel_->setTextInteractionFlags(Qt::NoTextInteraction);
    for (QToolButton* button : {minimizeButton_, maximizeButton_, closeButton_}) {
        button->setProperty("titleButton", true);
        button->setFixedSize(46, 30);
        button->setFocusPolicy(Qt::TabFocus);
    }
    minimizeButton_->setText(QString::fromUtf8("─"));
    maximizeButton_->setText(QString::fromUtf8("□"));
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton_->setIconSize(QSize(12, 12));
    closeButton_->setAccessibleName(QString::fromUtf8("关闭"));
    minimizeButton_->setToolTip(QString::fromUtf8("最小化"));
    maximizeButton_->setToolTip(QString::fromUtf8("最大化/还原"));
    closeButton_->setToolTip(QString::fromUtf8("关闭"));
    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(iconLabel_);
    layout->addWidget(titleLabel_, 1);
    layout->addWidget(minimizeButton_);
    layout->addWidget(maximizeButton_);
    layout->addWidget(closeButton_);
    connect(minimizeButton_, &QToolButton::clicked, this, [this]() {
        if (window()) window()->showMinimized();
    });
    connect(maximizeButton_, &QToolButton::clicked, this, [this]() {
        if (!window()) return;
        window()->isMaximized() ? window()->showNormal()
                                : window()->showMaximized();
        updateMaximizeButton();
    });
    connect(closeButton_, &QToolButton::clicked, this, [this]() {
        if (window()) window()->close();
    });
}

void TextTitle::setTitle(const QString& title)
{
    titleLabel_->setText(title);
    titleLabel_->setToolTip(title);
}

void TextTitle::setIcon(const QIcon& icon)
{
    iconLabel_->setPixmap(icon.pixmap(16, 16));
}

void TextTitle::updateMaximizeButton()
{
    maximizeButton_->setText(window() && window()->isMaximized()
                                 ? QString::fromUtf8("❐")
                                 : QString::fromUtf8("□"));
}

void TextTitle::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window()) {
        window()->isMaximized() ? window()->showNormal()
                                : window()->showMaximized();
        updateMaximizeButton();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void TextTitle::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && window()) {
        dragging_ = true;
        dragOffset_ = event->globalPosition().toPoint()
            - window()->frameGeometry().topLeft();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TextTitle::mouseMoveEvent(QMouseEvent* event)
{
    if (dragging_ && window() && !window()->isMaximized()) {
        window()->move(event->globalPosition().toPoint() - dragOffset_);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void TextTitle::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && dragging_) {
        dragging_ = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

TextDiffGutter::TextDiffGutter(TextPreviewEdit* left, TextPreviewEdit* right, QWidget* parent)
    : QWidget(parent),
      left_(left),
      right_(right),
      currentRow_(-1),
      hoveredSection_(-1)
{
    setObjectName(QStringLiteral("textCenterGutter"));
    setAccessibleName(QString::fromUtf8("左右文本差异对应沟槽"));
    setToolTip(QString::fromUtf8("拖动空白区可调整左右栏宽度（双击恢复均分）；点击差异连接桥可直接选中对应差异块"));
    setMinimumWidth(18);
    setCursor(Qt::SplitHCursor);
    setMouseTracking(true);
    setProperty("hoveredSection", -1);
    setProperty("visibleBridgeCount", 0);
}

void TextDiffGutter::setSelectHandler(const std::function<void(int)>& handler)
{
    selectHandler_ = handler;
}

void TextDiffGutter::setResetSplitHandler(const std::function<void()>& handler)
{
    resetSplitHandler_ = handler;
}

void TextDiffGutter::setHoveredSection(int index)
{
    const int normalized = (index >= 0 && index < sections_.size()) ? index : -1;
    if (hoveredSection_ == normalized) return;
    hoveredSection_ = normalized;
    setProperty("hoveredSection", hoveredSection_);
    setCursor(hoveredSection_ >= 0 ? Qt::PointingHandCursor : Qt::SplitHCursor);
    update();
}

void TextDiffGutter::setRows(const QVector<textcompare::TextDifference>& differences,
                             const QVector<int>& blocksA,
                             const QVector<int>& blocksB)
{
    blocksA_ = blocksA;
    blocksB_ = blocksB;
    sections_.clear();
    const int count = (std::min)(differences.size(),
                                 (std::min)(blocksA_.size(), blocksB_.size()));
    for (int row = 0; row < count; ++row) {
        if (sections_.isEmpty()
            || blocksA_.value(row, -1) != sections_.last().lastA + 1
            || blocksB_.value(row, -1) != sections_.last().lastB + 1) {
            Section section;
            section.firstA = blocksA_.value(row, -1);
            section.lastA = section.firstA;
            section.firstB = blocksB_.value(row, -1);
            section.lastB = section.firstB;
            section.firstRow = row;
            section.lastRow = row;
            section.minor = differences.at(row).minor;
            section.moved = differences.at(row).moved;
            sections_.append(section);
        } else {
            sections_.last().lastA = blocksA_.value(row, -1);
            sections_.last().lastB = blocksB_.value(row, -1);
            sections_.last().lastRow = row;
            if (!differences.at(row).minor) sections_.last().minor = false;
            if (differences.at(row).moved) sections_.last().moved = true;
        }
    }
    hoveredSection_ = -1;
    setProperty("hoveredSection", -1);
    setProperty("textDifferenceRowCount", count);
    setProperty("textDifferenceSectionCount", sections_.size());
    setProperty("visibleBridgeCount", visibleSectionCount());
    setCursor(Qt::ArrowCursor);
    update();
}

void TextDiffGutter::setCurrentRow(int row)
{
    currentRow_ = row;
    update();
}

void TextDiffGutter::refreshLayout()
{
    setProperty("visibleBridgeCount", visibleSectionCount());
    update();
}

int TextDiffGutter::visibleSectionCount() const
{
    ViewportCtx ctx;
    if (!buildViewportCtx(&ctx) || sections_.isEmpty()) return 0;
    const int minVis = (std::min)(ctx.visFirstA, ctx.visFirstB);
    const auto startIt = std::lower_bound(
        sections_.cbegin(), sections_.cend(), minVis,
        [](const Section& s, int v) { return (std::max)(s.lastA, s.lastB) < v; });
    int visible = 0;
    int tA = 0, bA = 0, tB = 0, bB = 0;
    for (int i = static_cast<int>(startIt - sections_.cbegin()); i < sections_.size(); ++i) {
        const Section& sec = sections_.at(i);
        if (sec.firstA > ctx.visLastA && sec.firstB > ctx.visLastB) break;
        if (sectionSpan(i, ctx, &tA, &bA, &tB, &bB)) {
            ++visible;
        }
    }
    return visible;
}

int TextDiffGutter::sectionIndexAtPoint(const QPointF& pos) const
{
    return sectionAtPoint(pos);
}

void TextDiffGutter::mouseMoveEvent(QMouseEvent* event)
{
    setHoveredSection(sectionAtPoint(event->position()));
    event->ignore();
}

void TextDiffGutter::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        const int idx = sectionAtPoint(event->position());
        if (idx >= 0 && idx < sections_.size()) {
            setHoveredSection(idx);
            if (selectHandler_) {
                selectHandler_(sections_.at(idx).firstRow);
            }
            event->accept();
            return;
        }
    }
    event->ignore();
}

void TextDiffGutter::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && sectionAtPoint(event->position()) < 0) {
        if (auto* handle = qobject_cast<QSplitterHandle*>(parentWidget())) {
            if (auto* splitter = handle->splitter(); splitter && splitter->count() == 2) {
                const int half = (std::max)(1, (splitter->width() - splitter->handleWidth()) / 2);
                splitter->setSizes({half, half});
                if (resetSplitHandler_) resetSplitHandler_();
                event->accept();
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void TextDiffGutter::leaveEvent(QEvent* event)
{
    setHoveredSection(-1);
    QWidget::leaveEvent(event);
}

void TextDiffGutter::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    setProperty("visibleBridgeCount", visibleSectionCount());
}

void TextDiffGutter::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setClipRect(rect());
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    painter.fillRect(rect(), tk.surface);
    painter.setPen(tk.border);
    painter.drawLine(0, 0, 0, height());
    painter.drawLine(width() - 1, 0, width() - 1, height());

    ViewportCtx ctx;
    if (!buildViewportCtx(&ctx)) return;

    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal xLeft = 1.0;
    const qreal xRight = static_cast<qreal>(width()) - 1.0;
    const qreal span = xRight - xLeft;
    const qreal cx1 = xLeft + span * 0.46;
    const qreal cx2 = xRight - span * 0.46;

    const int minVis = (std::min)(ctx.visFirstA, ctx.visFirstB);
    const auto startIt = std::lower_bound(
        sections_.cbegin(), sections_.cend(), minVis,
        [](const Section& s, int v) { return (std::max)(s.lastA, s.lastB) < v; });
    for (int i = static_cast<int>(startIt - sections_.cbegin()); i < sections_.size(); ++i) {
        const Section& section = sections_.at(i);
        if (section.firstA > ctx.visLastA && section.firstB > ctx.visLastB) break;
        int topA = 0, bottomA = 0, topB = 0, bottomB = 0;
        if (!sectionSpan(i, ctx, &topA, &bottomA, &topB, &bottomB)) continue;

        const bool current = currentRow_ >= section.firstRow && currentRow_ <= section.lastRow;
        const bool hovered = (i == hoveredSection_);
        const QColor movedBase = apptheme::diffColor(apptheme::DiffColorRole::Moved, dark);
        const QColor movedTone = dark ? movedBase.lighter(240) : movedBase.darker(190);
        const QColor base = current ? tk.accent : (section.moved ? movedTone : (section.minor ? tk.accent : tk.danger));
        const bool aligned = qAbs(topA - topB) <= 2 && qAbs(bottomA - bottomB) <= 2;

        if (aligned && !hovered) {
            QColor tick = base;
            tick.setAlpha(current ? (dark ? 150 : 120) : (dark ? 95 : 70));
            painter.setPen(Qt::NoPen);
            painter.setBrush(tick);
            const qreal hA = (std::max)(3, bottomA - topA);
            const qreal hB = (std::max)(3, bottomB - topB);
            painter.drawRoundedRect(QRectF(1.0, topA + 1.0, 2.0, qMax<qreal>(2.0, hA - 2.0)), 1.0, 1.0);
            painter.drawRoundedRect(QRectF(width() - 3.0, topB + 1.0, 2.0, qMax<qreal>(2.0, hB - 2.0)), 1.0, 1.0);
            continue;
        }

        QColor fill = base;
        fill.setAlpha(current ? (dark ? 54 : 28) : (hovered ? (dark ? 44 : 24) : (dark ? 30 : 16)));
        QColor edge = base;
        edge.setAlpha(current ? (dark ? 110 : 70) : (hovered ? 80 : 42));

        QPainterPath ribbon;
        ribbon.moveTo(xLeft, topA);
        ribbon.cubicTo(cx1, topA, cx2, topB, xRight, topB);
        ribbon.lineTo(xRight, bottomB);
        ribbon.cubicTo(cx2, bottomB, cx1, bottomA, xLeft, bottomA);
        ribbon.closeSubpath();

        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawPath(ribbon);

        QPainterPath topEdge;
        topEdge.moveTo(xLeft, topA);
        topEdge.cubicTo(cx1, topA, cx2, topB, xRight, topB);
        QPainterPath bottomEdge;
        bottomEdge.moveTo(xLeft, bottomA);
        bottomEdge.cubicTo(cx1, bottomA, cx2, bottomB, xRight, bottomB);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(edge, 0.75));
        painter.drawPath(topEdge);
        painter.drawPath(bottomEdge);
    }
}

bool TextDiffGutter::buildViewportCtx(ViewportCtx* ctx) const
{
    if (!left_ || !right_ || !ctx) return false;
    if (!left_->visibleBlockRange(&ctx->visFirstA, &ctx->visLastA)) return false;
    if (!right_->visibleBlockRange(&ctx->visFirstB, &ctx->visLastB)) return false;
    ctx->vpHA = (std::max)(1, left_->viewport()->height());
    ctx->vpHB = (std::max)(1, right_->viewport()->height());
    QWidget* common = parentWidget();
    while (common && !common->isAncestorOf(left_->viewport())) {
        common = common->parentWidget();
    }
    const int gutterY = common ? mapTo(common, QPoint(0, 0)).y() : y();
    ctx->offA = (common && common->isAncestorOf(left_->viewport()))
        ? (left_->viewport()->mapTo(common, QPoint(0, 0)).y() - gutterY) : 0;
    ctx->offB = (common && common->isAncestorOf(right_->viewport()))
        ? (right_->viewport()->mapTo(common, QPoint(0, 0)).y() - gutterY) : 0;
    return true;
}

bool TextDiffGutter::sectionSpan(int index, const ViewportCtx& ctx,
                                 int* topA, int* bottomA, int* topB, int* bottomB) const
{
    if (index < 0 || index >= sections_.size()) return false;
    const Section& section = sections_.at(index);
    if (section.firstA < 0 || section.firstB < 0) return false;
    const bool aboveA = section.lastA < ctx.visFirstA;
    const bool belowA = section.firstA > ctx.visLastA;
    const bool aboveB = section.lastB < ctx.visFirstB;
    const bool belowB = section.firstB > ctx.visLastB;
    if ((aboveA && aboveB) || (belowA && belowB)) return false;

    int rawTopA = 0, rawBotA = 0, rawTopB = 0, rawBotB = 0;
    bool validA = true, validB = true;
    bool visA = false, visB = false;
    if (aboveA) { rawTopA = -4; rawBotA = -2; }
    else if (belowA) { rawTopA = ctx.vpHA + 2; rawBotA = ctx.vpHA + 4; }
    else { visA = left_->blockVerticalSpan(section.firstA, section.lastA, &rawTopA, &rawBotA, &validA); }

    if (aboveB) { rawTopB = -4; rawBotB = -2; }
    else if (belowB) { rawTopB = ctx.vpHB + 2; rawBotB = ctx.vpHB + 4; }
    else { visB = right_->blockVerticalSpan(section.firstB, section.lastB, &rawTopB, &rawBotB, &validB); }

    if (!validA || !validB || (!visA && !visB)) return false;

    const int clampLo = -4;
    const int clampHi = height() + 4;
    const int tA = qBound(clampLo, rawTopA + ctx.offA, clampHi);
    const int bA = qBound(tA + 2, rawBotA + ctx.offA, clampHi + 2);
    const int tB = qBound(clampLo, rawTopB + ctx.offB, clampHi);
    const int bB = qBound(tB + 2, rawBotB + ctx.offB, clampHi + 2);
    if (topA) *topA = tA;
    if (bottomA) *bottomA = bA;
    if (topB) *topB = tB;
    if (bottomB) *bottomB = bB;
    return true;
}

int TextDiffGutter::sectionAtPoint(const QPointF& pos) const
{
    ViewportCtx ctx;
    if (!buildViewportCtx(&ctx)) return -1;
    const qreal spanW = (std::max)(1.0, static_cast<qreal>(width()) - 3.0);
    const qreal t = qBound(0.0, (pos.x() - 1.5) / spanW, 1.0);
    const qreal s = t * t * (3.0 - 2.0 * t);
    for (int i = 0; i < sections_.size(); ++i) {
        int topA = 0, bottomA = 0, topB = 0, bottomB = 0;
        if (!sectionSpan(i, ctx, &topA, &bottomA, &topB, &bottomB)) continue;
        const qreal topAtX = static_cast<qreal>(topA) + s * static_cast<qreal>(topB - topA);
        const qreal botAtX = static_cast<qreal>(bottomA) + s * static_cast<qreal>(bottomB - bottomA);
        if (pos.y() >= topAtX - 3.0 && pos.y() <= botAtX + 3.0) return i;
    }
    return -1;
}

TextResultModel::TextResultModel(QVector<textcompare::TextDifference>* differences, QObject* parent)
    : QAbstractTableModel(parent), differences_(differences)
{
}

int TextResultModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : differences_->size();
}

int TextResultModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 7;
}

QVariant TextResultModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= differences_->size()
        || index.column() < 0 || index.column() >= 7) {
        return QVariant();
    }
    const textcompare::TextDifference& difference = differences_->at(index.row());
    if (role == Qt::UserRole) {
        return QVariant::fromValue<qulonglong>(difference.offsetA);
    }
    if (role == Qt::UserRole + 1) {
        return QVariant::fromValue<qulonglong>(difference.offsetB);
    }
    if (role == Qt::UserRole + 2) {
        return difference.lineA != 0;
    }
    if (role == Qt::UserRole + 3) {
        return difference.lineB != 0;
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    switch (index.column()) {
    case 0:
        return difference.minor
            ? textcompare::differenceKindName(difference.kind) + QString::fromUtf8("（次要）")
            : textcompare::differenceKindName(difference.kind);
    case 1:
        return textsessioncodec::lineText(difference.lineA);
    case 2:
        return textsessioncodec::lineText(difference.lineB);
    case 3:
        return textsessioncodec::offsetText(difference.lineA, difference.offsetA);
    case 4:
        return textsessioncodec::offsetText(difference.lineB, difference.offsetB);
    case 5:
        return difference.textA;
    case 6:
        return difference.textB;
    default:
        return QVariant();
    }
}

QVariant TextResultModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    static const char* headers[] = {
        "类型", "A 行", "B 行", "A 偏移", "B 偏移", "左侧预览", "右侧预览"
    };
    return section >= 0 && section < 7 ? QString::fromUtf8(headers[section]) : QVariant();
}

void TextResultModel::setRows(const QVector<textcompare::TextDifference>& rows)
{
    beginResetModel();
    *differences_ = rows;
    endResetModel();
}

namespace textcomparewidgets {

void populateEditorContextMenu(QWidget* owner, QMenu* menu, bool isRight, int blk, bool canCopySection, const QVector<int>& diffBlocks,
                               const QVector<textcompare::TextDifference>& differences, QAction* alignWithAct, QAction* isolateLinesAct,
                               const std::function<void(int)>& onCopySection, const std::function<void(quint64, bool)>& onJumpMovedPair,
                               const std::function<void(bool)>& onShowFind, const std::function<void()>& onGoToLine,
                               const QString& selectedText, const std::function<void()>& onMarkUnimportant)
{
    if (!menu) return;
    int hitIdx = -1;
    for (int i = 0; i < diffBlocks.size(); ++i) { if (diffBlocks.at(i) == blk) { hitIdx = i; break; } }
    if (!selectedText.isEmpty() && onMarkUnimportant) {
        const QString clipped = selectedText.size() > 28
            ? selectedText.left(28) + QString(QChar(0x2026))
            : selectedText;
        QAction* markAct = new QAction(QString::fromUtf8("将选中内容标为不重要差异 (“%1”)").arg(clipped), menu);
        markAct->setObjectName(QStringLiteral("textMarkSelectionUnimportantAction"));
        QObject::connect(markAct, &QAction::triggered, owner, [onMarkUnimportant]() { onMarkUnimportant(); });
        if (!menu->actions().isEmpty()) {
            menu->insertAction(menu->actions().first(), markAct);
            menu->insertSeparator(menu->actions().at(1));
        } else {
            menu->addAction(markAct);
        }
    }
    if (hitIdx >= 0 && hitIdx < differences.size() && onJumpMovedPair) {
        const auto& md = differences.at(hitIdx);
        if (((!isRight && md.kind == textcompare::LeftOnly) || (isRight && md.kind == textcompare::RightOnly)) && md.moved && md.movedPairLine > 0) {
            const quint64 pl = md.movedPairLine;
            QAction* jumpAct = new QAction(QString::fromUtf8("跳转到移动配对行（%1 第 %2 行）").arg(isRight ? QString::fromUtf8("左侧") : QString::fromUtf8("右侧")).arg(pl), menu);
            QObject::connect(jumpAct, &QAction::triggered, owner, [onJumpMovedPair, pl, isRight]() { onJumpMovedPair(pl, !isRight); });
            if (!menu->actions().isEmpty()) menu->insertAction(menu->actions().first(), jumpAct); else menu->addAction(jumpAct);
        }
    }
    if (canCopySection && hitIdx >= 0) {
        QAction* act = new QAction(isRight ? QString::fromUtf8("复制到左侧（当前差异段）") : QString::fromUtf8("复制到右侧（当前差异段）"), menu);
        QObject::connect(act, &QAction::triggered, owner, [onCopySection, hitIdx]() { onCopySection(hitIdx); });
        if (!menu->actions().isEmpty()) { menu->insertAction(menu->actions().first(), act); menu->insertSeparator(menu->actions().at(1)); } else menu->addAction(act);
    }
    menu->addSeparator();
    QAction* findAct = menu->addAction(QString::fromUtf8("查找"), owner, [onShowFind]() { onShowFind(false); }); findAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+F")));
    QAction* replaceAct = menu->addAction(QString::fromUtf8("查找并替换"), owner, [onShowFind]() { onShowFind(true); }); replaceAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+H")));
    QAction* gotoAct = menu->addAction(QString::fromUtf8("跳转到行"), owner, onGoToLine); gotoAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    menu->addSeparator(); menu->addAction(alignWithAct); menu->addAction(isolateLinesAct);
}

} // namespace textcomparewidgets

