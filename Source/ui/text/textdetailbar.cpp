#include "textdetailbar.h"

#include "apptheme_tokens.h"
#include "i18n.h"
#include "segmentedgroup.h"
#include "textrulepresets.h"
#include "textsessioncodec.h"

#include <QButtonGroup>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <functional>

namespace {

constexpr int kMaxDetailChars = 4096;
constexpr int kMaxDetailHexBytes = 2048;
constexpr int kMaxDpProduct = 160000;
constexpr QChar kGapChar(0x00B7);

bool codePointEqualWithOptions(uint a, uint b, const textcompare::TextCompareOptions& opts)
{
    if (opts.ignoreCase) return QChar::toLower(static_cast<char32_t>(a)) == QChar::toLower(static_cast<char32_t>(b));
    return a == b;
}

void appendCodePoint(QString& out, QVector<bool>& diff, QVector<bool>& gap,
                     uint cp, bool isDiff)
{
    const char32_t c32 = static_cast<char32_t>(cp);
    const QString s = QString::fromUcs4(&c32, 1);
    out.append(s);
    for (int k = 0; k < s.size(); ++k) {
        diff.append(isDiff);
        gap.append(false);
    }
}

struct AlignedRowBuild {
    QString displayA;
    QString displayB;
    QVector<bool> diffA;
    QVector<bool> gapA;
    QVector<bool> diffB;
    QVector<bool> gapB;
    int firstDiffCol = -1;
    int activeSegStart = -1;
    int activeSegEnd = -1;
};

void appendSegmentUcs4(QString& outA, QString& outB,
                       QVector<bool>& diffA, QVector<bool>& gapA,
                       QVector<bool>& diffB, QVector<bool>& gapB,
                       const QList<uint>& segA, const QList<uint>& segB,
                       bool isDiff)
{
    const int n = qMax(segA.size(), segB.size());
    for (int k = 0; k < n; ++k) {
        if (k < segA.size()) {
            appendCodePoint(outA, diffA, gapA, segA.at(k), isDiff);
        } else {
            outA.append(kGapChar);
            diffA.append(false);
            gapA.append(true);
        }
        if (k < segB.size()) {
            appendCodePoint(outB, diffB, gapB, segB.at(k), isDiff);
        } else {
            outB.append(kGapChar);
            diffB.append(false);
            gapB.append(true);
        }
    }
}

void appendSegment(QString& outA, QString& outB,
                   QVector<bool>& diffA, QVector<bool>& gapA,
                   QVector<bool>& diffB, QVector<bool>& gapB,
                   const QString& segA, const QString& segB,
                   bool isDiff)
{
    appendSegmentUcs4(outA, outB, diffA, gapA, diffB, gapB,
                      segA.toUcs4(), segB.toUcs4(), isDiff);
}

AlignedRowBuild buildCharAlignedRows(const QString& rawA,
                                     const QString& rawB,
                                     const textcompare::TextCompareOptions& options,
                                     bool minorDiff,
                                     int activeInlineIndex)
{
    AlignedRowBuild b;
    const QString aStr = textsessioncodec::clipDetailLine(rawA, kMaxDetailChars);
    const QString bStr = textsessioncodec::clipDetailLine(rawB, kMaxDetailChars);
    const QList<uint> cpA = aStr.toUcs4();
    const QList<uint> cpB = bStr.toUcs4();

    int prefix = 0;
    const int minLen = qMin(cpA.size(), cpB.size());
    while (prefix < minLen && codePointEqualWithOptions(cpA.at(prefix), cpB.at(prefix), options)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < minLen - prefix
           && codePointEqualWithOptions(cpA.at(cpA.size() - 1 - suffix),
                                        cpB.at(cpB.size() - 1 - suffix), options)) {
        ++suffix;
    }

    const int midLenA = cpA.size() - prefix - suffix;
    const int midLenB = cpB.size() - prefix - suffix;

    const int est = aStr.size() + bStr.size();
    b.displayA.reserve(est);
    b.displayB.reserve(est);
    b.diffA.reserve(est);
    b.gapA.reserve(est);
    b.diffB.reserve(est);
    b.gapB.reserve(est);

    // Prefix (identical)
    for (int i = 0; i < prefix; ++i) {
        appendCodePoint(b.displayA, b.diffA, b.gapA, cpA.at(i), false);
        appendCodePoint(b.displayB, b.diffB, b.gapB, cpB.at(i), false);
    }

    if (midLenA > 0 || midLenB > 0) {
        b.firstDiffCol = b.displayA.size();
        const qint64 prod = static_cast<qint64>(midLenA) * static_cast<qint64>(midLenB);
        if (midLenA > 0 && midLenB > 0 && prod <= kMaxDpProduct) {
            const int cols = midLenB + 1;
            QVector<int> dp((midLenA + 1) * cols, 0);
            for (int i = midLenA - 1; i >= 0; --i) {
                for (int j = midLenB - 1; j >= 0; --j) {
                    const int idx = i * cols + j;
                    if (codePointEqualWithOptions(cpA.at(prefix + i), cpB.at(prefix + j), options)) {
                        dp[idx] = dp[(i + 1) * cols + j + 1] + 1;
                    } else {
                        dp[idx] = qMax(dp[(i + 1) * cols + j], dp[i * cols + j + 1]);
                    }
                }
            }
            int i = 0, j = 0;
            while (i < midLenA || j < midLenB) {
                if (i < midLenA && j < midLenB
                    && codePointEqualWithOptions(cpA.at(prefix + i), cpB.at(prefix + j), options)) {
                    appendCodePoint(b.displayA, b.diffA, b.gapA, cpA.at(prefix + i++), false);
                    appendCodePoint(b.displayB, b.diffB, b.gapB, cpB.at(prefix + j++), false);
                } else {
                    // Collect a contiguous diff run so substitutions align tightly without extra gaps
                    QList<uint> runA, runB;
                    while ((i < midLenA || j < midLenB)
                           && !(i < midLenA && j < midLenB
                                && codePointEqualWithOptions(cpA.at(prefix + i), cpB.at(prefix + j), options))) {
                        if (j >= midLenB || (i < midLenA && dp[(i + 1) * cols + j] >= dp[i * cols + j + 1])) {
                            runA.append(cpA.at(prefix + i++));
                        } else {
                            runB.append(cpB.at(prefix + j++));
                        }
                    }
                    appendSegmentUcs4(b.displayA, b.displayB, b.diffA, b.gapA, b.diffB, b.gapB, runA, runB, true);
                }
            }
        } else {
            QString midA, midB;
            midA.reserve(midLenA);
            midB.reserve(midLenB);
            for (int k = 0; k < midLenA; ++k) {
                const char32_t c32 = static_cast<char32_t>(cpA.at(prefix + k));
                midA.append(QString::fromUcs4(&c32, 1));
            }
            for (int k = 0; k < midLenB; ++k) {
                const char32_t c32 = static_cast<char32_t>(cpB.at(prefix + k));
                midB.append(QString::fromUcs4(&c32, 1));
            }
            const int lenA = midA.size();
            const int lenB = midB.size();
            const auto raw = textcompare::compareInlineText(midA, midB, options);
            const auto inl = minorDiff ? raw : textcompare::filterInlineByUnimportantRules(midA, midB, raw, options.ignorePatterns);
            const int segCount = qMax(inl.rangesA.size(), inl.rangesB.size());
            int curA = 0, curB = 0;
            for (int s = 0; s < segCount; ++s) {
                const int sA = s < inl.rangesA.size() ? inl.rangesA.at(s).start : curA;
                const int lA = s < inl.rangesA.size() ? inl.rangesA.at(s).length : 0;
                const int sB = s < inl.rangesB.size() ? inl.rangesB.at(s).start : curB;
                const int lB = s < inl.rangesB.size() ? inl.rangesB.at(s).length : 0;
                if (sA > curA || sB > curB) {
                    appendSegment(b.displayA, b.displayB, b.diffA, b.gapA, b.diffB, b.gapB,
                                  midA.mid(curA, qMax(0, sA - curA)),
                                  midB.mid(curB, qMax(0, sB - curB)), false);
                }
                if (lA > 0 || lB > 0) {
                    appendSegment(b.displayA, b.displayB, b.diffA, b.gapA, b.diffB, b.gapB,
                                  midA.mid(sA, lA), midB.mid(sB, lB), true);
                }
                curA = qMax(curA, sA + lA);
                curB = qMax(curB, sB + lB);
            }
            if (curA < lenA || curB < lenB) {
                appendSegment(b.displayA, b.displayB, b.diffA, b.gapA, b.diffB, b.gapB,
                              midA.mid(curA), midB.mid(curB), false);
            }
        }
    }

    // Suffix (identical)
    const int sufStartA = cpA.size() - suffix;
    const int sufStartB = cpB.size() - suffix;
    for (int i = 0; i < suffix; ++i) {
        appendCodePoint(b.displayA, b.diffA, b.gapA, cpA.at(sufStartA + i), false);
        appendCodePoint(b.displayB, b.diffB, b.gapB, cpB.at(sufStartB + i), false);
    }

    // Track active diff segment column span for bold/underline + auto-scroll
    if (activeInlineIndex >= 0) {
        int segIdx = -1;
        bool inSeg = false;
        const int n = b.displayA.size();
        for (int i = 0; i < n; ++i) {
            const bool isDiff = b.diffA.at(i) || b.diffB.at(i) || b.gapA.at(i) || b.gapB.at(i);
            if (isDiff && !inSeg) {
                inSeg = true;
                ++segIdx;
                if (segIdx == activeInlineIndex) b.activeSegStart = i;
            } else if (!isDiff && inSeg) {
                inSeg = false;
                if (segIdx == activeInlineIndex) { b.activeSegEnd = i; break; }
            }
        }
        if (inSeg && segIdx == activeInlineIndex) b.activeSegEnd = n;
    }
    return b;
}

AlignedRowBuild buildHexAlignedRows(const QString& rawA, const QString& rawB)
{
    AlignedRowBuild b;
    const QByteArray fullA = rawA.toUtf8();
    const QByteArray fullB = rawB.toUtf8();
    const QByteArray a = fullA.left(kMaxDetailHexBytes);
    const QByteArray bArr = fullB.left(kMaxDetailHexBytes);

    const auto appendByte = [](QString& out, QVector<bool>& diff, QVector<bool>& gap,
                               int byteVal, bool isDiff, bool isGap, bool addSpace) {
        if (isGap) {
            out.append(kGapChar);
            out.append(kGapChar);
            diff.append(false); diff.append(false);
            gap.append(true); gap.append(true);
        } else {
            static const char kHex[] = "0123456789ABCDEF";
            out.append(QLatin1Char(kHex[(byteVal >> 4) & 0xF]));
            out.append(QLatin1Char(kHex[byteVal & 0xF]));
            diff.append(isDiff); diff.append(isDiff);
            gap.append(false); gap.append(false);
        }
        if (addSpace) {
            out.append(QLatin1Char(' '));
            diff.append(false);
            gap.append(isGap);
        }
    };

    const int n = qMax(a.size(), bArr.size());
    b.displayA.reserve(n * 3);
    b.displayB.reserve(n * 3);
    b.diffA.reserve(n * 3);
    b.gapA.reserve(n * 3);
    b.diffB.reserve(n * 3);
    b.gapB.reserve(n * 3);

    for (int i = 0; i < n; ++i) {
        const bool hasA = i < a.size();
        const bool hasB = i < bArr.size();
        const int vA = hasA ? static_cast<unsigned char>(a.at(i)) : -1;
        const int vB = hasB ? static_cast<unsigned char>(bArr.at(i)) : -1;
        const bool isDiff = (!hasA || !hasB || vA != vB);
        if (isDiff && b.firstDiffCol < 0) b.firstDiffCol = b.displayA.size();
        const bool sp = (i + 1 < n);
        appendByte(b.displayA, b.diffA, b.gapA, vA, isDiff && hasA, !hasA, sp);
        appendByte(b.displayB, b.diffB, b.gapB, vB, isDiff && hasB, !hasB, sp);
    }
    if (fullA.size() > kMaxDetailHexBytes) {
        const QString tail = i18n::tr(" …(+%1B)").arg(fullA.size() - kMaxDetailHexBytes);
        b.displayA.append(tail);
        for (int i = 0; i < tail.size(); ++i) { b.diffA.append(false); b.gapA.append(true); }
    }
    if (fullB.size() > kMaxDetailHexBytes) {
        const QString tail = i18n::tr(" …(+%1B)").arg(fullB.size() - kMaxDetailHexBytes);
        b.displayB.append(tail);
        for (int i = 0; i < tail.size(); ++i) { b.diffB.append(false); b.gapB.append(true); }
    }
    return b;
}

} // namespace

class TextDetailBar::RowEdit final : public QPlainTextEdit {
public:
    explicit RowEdit(const QString& objName, QWidget* parent)
        : QPlainTextEdit(parent)
    {
        setObjectName(objName);
        setReadOnly(true);
        setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setFrameShape(QFrame::NoFrame);
        setProperty("flushViewport", true);
        setProperty("textDetailRow", true);
        setFont(apptheme::monoFont(9));
        const int rowH = qMax(24, fontMetrics().height() + 8);
        setFixedHeight(rowH);
        document()->setDocumentMargin(2);
    }

    void setGapMask(QVector<bool> mask) { gapMask_ = std::move(mask); }
    void setWheelTarget(QScrollBar* bar) { wheelTarget_ = bar; }
    void setMetricsCallback(std::function<void()> cb) { onFontChanged_ = std::move(cb); }

protected:
    void changeEvent(QEvent* event) override
    {
        QPlainTextEdit::changeEvent(event);
        if (event && event->type() == QEvent::FontChange && onFontChanged_) {
            onFontChanged_();
        }
    }
    void wheelEvent(QWheelEvent* event) override
    {
        if (wheelTarget_ && wheelTarget_->maximum() > wheelTarget_->minimum() && event) {
            const int deltaPx = event->pixelDelta().x() != 0
                ? event->pixelDelta().x()
                : (event->pixelDelta().y() != 0
                       ? event->pixelDelta().y()
                       : (event->angleDelta().x() != 0 ? event->angleDelta().x() / 2 : event->angleDelta().y() / 2));
            if (deltaPx != 0) {
                wheelTarget_->setValue(qBound(wheelTarget_->minimum(),
                                              wheelTarget_->value() - deltaPx,
                                              wheelTarget_->maximum()));
                event->accept();
                return;
            }
        }
        QPlainTextEdit::wheelEvent(event);
    }

    QMimeData* createMimeDataFromSelection() const override
    {
        const QTextCursor c = textCursor();
        if (!c.hasSelection() || gapMask_.isEmpty()) {
            return QPlainTextEdit::createMimeDataFromSelection();
        }
        const int s = c.selectionStart();
        const int e = c.selectionEnd();
        const QString full = toPlainText();
        QString cleaned;
        cleaned.reserve(qMax(0, e - s));
        for (int i = s; i < e && i < full.size(); ++i) {
            if (i >= 0 && i < gapMask_.size() && gapMask_.at(i)) continue;
            cleaned.append(full.at(i));
        }
        auto* mime = new QMimeData;
        mime->setText(cleaned);
        return mime;
    }

private:
    QVector<bool> gapMask_;
    QScrollBar* wheelTarget_ = nullptr;
    std::function<void()> onFontChanged_;
};

TextDetailBar::TextDetailBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("textDetailBar"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Compact row helper
    const QFont mono = apptheme::monoFont(9);
    const int initRowH = qMax(24, QFontMetrics(mono).height() + 8);
    const auto makeRow = [&](const QString& badgeObj, const QString& badgeText,
                             const QString& editObj, QLabel** badgeOut, RowEdit** editOut) {
        auto* row = new QWidget(this);
        row->setFixedHeight(initRowH);
        auto* lay = new QHBoxLayout(row);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(0);
        auto* badge = new QLabel(badgeText, row);
        badge->setObjectName(badgeObj);
        badge->setProperty("textDetailBadge", true);
        badge->setFont(mono);
        badge->setMinimumWidth(56);
        badge->setFixedHeight(initRowH);
        badge->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto* ed = new RowEdit(editObj, row);
        ed->setMetricsCallback([this]() { updateRowMetrics(); });
        lay->addWidget(badge);
        lay->addWidget(ed, 1);
        *badgeOut = badge;
        *editOut = ed;
        return row;
    };

    movedBadge_ = new QLabel(this);
    movedBadge_->setObjectName(QStringLiteral("textDetailMovedBadge"));
    movedBadge_->setProperty("role", QStringLiteral("keyCap"));
    movedBadge_->hide();

    rowA_ = makeRow(QStringLiteral("textDetailLeftBadge"), QStringLiteral("A -"),
                    QStringLiteral("textDetailLeftEdit"), &leftBadge_, &leftEdit_);
    rowB_ = makeRow(QStringLiteral("textDetailRightBadge"), QStringLiteral("B -"),
                    QStringLiteral("textDetailRightEdit"), &rightBadge_, &rightEdit_);

    hScroll_ = new QScrollBar(Qt::Horizontal, this);
    hScroll_->setObjectName(QStringLiteral("textDetailHScroll"));
    hScroll_->setFixedHeight(12);
    hScroll_->setRange(0, 0);
    leftEdit_->setWheelTarget(hScroll_);
    rightEdit_->setWheelTarget(hScroll_);

    alignBtn_ = new QToolButton(this);
    alignBtn_->setObjectName(QStringLiteral("textDetailAlignModeButton"));
    alignBtn_->setText(i18n::tr("字符对齐"));
    alignBtn_->setCheckable(true);
    alignBtn_->setChecked(true);
    alignBtn_->setAutoRaise(true);
    alignBtn_->setMinimumHeight(22);
    alignBtn_->setToolTip(i18n::tr("逐字符上下精确对齐高亮显示当前差异行"));

    hexBtn_ = new QToolButton(this);
    hexBtn_->setObjectName(QStringLiteral("textDetailHexModeButton"));
    hexBtn_->setText(QStringLiteral("UTF-8 Hex"));
    hexBtn_->setCheckable(true);
    hexBtn_->setAutoRaise(true);
    hexBtn_->setMinimumHeight(22);
    hexBtn_->setToolTip(i18n::tr("按 UTF-8 字节逐字节对照显示当前差异行"));

    auto* modeGrp = new QButtonGroup(this);
    modeGrp->setExclusive(true);
    modeGrp->addButton(alignBtn_);
    modeGrp->addButton(hexBtn_);

    connect(alignBtn_, &QToolButton::clicked, this, [this]() { setMode(Mode::CharAligned); });
    connect(hexBtn_, &QToolButton::clicked, this, [this]() { setMode(Mode::Utf8Hex); });

    // Bi-directional horizontal scroll synchronization between shared scrollbar and both rows
    connect(hScroll_, &QScrollBar::valueChanged, this, &TextDetailBar::syncHorizontalValue);
    connect(leftEdit_->horizontalScrollBar(), &QScrollBar::valueChanged, this, &TextDetailBar::syncHorizontalValue);
    connect(rightEdit_->horizontalScrollBar(), &QScrollBar::valueChanged, this, &TextDetailBar::syncHorizontalValue);
    connect(leftEdit_->horizontalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int) { syncScrollRange(); });
    connect(rightEdit_->horizontalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int) { syncScrollRange(); });

    root->addWidget(rowA_);
    root->addWidget(rowB_);
    root->addWidget(hScroll_);
    updateRowMetrics();
}

void TextDetailBar::setMode(Mode mode)
{
    if (mode_ == mode) return;
    mode_ = mode;
    {
        const QSignalBlocker b1(alignBtn_);
        const QSignalBlocker b2(hexBtn_);
        alignBtn_->setChecked(mode_ == Mode::CharAligned);
        hexBtn_->setChecked(mode_ == Mode::Utf8Hex);
    }
    if (hasData_) {
        setLinePair(lastLineA_, lastLineB_, lastTextA_, lastTextB_,
                    lastOptions_, lastMinor_, lastActiveInlineIndex_, lastMovedTag_);
    }
    emit modeChanged(mode_);
}

TextDetailBar::Mode TextDetailBar::mode() const { return mode_; }
QPlainTextEdit* TextDetailBar::leftEditor() const { return leftEdit_; }
QPlainTextEdit* TextDetailBar::rightEditor() const { return rightEdit_; }
QScrollBar* TextDetailBar::horizontalScrollBar() const { return hScroll_; }
QToolButton* TextDetailBar::alignModeButton() const { return alignBtn_; }
QToolButton* TextDetailBar::hexModeButton() const { return hexBtn_; }
QLabel* TextDetailBar::movedBadge() const { return movedBadge_; }

void TextDetailBar::clearDetails()
{
    hasData_ = false;
    if (movedBadge_) movedBadge_->hide();
    leftBadge_->setText(QStringLiteral("A -"));
    rightBadge_->setText(QStringLiteral("B -"));
    leftEdit_->setGapMask({});
    rightEdit_->setGapMask({});
    leftEdit_->clear();
    rightEdit_->clear();
    leftEdit_->setExtraSelections({});
    rightEdit_->setExtraSelections({});
    syncScrollRange();
}

void TextDetailBar::setLinePair(quint64 lineA,
                                quint64 lineB,
                                const QString& textA,
                                const QString& textB,
                                const textcompare::TextCompareOptions& options,
                                bool minorDiff,
                                int activeInlineIndex,
                                const QString& movedTag)
{
    hasData_ = true;
    lastLineA_ = lineA;
    lastLineB_ = lineB;
    lastTextA_ = textA;
    lastTextB_ = textB;
    lastOptions_ = options;
    lastMinor_ = minorDiff;
    lastActiveInlineIndex_ = activeInlineIndex;
    lastMovedTag_ = movedTag;

    leftBadge_->setText(QStringLiteral("A %1").arg(textsessioncodec::lineText(lineA)));
    rightBadge_->setText(QStringLiteral("B %1").arg(textsessioncodec::lineText(lineB)));
    leftBadge_->setToolTip(movedTag.isEmpty() ? i18n::tr("左侧第 %1 行").arg(textsessioncodec::lineText(lineA)) : movedTag);
    rightBadge_->setToolTip(movedTag.isEmpty() ? i18n::tr("右侧第 %1 行").arg(textsessioncodec::lineText(lineB)) : movedTag);
    if (movedBadge_) {
        movedBadge_->setText(movedTag);
        movedBadge_->setVisible(!movedTag.isEmpty());
    }

    const bool missingA = (lineA == 0);
    const bool missingB = (lineB == 0);
    AlignedRowBuild built;

    if (missingA && missingB) {
        built.displayA = i18n::tr("<缺失>");
        built.displayB = i18n::tr("<缺失>");
    } else if (mode_ == Mode::Utf8Hex) {
        if (missingA) {
            built = buildHexAlignedRows(QString(), textB);
            built.displayA = i18n::tr("<缺失>");
            built.diffA.fill(false, built.displayA.size());
            built.gapA.fill(false, built.displayA.size());
        } else if (missingB) {
            built = buildHexAlignedRows(textA, QString());
            built.displayB = i18n::tr("<缺失>");
            built.diffB.fill(false, built.displayB.size());
            built.gapB.fill(false, built.displayB.size());
        } else {
            built = buildHexAlignedRows(textA, textB);
        }
    } else {
        if (missingA) {
            built.displayA = i18n::tr("<缺失>");
            built.displayB = textsessioncodec::clipDetailLine(textB, kMaxDetailChars);
            built.diffA.fill(false, built.displayA.size());
            built.gapA.fill(false, built.displayA.size());
            built.diffB.fill(true, built.displayB.size());
            built.gapB.fill(false, built.displayB.size());
            built.firstDiffCol = 0;
        } else if (missingB) {
            built.displayA = textsessioncodec::clipDetailLine(textA, kMaxDetailChars);
            built.displayB = i18n::tr("<缺失>");
            built.diffA.fill(true, built.displayA.size());
            built.gapA.fill(false, built.displayA.size());
            built.diffB.fill(false, built.displayB.size());
            built.gapB.fill(false, built.displayB.size());
            built.firstDiffCol = 0;
        } else {
            built = buildCharAlignedRows(textA, textB, options, minorDiff, activeInlineIndex);
        }
    }

    syncingScroll_ = true;
    leftEdit_->setPlainText(built.displayA);
    rightEdit_->setPlainText(built.displayB);
    leftEdit_->setGapMask(built.gapA);
    rightEdit_->setGapMask(built.gapB);
    syncingScroll_ = false;

    applyHighlights(built.diffA, built.gapA, built.diffB, built.gapB,
                    missingA, missingB, built.activeSegStart, built.activeSegEnd);
    syncScrollRange();

    const int focusCol = built.activeSegStart >= 0 ? built.activeSegStart : built.firstDiffCol;
    if (focusCol >= 0) {
        scrollToColumn(focusCol);
    } else {
        syncHorizontalValue(0);
    }
}

void TextDetailBar::updateRowMetrics()
{
    if (!leftEdit_ || !rightEdit_) return;
    const QFont f = leftEdit_->font();
    const int rowH = qMax(24, QFontMetrics(f).height() + 8);
    if (rowA_) rowA_->setFixedHeight(rowH);
    if (rowB_) rowB_->setFixedHeight(rowH);
    if (leftBadge_) {
        leftBadge_->setFont(f);
        leftBadge_->setFixedHeight(rowH);
        leftBadge_->setMinimumWidth(qMax(56, QFontMetrics(f).horizontalAdvance(QStringLiteral("A 999999")) + 10));
    }
    if (rightBadge_) {
        rightBadge_->setFont(f);
        rightBadge_->setFixedHeight(rowH);
        rightBadge_->setMinimumWidth(qMax(56, QFontMetrics(f).horizontalAdvance(QStringLiteral("B 999999")) + 10));
    }
    leftEdit_->setFixedHeight(rowH);
    rightEdit_->setFixedHeight(rowH);
    const int btnH = qMax(22, fontMetrics().height() + 6);
    if (alignBtn_) alignBtn_->setMinimumHeight(btnH);
    if (hexBtn_) hexBtn_->setMinimumHeight(btnH);
    updateGeometry();
}

void TextDetailBar::refreshTheme()
{
    updateRowMetrics();
    if (hasData_) {
        setLinePair(lastLineA_, lastLineB_, lastTextA_, lastTextB_,
                    lastOptions_, lastMinor_, lastActiveInlineIndex_, lastMovedTag_);
    }
}

void TextDetailBar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (!event) return;
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        refreshTheme();
    } else if (event->type() == QEvent::FontChange) {
        updateRowMetrics();
    }
}

void TextDetailBar::syncScrollRange()
{
    if (!hScroll_ || !leftEdit_ || !rightEdit_) return;
    const int maxL = leftEdit_->horizontalScrollBar()->maximum();
    const int maxR = rightEdit_->horizontalScrollBar()->maximum();
    const int maxVal = qMax(maxL, maxR);
    const int page = qMax(leftEdit_->horizontalScrollBar()->pageStep(),
                          rightEdit_->horizontalScrollBar()->pageStep());
    const QSignalBlocker b(hScroll_);
    hScroll_->setRange(0, maxVal);
    hScroll_->setPageStep(qMax(1, page));
    hScroll_->setVisible(maxVal > 0);
}

void TextDetailBar::syncHorizontalValue(int value)
{
    if (syncingScroll_) return;
    syncingScroll_ = true;
    const int clamped = qMax(0, value);
    if (hScroll_) hScroll_->setValue(qBound(hScroll_->minimum(), clamped, hScroll_->maximum()));
    if (leftEdit_) {
        QScrollBar* lb = leftEdit_->horizontalScrollBar();
        lb->setValue(qBound(lb->minimum(), clamped, lb->maximum()));
    }
    if (rightEdit_) {
        QScrollBar* rb = rightEdit_->horizontalScrollBar();
        rb->setValue(qBound(rb->minimum(), clamped, rb->maximum()));
    }
    syncingScroll_ = false;
}

void TextDetailBar::scrollToColumn(int charCol)
{
    if (charCol <= 0 || !leftEdit_ || !hScroll_) return;
    const int charW = qMax(1, leftEdit_->fontMetrics().horizontalAdvance(QLatin1Char('M')));
    const int targetPx = qMax(0, charCol * charW - qMax(40, leftEdit_->viewport()->width() / 4));
    syncHorizontalValue(targetPx);
}

void TextDetailBar::applyHighlights(const QVector<bool>& diffA,
                                    const QVector<bool>& gapA,
                                    const QVector<bool>& diffB,
                                    const QVector<bool>& gapB,
                                    bool missingA,
                                    bool missingB,
                                    int activeSegmentStart,
                                    int activeSegmentEnd)
{
    const bool dark = apptheme::isDarkPalette(this);
    const apptheme::Tokens tk = apptheme::tokens(dark);

    QTextCharFormat redFmt;
    redFmt.setBackground(apptheme::blendOver(
        QColor(tk.danger.red(), tk.danger.green(), tk.danger.blue(), dark ? 86 : 48), tk.surface));
    redFmt.setForeground(tk.dangerText);

    QTextCharFormat blueFmt;
    blueFmt.setBackground(apptheme::blendOver(
        QColor(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 84 : 44), tk.surface));
    blueFmt.setForeground(dark ? tk.accentHover : tk.accentFill);

    QTextCharFormat gapFmt;
    gapFmt.setForeground(tk.textDisabled);
    gapFmt.setBackground(tk.sunken);

    QTextCharFormat missingFmt;
    missingFmt.setForeground(tk.textMuted);
    missingFmt.setFontItalic(true);

    const auto buildSels = [&](QPlainTextEdit* ed,
                               const QVector<bool>& diffMask,
                               const QVector<bool>& gapMask,
                               const QTextCharFormat& diffFmt,
                               bool missing) {
        QList<QTextEdit::ExtraSelection> sels;
        const QTextBlock blk = ed->document()->firstBlock();
        if (!blk.isValid()) return sels;
        const int len = blk.text().size();
        if (missing) {
            QTextEdit::ExtraSelection s;
            s.cursor = QTextCursor(blk);
            s.cursor.setPosition(blk.position());
            s.cursor.setPosition(blk.position() + len, QTextCursor::KeepAnchor);
            s.format = missingFmt;
            sels.append(s);
            return sels;
        }
        const auto emitRuns = [&](const QVector<bool>& mask, const QTextCharFormat& fmt, bool checkActive) {
            int i = 0;
            const int n = qMin(len, mask.size());
            while (i < n) {
                if (!mask.at(i)) { ++i; continue; }
                const int start = i;
                while (i < n && mask.at(i)) ++i;
                QTextEdit::ExtraSelection s;
                s.cursor = QTextCursor(blk);
                s.cursor.setPosition(blk.position() + start);
                s.cursor.setPosition(blk.position() + i, QTextCursor::KeepAnchor);
                s.format = fmt;
                if (checkActive && activeSegmentStart >= 0 && activeSegmentEnd > activeSegmentStart
                    && start < activeSegmentEnd && i > activeSegmentStart) {
                    s.format.setFontUnderline(true);
                    s.format.setFontWeight(QFont::Bold);
                }
                sels.append(s);
            }
        };
        emitRuns(diffMask, diffFmt, true);
        emitRuns(gapMask, gapFmt, false);
        return sels;
    };

    leftEdit_->setExtraSelections(buildSels(leftEdit_, diffA, gapA, redFmt, missingA));
    rightEdit_->setExtraSelections(buildSels(rightEdit_, diffB, gapB, blueFmt, missingB));
}
