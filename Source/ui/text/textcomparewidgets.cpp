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
    if (!buildViewportCtx(&ctx)) return 0;
    int visible = 0;
    int tA = 0, bA = 0, tB = 0, bB = 0;
    for (int i = 0; i < sections_.size(); ++i) {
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
    const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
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

    for (int i = 0; i < sections_.size(); ++i) {
        int topA = 0, bottomA = 0, topB = 0, bottomB = 0;
        if (!sectionSpan(i, ctx, &topA, &bottomA, &topB, &bottomB)) continue;

        const Section& section = sections_.at(i);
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

namespace {
inline QString text(const char* value) { return QString::fromUtf8(value); }

class RulerFormatLabel final : public QLabel {
public:
    using QLabel::QLabel;
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const QRect r = contentsRect();
        const QString elided = fontMetrics().elidedText(text(), Qt::ElideRight, r.width());
        p.setPen(palette().color(foregroundRole()));
        p.setFont(font());
        p.drawText(r, alignment(), elided);
    }
};
}

void installStandalonePalette(QWidget* widget)
{
    widget->setPalette(apptheme::buildPalette(false));
}

void configurePathCombos(QComboBox* leftEdit, QComboBox* rightEdit,
                         QPushButton* leftBtn, QPushButton* rightBtn,
                         const QString& leftPath, const QString& rightPath)
{
    leftEdit->setObjectName(QStringLiteral("textLeftPath"));
    rightEdit->setObjectName(QStringLiteral("textRightPath"));
    leftBtn->setObjectName(QStringLiteral("textLeftBrowse"));
    rightBtn->setObjectName(QStringLiteral("textRightBrowse"));
    for (QComboBox* c : {leftEdit, rightEdit}) {
        c->setEditable(true);
        c->setInsertPolicy(QComboBox::NoInsert);
        c->setMaxCount(12);
        c->setMaxVisibleItems(12);
        c->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        c->setMinimumHeight(24);
    }
    leftEdit->lineEdit()->setObjectName(QStringLiteral("textLeftPathEdit"));
    rightEdit->lineEdit()->setObjectName(QStringLiteral("textRightPathEdit"));
    textsessioncodec::loadPathHistory(leftEdit, QStringLiteral("text/leftPathHistory"));
    textsessioncodec::loadPathHistory(rightEdit, QStringLiteral("text/rightPathHistory"));
    textsessioncodec::setPathText(leftEdit, leftPath);
    textsessioncodec::setPathText(rightEdit, rightPath);
    for (QPushButton* b : {leftBtn, rightBtn}) {
        b->setText(QString());
        b->setIcon(apptheme::icon(apptheme::IconId::Open));
        b->setFlat(true);
        b->setMinimumSize(24, 22);
    }
    leftBtn->setToolTip(text("选择左侧文件"));
    rightBtn->setToolTip(text("选择右侧文件"));
}

void configureOptionControls(const OptionControls& o)
{
    o.ignoreWhitespace->setObjectName(QStringLiteral("textIgnoreWhitespace"));
    o.ignoreLeadWs->setObjectName(QStringLiteral("textIgnoreLeadWs"));
    o.ignoreInnerWs->setObjectName(QStringLiteral("textIgnoreInnerWs"));
    o.ignoreTrailWs->setObjectName(QStringLiteral("textIgnoreTrailWs"));
    o.ignoreCase->setObjectName(QStringLiteral("textIgnoreCase"));
    o.compareEol->setObjectName(QStringLiteral("textCompareEol"));
    o.ignoreComments->setObjectName(QStringLiteral("textIgnoreComments"));
    o.orphansImportant->setObjectName(QStringLiteral("textOrphansImportant"));
    o.orphansImportant->setChecked(true);
    o.ignoreRegex->setObjectName(QStringLiteral("textIgnoreRegex"));
    o.ignoreRegex->setPlaceholderText(text("不重要文本正则（多条用 ; 分隔，如 \\d{4}-\\d{2}-\\d{2}）"));
    o.ignoreRegex->setMinimumWidth(200);
    o.replacementRules->setObjectName(QStringLiteral("textReplacementRules"));
    o.replacementRules->setPlaceholderText(text("等价替换规则（如 foo=>bar; ^v1_=>v2_）"));
    o.replacementRules->setMinimumWidth(180);
    o.detectMoved->setObjectName(QStringLiteral("textDetectMovedBlocks"));
    o.detectMoved->setChecked(true);
    o.structuredFormat->setObjectName(QStringLiteral("textStructuredFormatCombo"));
    for (const auto fmt : {textcompare::StructuredFormat::None, textcompare::StructuredFormat::Auto,
                           textcompare::StructuredFormat::Json, textcompare::StructuredFormat::Yaml,
                           textcompare::StructuredFormat::Toml, textcompare::StructuredFormat::Xml,
                           textcompare::StructuredFormat::Ini}) {
        o.structuredFormat->addItem(textcompare::structuredFormatLabel(fmt), static_cast<int>(fmt));
    }
    o.alignMode->setObjectName(QStringLiteral("textAlignMode"));
    for (const auto m : {textcompare::AlignMode::Standard, textcompare::AlignMode::Myers,
                         textcompare::AlignMode::Patience, textcompare::AlignMode::Unaligned}) {
        o.alignMode->addItem(textcompare::alignModeLabel(m), static_cast<int>(m));
    }
    o.skew->setObjectName(QStringLiteral("textSkewTolerance"));
    o.skew->setRange(1, 100000);
    o.skew->setValue(2000);
    o.skew->setSuffix(text(" 行"));
    o.closeness->setObjectName(QStringLiteral("textUseCloseness"));
    o.closeness->setChecked(true);
    o.neverAlign->setObjectName(QStringLiteral("textNeverAlignDiffs"));
    o.maxDifferences->setObjectName(QStringLiteral("textMaxDifferences"));
    o.maxDifferences->setRange(1, 1000000);
    o.maxDifferences->setValue(10000);
    o.stopAtMax->setObjectName(QStringLiteral("textStopAtMaxDifferences"));
}

void configureToolbarButtons(const ToolbarButtons& b, bool embeddedMode)
{
    b.advanced->setObjectName(QStringLiteral("textAdvancedToggle"));
    b.advanced->setProperty("sectionToggle", true);
    b.advanced->setCheckable(true);
    b.structuredTree->setObjectName(QStringLiteral("textStructuredTreeToggle"));
    b.structuredTree->setText(text("树形"));
    b.structuredTree->setCheckable(true);
    b.structuredTree->setProperty("sectionToggle", true);
    b.home->setObjectName(QStringLiteral("textToolbarHome"));
    b.sessions->setObjectName(QStringLiteral("textToolbarSessions"));
    b.start->setObjectName(QStringLiteral("textStartButton"));
    b.cancel->setObjectName(QStringLiteral("textCancelButton"));
    b.cancel->setProperty("dangerAction", true);
    b.exportBtn->setObjectName(QStringLiteral("textExportButton"));
    b.edit->setObjectName(QStringLiteral("textEditButton"));
    b.prevDiff->setObjectName(QStringLiteral("textPreviousDifference"));
    b.nextDiff->setObjectName(QStringLiteral("textNextDifference"));
    b.diffList->setObjectName(QStringLiteral("textDifferenceListToggle"));
    b.diffList->setCheckable(true);
    for (QAbstractButton* btn : {static_cast<QAbstractButton*>(b.prevDiff),
                                 static_cast<QAbstractButton*>(b.nextDiff),
                                 static_cast<QAbstractButton*>(b.diffList)}) {
        btn->setProperty("compactAction", true);
    }
    b.allFilter->setObjectName(QStringLiteral("textFilterAll"));
    b.diffFilter->setObjectName(QStringLiteral("textFilterDifferences"));
    b.sameFilter->setObjectName(QStringLiteral("textFilterSame"));
    b.contextFilter->setObjectName(QStringLiteral("textFilterContext"));
    b.minorFilter->setObjectName(QStringLiteral("textFilterMinor"));
    for (QToolButton* p : {b.allFilter, b.diffFilter, b.sameFilter, b.contextFilter, b.minorFilter}) {
        p->setProperty("filterPill", true);
    }
    b.copy->setObjectName(QStringLiteral("textToolbarCopy"));
    b.swap->setObjectName(QStringLiteral("textToolbarSwap"));
    b.home->setText(text("主页")); b.home->setIcon(apptheme::icon(apptheme::IconId::Home));
    b.sessions->setText(text("会话")); b.sessions->setIcon(apptheme::icon(apptheme::IconId::Sessions));
    b.allFilter->setText(text("全部")); b.allFilter->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    b.diffFilter->setText(text("差异")); b.diffFilter->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    b.sameFilter->setText(text("相同")); b.sameFilter->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    b.contextFilter->setText(text("上下文")); b.contextFilter->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
    b.minorFilter->setText(text("次要")); b.minorFilter->setIcon(apptheme::icon(apptheme::IconId::FilterMinor));
    b.minorFilter->setCheckable(true);
    b.minorFilter->setToolTip(text("忽略不重要差异：开启后隐藏空白/大小写/注释/正则等次要差异；关闭后以蓝色高亮展示次要差异"));
    b.advanced->setText(text("规则")); b.advanced->setIcon(apptheme::icon(apptheme::IconId::Rules));
    b.structuredTree->setIcon(apptheme::icon(apptheme::IconId::Structure));
    b.copy->setText(text("复制")); b.copy->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    b.prevDiff->setText(text("上一处")); b.prevDiff->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    b.nextDiff->setText(text("下一处")); b.nextDiff->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    b.swap->setText(text("交换")); b.swap->setIcon(apptheme::icon(apptheme::IconId::Swap));
    b.start->setText(text("重新比较")); b.start->setIcon(apptheme::icon(apptheme::IconId::Reload));
    for (QToolButton* tb : {b.home, b.sessions, b.minorFilter, b.advanced, b.structuredTree,
                            b.copy, b.prevDiff, b.nextDiff, b.swap, b.start}) {
        tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->setIconSize(QSize(14, 14));
        tb->setFixedHeight(embeddedMode ? 26 : 36);
        tb->setMinimumWidth(44);
        tb->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    }
    auto* filterGroup = new QButtonGroup(b.allFilter);
    filterGroup->setExclusive(true);
    for (QToolButton* fb : {b.allFilter, b.diffFilter, b.sameFilter, b.contextFilter}) {
        fb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        fb->setIconSize(QSize(14, 14));
        fb->setFixedHeight(embeddedMode ? 22 : 24);
        fb->setCheckable(true);
        fb->setAutoRaise(true);
        filterGroup->addButton(fb);
    }
    b.allFilter->setChecked(true);
}

void configureOverviewWidget(DiffOverviewWidget* overview, bool embeddedMode)
{
    overview->setObjectName(QStringLiteral("textDifferenceOverview"));
    overview->setFixedWidth(16);
    if (!embeddedMode) {
        const apptheme::Tokens tk = apptheme::tokens(false);
        QPalette ovPal = overview->palette();
        ovPal.setColor(QPalette::Base, tk.canvas);
        ovPal.setColor(QPalette::AlternateBase, tk.elevated);
        ovPal.setColor(QPalette::Mid, tk.borderStrong);
        ovPal.setColor(QPalette::Highlight, tk.surface);
        overview->setPalette(ovPal);
    }
    overview->showMarker(true);
    overview->setAccessibleName(text("文本差异概览"));
    overview->setToolTip(text("差异概览：点击差异跳转；白色视口框表示当前可见范围，蓝色小三角表示当前行"));
}

void configureResultTable(QTableView* table)
{
    table->setObjectName(QStringLiteral("textResults"));
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    const int colWidths[5] = {76, 84, 84, 84, 84};
    for (int col = 0; col < 5; ++col) {
        table->horizontalHeader()->setSectionResizeMode(col, QHeaderView::Interactive);
        table->setColumnWidth(col, colWidths[col]);
    }
    table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
}

void configureTextEditors(TextPreviewEdit* left, TextPreviewEdit* right, const QFont& fixedFont)
{
    left->setObjectName(QStringLiteral("textLeftPreview"));
    right->setObjectName(QStringLiteral("textRightPreview"));
    left->setCopyName(text("将当前差异段复制到右侧"));
    right->setCopyName(text("将当前差异段复制到左侧"));
    for (TextPreviewEdit* p : {left, right}) {
        p->setReadOnly(true);
        p->setLineWrapMode(QPlainTextEdit::NoWrap);
        p->setFrameShape(QFrame::NoFrame);
        p->setProperty("flushViewport", true);
        p->setFont(fixedFont);
    }
    left->setPlaceholderText(text("选择一处差异后显示左侧内容"));
    right->setPlaceholderText(text("选择一处差异后显示右侧内容"));
    left->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

QWidget* buildPathBar(QWidget* owner, QComboBox* leftEdit, QComboBox* rightEdit,
                      QPushButton* leftBtn, QPushButton* rightBtn,
                      QToolButton* leftSave, QToolButton* rightSave,
                      QLabel** leftBadgeOut, QLabel** rightBadgeOut, bool embeddedMode)
{
    auto* paths = new QGridLayout;
    auto* leftLabel = new QLabel(text("A"), owner);
    leftLabel->setObjectName(QStringLiteral("textLeftPathSideBadge"));
    auto* rightLabel = new QLabel(text("B"), owner);
    rightLabel->setObjectName(QStringLiteral("textRightPathSideBadge"));
    for (QLabel* l : {leftLabel, rightLabel}) {
        l->setAlignment(Qt::AlignCenter);
        l->setFixedWidth(24);
    }
    workflowux::configurePathField(leftLabel, leftEdit, leftBtn, text("左侧文本路径"));
    workflowux::configurePathField(rightLabel, rightEdit, rightBtn, text("右侧文本路径"));
    Q_UNUSED(embeddedMode);
    leftEdit->setProperty("compactPathCombo", true);
    rightEdit->setProperty("compactPathCombo", true);
    leftSave->setObjectName(QStringLiteral("textLeftPathSavePlaceholder"));
    rightSave->setObjectName(QStringLiteral("textRightPathSavePlaceholder"));
    for (QToolButton* b : {leftSave, rightSave}) {
        b->setMinimumSize(20, 22);
        b->setAutoRaise(true);
        b->setEnabled(false);
        b->setIcon(apptheme::icon(apptheme::IconId::Save));
        b->setToolTip(text("进入主窗格编辑后，可保存这一侧的未保存内容。"));
        b->setAccessibleDescription(b->toolTip());
    }
    leftSave->setAccessibleName(text("保存左侧文本"));
    rightSave->setAccessibleName(text("保存右侧文本"));
    paths->addWidget(leftLabel, 0, 0); paths->addWidget(leftEdit, 0, 1); paths->addWidget(leftBtn, 0, 2); paths->addWidget(leftSave, 0, 3);
    paths->addWidget(rightLabel, 0, 4); paths->addWidget(rightEdit, 0, 5); paths->addWidget(rightBtn, 0, 6); paths->addWidget(rightSave, 0, 7);
    QWidget::setTabOrder(leftEdit, leftBtn);
    QWidget::setTabOrder(leftBtn, rightEdit);
    QWidget::setTabOrder(rightEdit, rightBtn);
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(4);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(5, 1);
    auto* pathContent = new QWidget(owner);
    pathContent->setObjectName(QStringLiteral("textPathContent"));
    pathContent->setLayout(paths);
    if (leftBadgeOut) *leftBadgeOut = leftLabel;
    if (rightBadgeOut) *rightBadgeOut = rightLabel;
    return pathContent;
}

QWidget* buildAdvancedPanel(QWidget* owner, QWidget* advancedWidget, const OptionControls& o,
                            QPushButton** exportNormalizedOut, QPushButton** rulePresetsOut)
{
    advancedWidget->setObjectName(QStringLiteral("textAdvancedOptions"));
    auto* row = new QWidget(owner);
    row->setObjectName(QStringLiteral("sessionAdvancedRow"));
    auto* advRoot = new QVBoxLayout(advancedWidget);
    advRoot->setContentsMargins(0, 2, 0, 2);
    advRoot->setSpacing(4);
    auto* r1 = new QHBoxLayout; r1->setSpacing(8);
    r1->addWidget(o.ignoreWhitespace); r1->addWidget(o.ignoreCase);
    r1->addWidget(new QLabel(text("最多保留差异"), owner)); r1->addWidget(o.maxDifferences);
    r1->addWidget(o.stopAtMax); r1->addStretch(1);
    auto* r2 = new QHBoxLayout; r2->setSpacing(8);
    r2->addWidget(new QLabel(text("对齐算法"), owner)); r2->addWidget(o.alignMode);
    r2->addWidget(new QLabel(text("结构化预处理"), owner)); r2->addWidget(o.structuredFormat);
    auto* expNorm = new QPushButton(text("导出规范化文件"), owner);
    expNorm->setObjectName(QStringLiteral("textExportNormalizedButton"));
    expNorm->setProperty("compactAction", true);
    expNorm->setEnabled(false);
    r2->addWidget(expNorm);
    r2->addWidget(new QLabel(text("歪斜容差"), owner)); r2->addWidget(o.skew);
    r2->addWidget(o.closeness); r2->addWidget(o.neverAlign); r2->addStretch(1);
    auto* r3 = new QHBoxLayout; r3->setSpacing(6);
    r3->addWidget(o.ignoreLeadWs); r3->addWidget(o.ignoreInnerWs); r3->addWidget(o.ignoreTrailWs);
    r3->addWidget(o.compareEol); r3->addWidget(o.ignoreComments); r3->addWidget(o.orphansImportant);
    r3->addWidget(o.ignoreRegex, 1);
    auto* presets = new QPushButton(text("预设..."), owner);
    presets->setObjectName(QStringLiteral("textRulePresetsButton"));
    presets->setProperty("compactAction", true);
    r3->addWidget(presets);
    r3->addWidget(o.replacementRules, 1); r3->addWidget(o.detectMoved);
    advRoot->addLayout(r1); advRoot->addLayout(r2); advRoot->addLayout(r3);
    auto* advRowLay = new QVBoxLayout(row);
    advRowLay->setContentsMargins(0, 0, 0, 0);
    advRowLay->addWidget(advancedWidget);
    advancedWidget->hide();
    row->hide();
    if (exportNormalizedOut) *exportNormalizedOut = expNorm;
    if (rulePresetsOut) *rulePresetsOut = presets;
    return row;
}

QWidget* buildRulerWidget(QWidget* owner, const QString& name, const QString& posName,
                          const QString& fmtName, const QFont& fixedFont,
                          QLabel** posOut, QLabel** fmtOut)
{
    auto* ruler = new QWidget(owner);
    ruler->setObjectName(name);
    ruler->setMinimumHeight(22);
    auto* pos = new QLabel(text("-:-"), ruler);
    pos->setObjectName(posName);
    pos->setFont(fixedFont);
    pos->setMinimumWidth(44);
    pos->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    auto* fmt = new RulerFormatLabel(text("默认文本"), ruler);
    fmt->setObjectName(fmtName);
    fmt->setFont(fixedFont);
    fmt->setAlignment(Qt::AlignCenter);
    fmt->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    fmt->setMinimumWidth(0);
    auto* lay = new QHBoxLayout(ruler);
    lay->setContentsMargins(4, 0, 4, 0);
    lay->setSpacing(0);
    lay->addWidget(pos);
    lay->addWidget(fmt, 1);
    lay->addSpacing(44);
    if (posOut) *posOut = pos;
    if (fmtOut) *fmtOut = fmt;
    return ruler;
}

QFrame* buildPaneFrame(QWidget* owner, const QString& frameName, TextPreviewEdit* prev,
                       QWidget* ruler, QLabel*, QLabel*, bool rightSide)
{
    auto* grp = new QFrame(owner);
    grp->setObjectName(frameName);
    grp->setFrameShape(QFrame::NoFrame);
    grp->setMinimumWidth(120);
    grp->setProperty("textDropRight", rightSide);
    auto* paneTitle = new QLabel(rightSide ? text("右侧内容 B") : text("左侧内容 A"), grp);
    paneTitle->setObjectName(rightSide ? QStringLiteral("textRightPaneTitle") : QStringLiteral("textLeftPaneTitle"));
    paneTitle->hide();
    auto* lay = new QVBoxLayout(grp);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    lay->addWidget(prev);
    lay->addWidget(ruler);
    return grp;
}

QFrame* buildDetailArea(QWidget* owner, QLabel* diffPos, QLabel* diffDetail,
                        QLabel* leftDetail, QLabel* rightDetail, TextVisualWidgets* vw)
{
    auto* area = new QFrame(owner);
    area->setObjectName(QStringLiteral("textDetailArea"));
    area->setFrameShape(QFrame::NoFrame);
    area->setFixedHeight(108);
    auto* dLay = new QVBoxLayout(area);
    dLay->setContentsMargins(0, 2, 0, 2);
    dLay->setSpacing(1);
    auto* dhLay = new QHBoxLayout;
    dhLay->setSpacing(8);
    dhLay->addWidget(diffPos);
    dhLay->addWidget(diffDetail, 1);
    const auto mkDtb = [area](const QString& name, const QString& label, apptheme::IconId iconId = apptheme::IconId::File, bool withIcon = false) {
        auto* b = new QToolButton(area);
        b->setObjectName(name); b->setText(label);
        if (withIcon) { b->setIcon(apptheme::icon(iconId)); b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); b->setIconSize(QSize(12, 12)); }
        b->setAutoRaise(true); b->setEnabled(false); b->hide();
        return b;
    };
    vw->prevInlineDiffButton = mkDtb(QStringLiteral("textPrevInlineDiffButton"), text("上一行内"), apptheme::IconId::PrevDiff, true);
    vw->inlineDiffPosLabel = new QLabel(text("行内 0 / 0"), area);
    vw->inlineDiffPosLabel->setObjectName(QStringLiteral("textInlineDiffPosLabel"));
    vw->inlineDiffPosLabel->hide();
    vw->nextInlineDiffButton = mkDtb(QStringLiteral("textNextInlineDiffButton"), text("下一行内"), apptheme::IconId::NextDiff, true);
    vw->copyInlineLeftToRightButton = mkDtb(QStringLiteral("textCopyInlineLeftToRightButton"), text("词 A→B"));
    vw->copyInlineRightToLeftButton = mkDtb(QStringLiteral("textCopyInlineRightToLeftButton"), text("词 B→A"));
    vw->editDetailLeftButton = mkDtb(QStringLiteral("textEditDetailLeftButton"), text("改左行"));
    vw->editDetailRightButton = mkDtb(QStringLiteral("textEditDetailRightButton"), text("改右行"));
    for (QWidget* w : {static_cast<QWidget*>(vw->prevInlineDiffButton),
                       static_cast<QWidget*>(vw->inlineDiffPosLabel),
                       static_cast<QWidget*>(vw->nextInlineDiffButton),
                       static_cast<QWidget*>(vw->copyInlineLeftToRightButton),
                       static_cast<QWidget*>(vw->copyInlineRightToLeftButton),
                       static_cast<QWidget*>(vw->editDetailLeftButton),
                       static_cast<QWidget*>(vw->editDetailRightButton)}) {
        dhLay->addWidget(w);
    }
    const QFont fixedFont = apptheme::monoFont();
    for (QLabel* l : {leftDetail, rightDetail}) {
        l->setFont(fixedFont);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        l->setMinimumHeight(22);
        l->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
        l->setProperty("textLineDetail", true);
    }
    dLay->addLayout(dhLay);
    dLay->addWidget(leftDetail);
    dLay->addWidget(rightDetail);
    vw->detailAlignView = new QPlainTextEdit(area);
    vw->detailAlignView->setObjectName(QStringLiteral("textDetailAlignView"));
    vw->detailAlignView->setReadOnly(true);
    vw->detailAlignView->setLineWrapMode(QPlainTextEdit::NoWrap);
    vw->detailAlignView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    vw->detailAlignView->setFont(apptheme::monoFont(9));
    vw->detailAlignView->setFixedHeight(56);
    vw->detailAlignView->setFrameShape(QFrame::NoFrame);
    dLay->addWidget(vw->detailAlignView);
    vw->detailArea = area;
    return area;
}

QAction* addButtonAction(QMenu* menu, const QString& title, QAbstractButton* btn)
{
    QAction* act = menu->addAction(title);
    act->setCheckable(btn->isCheckable());
    QObject::connect(act, &QAction::triggered, btn, [btn]() { btn->click(); });
    QObject::connect(menu, &QMenu::aboutToShow, act, [act, btn]() {
        act->setEnabled(btn->isEnabled());
        if (btn->isCheckable()) act->setChecked(btn->isChecked());
    });
    return act;
}

void installShellActionTags(const ToolbarButtons& b, QAction* recompareAct, QAction* swapAct,
                            QAction* prevAct, QAction* nextAct, QAction* const filterActs[4])
{
    workflowux::setShellAction(b.home, workflowux::ShellHome);
    workflowux::setShellAction(b.sessions, workflowux::ShellSessions);
    workflowux::setShellAction(b.start, workflowux::ShellReload);
    workflowux::setShellAction(b.allFilter, workflowux::ShellAll);
    workflowux::setShellAction(b.diffFilter, workflowux::ShellDifferences);
    workflowux::setShellAction(b.sameFilter, workflowux::ShellSame);
    workflowux::setShellAction(b.prevDiff, workflowux::ShellPreviousDifference);
    workflowux::setShellAction(b.nextDiff, workflowux::ShellNextDifference);
    workflowux::setShellAction(b.swap, workflowux::ShellSwap);
    workflowux::setShellAction(recompareAct, workflowux::ShellReload);
    workflowux::setShellAction(swapAct, workflowux::ShellSwap);
    workflowux::setShellAction(prevAct, workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextAct, workflowux::ShellNextDifference);
    workflowux::setShellAction(filterActs[0], workflowux::ShellAll);
    workflowux::setShellAction(filterActs[1], workflowux::ShellDifferences);
    workflowux::setShellAction(filterActs[2], workflowux::ShellSame);
}

void configureStatusLabels(QProgressBar* progressBar, QLabel* statusIcon, QLabel* status,
                           QLabel* compState, QLabel* editMode, QLabel* encoding,
                           QLabel* loadTime, QLabel* diffPos, QLabel* diffDetail,
                           QLabel* leftMeta, QLabel* rightMeta,
                           QLabel* leftLineDetail, QLabel* rightLineDetail,
                           const QString& leftPath, const QString& rightPath)
{
    progressBar->setObjectName(QStringLiteral("textProgress"));
    progressBar->setRange(0, 1000); progressBar->setValue(0); progressBar->hide();
    statusIcon->setObjectName(QStringLiteral("textStatusIcon"));
    statusIcon->setFixedSize(14, 18); statusIcon->setAlignment(Qt::AlignCenter);
    statusIcon->hide();
    status->setObjectName(QStringLiteral("textStatus")); status->setProperty("statusRole", true);
    compState->setObjectName(QStringLiteral("textComparisonState"));
    editMode->setObjectName(QStringLiteral("textEditMode"));
    loadTime->setObjectName(QStringLiteral("textLoadTime"));
    for (QLabel* l : {compState, editMode, loadTime, encoding}) l->setProperty("textStatusSegment", true);
    encoding->setObjectName(QStringLiteral("textEncodingCapsule"));
    encoding->setText(textsessioncodec::encodingCapsuleText(leftPath, rightPath));
    diffPos->setObjectName(QStringLiteral("textDifferencePosition")); diffPos->hide();
    diffDetail->setObjectName(QStringLiteral("textDifferenceDetail")); diffDetail->hide();
    diffDetail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    leftMeta->setObjectName(QStringLiteral("textLeftMetadata"));
    rightMeta->setObjectName(QStringLiteral("textRightMetadata"));
    leftMeta->setProperty("role", QStringLiteral("mutedHint"));
    rightMeta->setProperty("role", QStringLiteral("mutedHint"));
    leftLineDetail->setObjectName(QStringLiteral("textLeftLineDetail"));
    rightLineDetail->setObjectName(QStringLiteral("textRightLineDetail"));
}

void configureCoreActions(QWidget* owner, QAction* copyToR, QAction* copyToL,
                          QAction* prevDiff, QAction* nextDiff,
                          QAction* hexDetails, QAction* alignDetails,
                          QAction* clearBookmarks, QAction* alignWith,
                          QAction* isolateLines, QAction* undoAlign,
                          QAction* redoAlign, QAction* clearAligns)
{
    copyToR->setObjectName(QStringLiteral("textCopySectionToRightAction")); copyToR->setText(text("复制当前段到右侧"));
    copyToL->setObjectName(QStringLiteral("textCopySectionToLeftAction")); copyToL->setText(text("复制当前段到左侧"));
    prevDiff->setObjectName(QStringLiteral("textPreviousDifferenceAction")); prevDiff->setText(text("上一处差异"));
    nextDiff->setObjectName(QStringLiteral("textNextDifferenceAction")); nextDiff->setText(text("下一处差异"));
    prevDiff->setEnabled(false); nextDiff->setEnabled(false);
    hexDetails->setObjectName(QStringLiteral("textHexDetailsAction")); hexDetails->setText(text("十六进制详情")); hexDetails->setCheckable(true);
    alignDetails->setObjectName(QStringLiteral("textAlignmentDetailsAction")); alignDetails->setText(text("字符对齐详情")); alignDetails->setCheckable(true);
    clearBookmarks->setObjectName(QStringLiteral("textClearBookmarksAction")); clearBookmarks->setEnabled(false);
    alignWith->setObjectName(QStringLiteral("textAlignWithAction"));
    isolateLines->setObjectName(QStringLiteral("textIsolateLinesAction"));
    undoAlign->setObjectName(QStringLiteral("textUndoManualAlignmentAction"));
    redoAlign->setObjectName(QStringLiteral("textRedoManualAlignmentAction"));
    clearAligns->setObjectName(QStringLiteral("textClearManualAlignmentsAction"));
    for (QAction* a : {alignWith, isolateLines, undoAlign, redoAlign, clearAligns}) a->setEnabled(false);
    auto* grp = new QActionGroup(owner);
    grp->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    grp->addAction(hexDetails); grp->addAction(alignDetails);
}

ResponsiveCommandBar* buildCommandBar(QWidget* owner, const ToolbarButtons& b,
                                      QToolButton** fileInfoBtnOut, bool embeddedMode)
{
    auto* controls = new ResponsiveCommandBar(QStringLiteral("textCommandBar"), owner);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveWideWidth", 900);
    controls->setProperty("responsiveCompactWidth", 800);
    if (!embeddedMode) {
        controls->addButton(b.home, ResponsiveCommandBar::Secondary);
        controls->addButton(b.sessions, ResponsiveCommandBar::Secondary);
        controls->addSeparator(ResponsiveCommandBar::Secondary);
    } else { b.home->hide(); b.sessions->hide(); }
    auto* filterSeg = new SegmentedGroup(owner);
    filterSeg->setObjectName(QStringLiteral("textFilterSegment"));
    filterSeg->setButtons({b.allFilter, b.diffFilter, b.sameFilter, b.contextFilter});
    controls->addWidget(filterSeg);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(b.minorFilter, ResponsiveCommandBar::Secondary);
    controls->addButton(b.advanced, ResponsiveCommandBar::Secondary);
    controls->addButton(b.structuredTree, ResponsiveCommandBar::WideOnly);
    auto* infoBtn = new QToolButton(owner);
    infoBtn->setObjectName(QStringLiteral("textFileInfoToggle"));
    infoBtn->setText(text("信息"));
    infoBtn->setIcon(apptheme::icon(apptheme::IconId::Info));
    infoBtn->setIconSize(QSize(14, 14));
    infoBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    infoBtn->setCheckable(true); infoBtn->setChecked(!embeddedMode);
    infoBtn->setProperty("compactAction", true);
    controls->addButton(infoBtn, ResponsiveCommandBar::WideOnly);
    controls->addSeparator(ResponsiveCommandBar::WideOnly);
    controls->addButton(b.copy, ResponsiveCommandBar::Secondary);
    controls->addButton(b.prevDiff, ResponsiveCommandBar::Essential);
    controls->addButton(b.nextDiff, ResponsiveCommandBar::Essential);
    controls->addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(b.swap, ResponsiveCommandBar::Secondary);
    controls->addButton(b.start, ResponsiveCommandBar::Essential);
    controls->addStretch(1);
    for (QPushButton* pb : {b.cancel, b.exportBtn, b.edit, b.diffList}) {
        pb->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        pb->hide();
    }
    if (fileInfoBtnOut) *fileInfoBtnOut = infoBtn;
    return controls;
}

void applyRunningWidgetStates(bool running, const OptionControls& o, const ToolbarButtons& b,
                              QComboBox* leftEdit, QComboBox* rightEdit,
                              QPushButton* leftBtn, QPushButton* rightBtn,
                              bool canPrintNow, bool comparisonAvailable,
                              bool hasDiffs, bool allowNav, bool previewLoaded,
                              QAction* swapAct, QAction* recompareAct, QAction* cancelAct,
                              QAction* const filterActs[4],
                              QAction* prevSec, QAction* nextSec,
                              QAction* prevDiff, QAction* nextDiff,
                              QAction* printAct, QAction* pdfAct,
                              QAction* pasteL, QAction* pasteR, QAction* clipAct,
                              QAction* expPatch, QAction* appPatch, QAction* rulePresetsAct,
                              QPushButton* rulePresetsBtn, QToolButton* encodingBtn,
                              DiffOverviewWidget* overview, QProgressBar* progress)
{
    const auto mode = static_cast<textcompare::AlignMode>(o.alignMode->currentData().toInt());
    for (QWidget* w : {static_cast<QWidget*>(leftEdit), static_cast<QWidget*>(rightEdit),
                       static_cast<QWidget*>(leftBtn), static_cast<QWidget*>(rightBtn),
                       static_cast<QWidget*>(o.ignoreWhitespace), static_cast<QWidget*>(o.ignoreLeadWs),
                       static_cast<QWidget*>(o.ignoreInnerWs), static_cast<QWidget*>(o.ignoreTrailWs),
                       static_cast<QWidget*>(o.ignoreCase), static_cast<QWidget*>(o.compareEol),
                       static_cast<QWidget*>(o.ignoreComments), static_cast<QWidget*>(o.orphansImportant),
                       static_cast<QWidget*>(o.ignoreRegex), static_cast<QWidget*>(o.replacementRules),
                       static_cast<QWidget*>(o.detectMoved), static_cast<QWidget*>(o.structuredFormat),
                       static_cast<QWidget*>(b.minorFilter), static_cast<QWidget*>(o.alignMode),
                       static_cast<QWidget*>(o.neverAlign), static_cast<QWidget*>(o.maxDifferences),
                       static_cast<QWidget*>(o.stopAtMax), static_cast<QWidget*>(b.advanced),
                       static_cast<QWidget*>(b.edit)}) w->setEnabled(!running);
    o.skew->setEnabled(!running && mode != textcompare::AlignMode::Unaligned);
    o.closeness->setEnabled(!running && mode == textcompare::AlignMode::Standard);
    swapAct->setEnabled(!running); recompareAct->setEnabled(!running); cancelAct->setEnabled(running);
    for (QAction* a : {pasteL, pasteR, clipAct, expPatch, appPatch, rulePresetsAct}) if (a) a->setEnabled(!running);
    b.exportBtn->setEnabled(!running && comparisonAvailable);
    if (printAct) printAct->setEnabled(canPrintNow);
    if (pdfAct) pdfAct->setEnabled(canPrintNow);
    prevSec->setEnabled(allowNav); nextSec->setEnabled(allowNav);
    prevDiff->setEnabled(allowNav); nextDiff->setEnabled(allowNav);
    b.diffList->setEnabled(!running && comparisonAvailable && hasDiffs);
    for (int i = 0; i < 4; ++i) filterActs[i]->setEnabled(!running && comparisonAvailable);
    overview->setEnabled(!running && comparisonAvailable && (hasDiffs || !previewLoaded));
    progress->setVisible(running);
    if (rulePresetsBtn) rulePresetsBtn->setEnabled(!running);
    if (encodingBtn) encodingBtn->setEnabled(!running);
}

QWidget* buildMetadataPanel(QWidget* parent, QLabel* leftMeta, QLabel* rightMeta,
                             const QString& leftPath, const QString& rightPath)
{
    auto* panel = new QWidget(parent);
    panel->setObjectName(QStringLiteral("textFileInfoPanel"));
    panel->setMinimumHeight(20);
    auto* lay = new QHBoxLayout(panel);
    lay->setContentsMargins(8, 1, 8, 1);
    lay->setSpacing(12);
    leftMeta->setText(textsessioncodec::fileMetadataText(leftPath));
    rightMeta->setText(textsessioncodec::fileMetadataText(rightPath));
    lay->addWidget(leftMeta, 1);
    lay->addWidget(rightMeta, 1);
    return panel;
}

void populateEditorContextMenu(QWidget* owner, QMenu* menu, bool isRight, int blk, bool canCopySection, const QVector<int>& diffBlocks,
                               const QVector<textcompare::TextDifference>& differences, QAction* alignWithAct, QAction* isolateLinesAct,
                               const std::function<void(int)>& onCopySection, const std::function<void(quint64, bool)>& onJumpMovedPair,
                               const std::function<void(bool)>& onShowFind, const std::function<void()>& onGoToLine)
{
    if (!menu) return;
    int hitIdx = -1;
    for (int i = 0; i < diffBlocks.size(); ++i) { if (diffBlocks.at(i) == blk) { hitIdx = i; break; } }
    if (hitIdx >= 0 && hitIdx < differences.size() && onJumpMovedPair) {
        const auto& md = differences.at(hitIdx);
        if (((!isRight && md.kind == textcompare::LeftOnly) || (isRight && md.kind == textcompare::RightOnly)) && md.moved && md.movedPairLine > 0) {
            const quint64 pl = md.movedPairLine;
            QAction* jumpAct = new QAction(text("跳转到移动配对行（%1 第 %2 行）").arg(isRight ? text("左侧") : text("右侧")).arg(pl), menu);
            QObject::connect(jumpAct, &QAction::triggered, owner, [onJumpMovedPair, pl, isRight]() { onJumpMovedPair(pl, !isRight); });
            if (!menu->actions().isEmpty()) menu->insertAction(menu->actions().first(), jumpAct); else menu->addAction(jumpAct);
        }
    }
    if (canCopySection && hitIdx >= 0) {
        QAction* act = new QAction(isRight ? text("复制到左侧（当前差异段）") : text("复制到右侧（当前差异段）"), menu);
        QObject::connect(act, &QAction::triggered, owner, [onCopySection, hitIdx]() { onCopySection(hitIdx); });
        if (!menu->actions().isEmpty()) { menu->insertAction(menu->actions().first(), act); menu->insertSeparator(menu->actions().at(1)); } else menu->addAction(act);
    }
    menu->addSeparator();
    QAction* findAct = menu->addAction(text("查找"), owner, [onShowFind]() { onShowFind(false); }); findAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+F")));
    QAction* replaceAct = menu->addAction(text("查找并替换"), owner, [onShowFind]() { onShowFind(true); }); replaceAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+H")));
    QAction* gotoAct = menu->addAction(text("跳转到行"), owner, onGoToLine); gotoAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    menu->addSeparator(); menu->addAction(alignWithAct); menu->addAction(isolateLinesAct);
}

} // namespace textcomparewidgets
