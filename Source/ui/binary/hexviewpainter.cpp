#include "hexviewpainter.h"
#include "hexviewwidget.h"
#include "hexviewwidget_internal.h"
#include "apptheme.h"

#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QGlyphRun>
#include <QPainter>
#include <QPointF>
#include <QRawFont>
#include <QScrollBar>
#include <QVector>

#include <algorithm>
#include <array>
#include <limits>

using namespace hexview_detail;

namespace {

constexpr int kOtherCacheBytes = 64 * 1024;
constexpr int kOtherCacheMask = ~0xFFF;

struct PaintPalette {
    QColor textColor;
    QColor mutedTextColor;
    QColor editBg;
    QColor searchBg;
    QColor diffBg;
    QColor currentDiffBg;
    QColor currentFocusBg;
    QColor missingBg;
    QColor gapBg;
    QColor diffFg;
    QColor hiFg;
    QColor selectBorder;
    QColor focusEdge;
    QColor multiSelBg;
    QColor bookmarkColor;
};

struct CellState {
    bool hasByte = false;
    bool isVirtualGap = false;
    bool different = false;
    bool current = false;
    bool search = false;
    bool edited = false;
    bool selected = false;
    bool multiSelected = false;
    bool isCursor = false;
    bool isBookmarked = false;
    bool showPendingNibble = false;
    int pendingNibble = -1;
    bool asciiColumnActive = false;
    unsigned char value = 0;
};

struct SlotInfo {
    bool inRange = false;
    bool ownGap = true;
    bool peerGap = true;
    quint64 ownLogical = 0;
    quint64 peerLogical = 0;
};

enum ColorBucket : int {
    BucketText = 0,
    BucketDiff = 1,
    BucketHighlight = 2,
    BucketMuted = 3,
    BucketPending = 4,
    BucketBookmark = 5,
    BucketCount = 6
};

struct GlyphBucket {
    QList<quint32> glyphs;
    QList<QPointF> positions;
};

constexpr char kHexChars[] = "0123456789ABCDEF";

bool hasBookmarkAt(const QVector<quint64>& bookmarks, quint64 logicalOffset)
{
    return std::binary_search(bookmarks.constBegin(), bookmarks.constEnd(), logicalOffset);
}

const QString& hexByteLookup(unsigned char v)
{
    static const QVector<QString> kTable = []() {
        QVector<QString> t;
        t.reserve(256);
        for (int i = 0; i < 256; ++i) {
            QChar chars[2] = {QLatin1Char(kHexChars[(i >> 4) & 0xF]),
                              QLatin1Char(kHexChars[i & 0xF])};
            t.append(QString(chars, 2));
        }
        return t;
    }();
    return kTable.at(v);
}

QColor resolveCellBg(const CellState& cell, const PaintPalette& pal)
{
    if (cell.showPendingNibble) return pal.editBg;
    if (cell.isVirtualGap) return pal.gapBg;
    if (!cell.hasByte) return cell.different ? pal.missingBg : QColor();
    if (cell.selected && cell.multiSelected) return pal.multiSelBg;
    if (cell.edited) return pal.editBg;
    if (cell.search) return pal.searchBg;
    if (cell.current && cell.different) return pal.currentDiffBg;
    if (cell.different) return pal.diffBg;
    if (cell.current) return pal.currentFocusBg;
    return QColor();
}

void paintRowBackgroundRuns(QPainter& painter,
                            int rowY,
                            int lineHeight,
                            int charWidth,
                            int hexX,
                            int bytePitch,
                            int groupGap,
                            int asciiX,
                            bool showAsciiColumn,
                            bool hasCurrentRange,
                            const QVector<CellState>& rowCells,
                            const PaintPalette& pal)
{
    const int n = rowCells.size();
    // 1. Merged contiguous hex background runs (split across the 8-byte group gap if present).
    int col = 0;
    while (col < n) {
        const QColor bg = resolveCellBg(rowCells.at(col), pal);
        if (!bg.isValid()) {
            ++col;
            continue;
        }
        const int runStart = col;
        const int halfLimit = (col < 8 && groupGap > 0) ? qMin(8, n) : n;
        ++col;
        while (col < halfLimit && resolveCellBg(rowCells.at(col), pal) == bg) {
            ++col;
        }
        const int gap = runStart >= 8 ? groupGap : 0;
        const int x0 = hexX + runStart * bytePitch + gap - 1;
        const int x1 = hexX + (col - 1) * bytePitch + gap + 2 * charWidth + 1;
        painter.fillRect(QRect(x0, rowY, x1 - x0, lineHeight), bg);
    }

    // 2. Merged contiguous ASCII background runs.
    if (showAsciiColumn) {
        col = 0;
        while (col < n) {
            const QColor bg = resolveCellBg(rowCells.at(col), pal);
            if (!bg.isValid()) {
                ++col;
                continue;
            }
            const int runStart = col;
            ++col;
            while (col < n && resolveCellBg(rowCells.at(col), pal) == bg) {
                ++col;
            }
            painter.fillRect(QRect(asciiX + runStart * charWidth, rowY,
                                   (col - runStart) * charWidth, lineHeight), bg);
        }
    }

    // 3. Focus edges for current-diff cells.
    if (hasCurrentRange) {
        painter.setPen(pal.focusEdge);
        for (int i = 0; i < n; ++i) {
            const CellState& c = rowCells.at(i);
            if (!c.hasByte || !c.current) continue;
            const int gap = i >= 8 ? groupGap : 0;
            const int cellX = hexX + i * bytePitch + gap;
            const QRect hr(cellX - 1, rowY, 2 * charWidth + 2, lineHeight);
            painter.drawLine(hr.topLeft(), hr.topRight());
            painter.drawLine(hr.bottomLeft(), hr.bottomRight());
            if (showAsciiColumn) {
                const QRect ar(asciiX + i * charWidth, rowY, charWidth, lineHeight);
                painter.drawLine(ar.topLeft(), ar.topRight());
                painter.drawLine(ar.bottomLeft(), ar.bottomRight());
            }
        }
    }
}

void paintHexAndAsciiFallback(QPainter& painter,
                              int rowY,
                              int lineHeight,
                              int charWidth,
                              int hexCellX,
                              int asciiCellX,
                              bool showAsciiColumn,
                              const CellState& cell,
                              const PaintPalette& pal)
{
    static const QString kGapToken = QString::fromUtf8("··");
    static const QString kMissingToken = QStringLiteral("--");

    const QRect tokenRect(hexCellX - 1, rowY, 2 * charWidth + 2, lineHeight);
    const bool highlighted = cell.hasByte
        && (cell.edited || cell.search || cell.current || cell.different);
    const QColor fg = cell.hasByte
        ? (cell.different ? pal.diffFg : (highlighted ? pal.hiFg : pal.textColor))
        : pal.mutedTextColor;

    painter.setPen(cell.showPendingNibble ? pal.selectBorder : fg);
    if (cell.showPendingNibble) {
        const QString pending = hexByteLookup(static_cast<unsigned char>(cell.pendingNibble & 0xF)).right(1)
            + QLatin1Char('_');
        painter.drawText(QRect(hexCellX, rowY, 2 * charWidth, lineHeight),
                         Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                         pending);
    } else {
        const QString& token = cell.hasByte
            ? hexByteLookup(cell.value)
            : (cell.isVirtualGap ? kGapToken : kMissingToken);
        painter.drawText(QRect(hexCellX, rowY, 2 * charWidth, lineHeight),
                         Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                         token);
    }

    if (cell.hasByte && cell.isBookmarked) {
        painter.fillRect(QRect(tokenRect.left() + 1, tokenRect.bottom() - 2,
                               tokenRect.width() - 2, 2),
                         pal.bookmarkColor);
    }
    if (cell.isCursor) {
        painter.setPen(QPen(pal.selectBorder, cell.asciiColumnActive ? 1 : 2));
        painter.drawRect(tokenRect.adjusted(0, 0, -1, -1));
    }

    if (showAsciiColumn) {
        const QRect asciiRect(asciiCellX, rowY, charWidth, lineHeight);
        painter.setPen(fg);
        const QChar ascii = cell.hasByte
            ? ((cell.value >= 32 && cell.value <= 126) ? QChar(static_cast<char>(cell.value))
                                                       : QLatin1Char('.'))
            : (cell.isVirtualGap ? QChar(0x00B7) : QLatin1Char(' '));
        painter.drawText(asciiRect,
                         Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                         QString(ascii));
        if (cell.isCursor) {
            painter.setPen(QPen(pal.selectBorder, cell.asciiColumnActive ? 2 : 1));
            painter.drawRect(asciiRect.adjusted(0, 0, -1, -1));
        }
    }
}

} // namespace

struct HexPainterCache {
    bool metricsValid = false;
    QFont font;
    int fontDpi = 96;
    int charWidth = 8;
    int lineHeight = 18;
    int headerH = 20;
    int ascent = 12;
    int descent = 3;

    bool glyphsValid = false;
    QRawFont rawFont;
    std::array<quint32, 128> asciiGlyph{};
    std::array<qreal, 128> asciiAdvance{};
    quint32 dotGlyph = 0;
    qreal dotAdvance = 0.0;
    quint32 bookmarkGlyph = 0;
    qreal bookmarkAdvance = 0.0;

    QVector<CellState> rowCells;
    QVector<SlotInfo> rowSlots;
    std::array<GlyphBucket, BucketCount> buckets;

    QByteArray otherReadCache;
    qint64 otherReadCachePos = -1;

    void ensureMetrics(const QFont& f)
    {
        if (metricsValid && font == f) {
            return;
        }
        font = f;
        const QFontMetrics metrics(f);
        fontDpi = metrics.fontDpi();
        charWidth = hexCellStep(f);
        lineHeight = hexLineHeight(metrics);
        headerH = hexHeaderHeight(metrics);
        ascent = metrics.ascent();
        descent = metrics.descent();
        metricsValid = true;

        glyphsValid = false;
        asciiGlyph.fill(0);
        asciiAdvance.fill(0.0);
        dotGlyph = 0;
        dotAdvance = 0.0;
        bookmarkGlyph = 0;
        bookmarkAdvance = 0.0;

        rawFont = QRawFont::fromFont(f);
        if (!rawFont.isValid()) {
            return;
        }
        QList<quint32> allGlyphs;
        allGlyphs.reserve(98);
        QList<int> charIndices;
        charIndices.reserve(98);

        for (int ch = 32; ch <= 126; ++ch) {
            const QList<quint32> ids = rawFont.glyphIndexesForString(QString(QChar(ch)));
            if (ids.size() == 1 && ids.at(0) != 0) {
                asciiGlyph[static_cast<size_t>(ch)] = ids.at(0);
                allGlyphs.append(ids.at(0));
                charIndices.append(ch);
            }
        }
        const QList<quint32> dotIds = rawFont.glyphIndexesForString(QString(QChar(0x00B7)));
        if (dotIds.size() == 1 && dotIds.at(0) != 0) {
            dotGlyph = dotIds.at(0);
            allGlyphs.append(dotGlyph);
            charIndices.append(-1);
        }
        const QList<quint32> bmIds = rawFont.glyphIndexesForString(QString(QChar(0x25C6)));
        if (bmIds.size() == 1 && bmIds.at(0) != 0) {
            bookmarkGlyph = bmIds.at(0);
            allGlyphs.append(bookmarkGlyph);
            charIndices.append(-2);
        }

        const QList<QPointF> advances = rawFont.advancesForGlyphIndexes(allGlyphs);
        if (advances.size() == allGlyphs.size()) {
            for (int i = 0; i < charIndices.size(); ++i) {
                const int tag = charIndices.at(i);
                const qreal adv = advances.at(i).x();
                if (tag >= 0) {
                    asciiAdvance[static_cast<size_t>(tag)] = adv;
                } else if (tag == -1) {
                    dotAdvance = adv;
                } else if (tag == -2) {
                    bookmarkAdvance = adv;
                }
            }
        }

        bool requiredOk = true;
        for (int i = 0; i < 16; ++i) {
            if (asciiGlyph[static_cast<size_t>(kHexChars[i])] == 0) {
                requiredOk = false;
                break;
            }
        }
        if (asciiGlyph[static_cast<size_t>('-')] == 0
            || asciiGlyph[static_cast<size_t>('.')] == 0
            || asciiGlyph[static_cast<size_t>('_')] == 0) {
            requiredOk = false;
        }
        glyphsValid = requiredOk;
    }

    inline void appendGlyph(int bucket, quint32 gid, qreal x, qreal y)
    {
        buckets[static_cast<size_t>(bucket)].glyphs.append(gid);
        buckets[static_cast<size_t>(bucket)].positions.append(QPointF(x, y));
    }
};

void HexPainterCacheDeleter::operator()(HexPainterCache* ptr) const noexcept
{
    delete ptr;
}

HexPainterCachePtr HexViewPainter::createCache()
{
    return HexPainterCachePtr(new HexPainterCache());
}

void HexViewPainter::invalidateMetrics(HexPainterCache* cache)
{
    if (cache) {
        cache->metricsValid = false;
    }
}

void HexViewPainter::invalidateReadCache(HexPainterCache* cache)
{
    if (cache) {
        cache->otherReadCache.clear();
        cache->otherReadCachePos = -1;
    }
}

QByteArray HexViewPainter::readOtherCached(HexPainterCache* cache,
                                           QFile* device,
                                           quint64 offset,
                                           int length)
{
    if (!device || !device->isOpen() || length <= 0
        || offset > static_cast<quint64>((std::numeric_limits<qint64>::max)())) {
        return QByteArray();
    }
    const qint64 pos = static_cast<qint64>(offset);
    if (cache && cache->otherReadCachePos >= 0
        && pos >= cache->otherReadCachePos
        && (pos + length) <= (cache->otherReadCachePos + cache->otherReadCache.size())) {
        return cache->otherReadCache.mid(static_cast<qsizetype>(pos - cache->otherReadCachePos),
                                         length);
    }
    if (!cache || length >= kOtherCacheBytes) {
        if (!device->seek(pos)) {
            return QByteArray();
        }
        return device->read(length);
    }
    const qint64 pageStart = pos & static_cast<qint64>(kOtherCacheMask);
    const qint64 fetchLen = (std::max)(static_cast<qint64>(kOtherCacheBytes),
                                       (pos - pageStart) + static_cast<qint64>(length));
    if (!device->seek(pageStart)) {
        return QByteArray();
    }
    cache->otherReadCache = device->read(fetchLen);
    cache->otherReadCachePos = pageStart;
    if (pos < cache->otherReadCachePos
        || pos >= cache->otherReadCachePos + cache->otherReadCache.size()) {
        return QByteArray();
    }
    const qint64 avail = (cache->otherReadCachePos + cache->otherReadCache.size()) - pos;
    return cache->otherReadCache.mid(static_cast<qsizetype>(pos - cache->otherReadCachePos),
                                     static_cast<qsizetype>((std::min)(static_cast<qint64>(length), avail)));
}

void HexViewPainter::paint(HexViewWidget* view, QPaintEvent*)
{
    QPainter painter(view->viewport());
    const QPalette currentPalette = view->viewport()->palette();
    const QColor backgroundColor = currentPalette.color(QPalette::Base);
    const QColor textColor = currentPalette.color(QPalette::Text);
    const QColor mutedTextColor = currentPalette.color(QPalette::PlaceholderText);
    painter.fillRect(view->viewport()->rect(), backgroundColor);
    painter.setFont(view->font());

    if (view->path_.isEmpty() || view->effectiveVisualBytes() == 0) {
        painter.setPen(mutedTextColor);
        painter.drawText(QRect(12, 12, view->viewport()->width() - 24, 40),
                         Qt::AlignLeft | Qt::AlignTop,
                         QString::fromUtf8("请选择文件并开始比对"));
        return;
    }

    HexPainterCache* cache = view->painterCache_.get();
    cache->ensureMetrics(view->font());
    const int charWidth = cache->charWidth;
    const int lineHeight = cache->lineHeight;
    const int headerH = cache->headerH;
    const int bookmarkMargin = hexBookmarkMargin(charWidth);
    const int bodyHeight = (std::max)(0, view->viewport()->height() - headerH);
    const int lines = (std::max)(1, bodyHeight / lineHeight + 1);
    const bool useGlyphRuns = cache->glyphsValid
        && painter.device() != nullptr
        && painter.device()->logicalDpiY() == cache->fontDpi;

    const quint64 firstVisual = view->toLogicalLine(view->firstLine_)
        * static_cast<quint64>(view->bytesPerLine_);
    const quint64 requested64 = static_cast<quint64>(lines)
        * static_cast<quint64>(view->bytesPerLine_);
    const int requested = requested64 > static_cast<quint64>((std::numeric_limits<int>::max)())
        ? (std::numeric_limits<int>::max)()
        : static_cast<int>(requested64);
    const QByteArray bulkBytes = (!view->hasAlignmentGaps_ && !view->differencesOnly_)
        ? view->readOwnLogical(firstVisual, requested)
        : QByteArray();
    const QByteArray bulkOtherBytes = (!view->hasAlignmentGaps_ && !view->differencesOnly_)
        ? view->readOtherLogical(firstVisual, requested)
        : QByteArray();

    const int digits = view->offsetDigits();
    const int scrollX = view->horizontalScrollBar()->value();
    const int bookmarkX = 4 - scrollX;
    const int offsetX = 6 + bookmarkMargin - scrollX;
    const int bytePitch = hexBytePitch(charWidth);
    const int hexX = offsetX + digits * charWidth + hexAddressGap(charWidth);
    const int groupGap = hexGroupGap(view->bytesPerLine_, charWidth);
    const int sepGap = asciiSeparatorGap(charWidth);
    const int dividerX = hexX + view->bytesPerLine_ * bytePitch + groupGap + sepGap / 2;
    const int asciiX = dividerX + (sepGap + 1) / 2;

    const bool dark = apptheme::isDarkColor(backgroundColor);
    const apptheme::Tokens tk = apptheme::tokens(dark);
    auto tintOverSurface = [&](const QColor& c, int alpha) {
        return apptheme::blendOver(QColor(c.red(), c.green(), c.blue(), alpha), tk.surface);
    };
    PaintPalette pal;
    pal.textColor = textColor;
    pal.mutedTextColor = mutedTextColor;
    pal.editBg = tintOverSurface(tk.accent, dark ? 72 : 44);
    pal.searchBg = tintOverSurface(tk.warning, dark ? 76 : 52);
    pal.diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    pal.currentDiffBg = apptheme::accentSoftColor(dark);
    pal.currentFocusBg = apptheme::accentSoftColor(dark);
    pal.missingBg = tintOverSurface(tk.danger, dark ? 38 : 22);
    pal.gapBg = tk.sunken;
    pal.diffFg = tk.dangerText;
    pal.hiFg = tk.textPrimary;
    pal.selectBorder = tk.accent;
    pal.focusEdge = pal.selectBorder;
    pal.focusEdge.setAlpha(140);
    pal.multiSelBg = QColor(tk.accent.red(), tk.accent.green(), tk.accent.blue(), dark ? 92 : 56);
    pal.bookmarkColor = apptheme::bookmarkColor(dark);

    if (useGlyphRuns) {
        for (GlyphBucket& b : cache->buckets) {
            b.glyphs.clear();
            b.positions.clear();
        }
    }

    const qreal vCenterOffset = (static_cast<qreal>(lineHeight + cache->ascent - cache->descent)) * 0.5;
    const qreal headerBaseline = (static_cast<qreal>(headerH + cache->ascent - cache->descent)) * 0.5;

    // Column header bar (偏移 | 00 01 ... 0F | ASCII)
    painter.fillRect(QRect(0, 0, view->viewport()->width(), headerH), tk.canvas);
    painter.setPen(mutedTextColor);
    painter.drawText(QRect(offsetX, 0, digits * charWidth, headerH),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QString::fromUtf8("偏移"));
    for (int col = 0; col < view->bytesPerLine_; ++col) {
        const int gap = col >= 8 ? groupGap : 0;
        const int colX = hexX + col * bytePitch + gap;
        if (useGlyphRuns) {
            const unsigned char hiCh = static_cast<unsigned char>(kHexChars[(col >> 4) & 0xF]);
            const unsigned char loCh = static_cast<unsigned char>(kHexChars[col & 0xF]);
            const qreal advHi = cache->asciiAdvance[hiCh];
            const qreal advLo = cache->asciiAdvance[loCh];
            const qreal x0 = static_cast<qreal>(colX) + (static_cast<qreal>(2 * charWidth) - (advHi + advLo)) * 0.5;
            cache->appendGlyph(BucketMuted, cache->asciiGlyph[hiCh], x0, headerBaseline);
            cache->appendGlyph(BucketMuted, cache->asciiGlyph[loCh], x0 + advHi, headerBaseline);
        } else {
            painter.drawText(QRect(colX, 0, 2 * charWidth, headerH),
                             Qt::AlignHCenter | Qt::AlignVCenter,
                             hexByteLookup(static_cast<unsigned char>(col & 0xFF)));
        }
    }
    if (view->showAsciiColumn_) {
        if (useGlyphRuns) {
            static constexpr char kAsciiHdr[] = "ASCII";
            qreal ax = static_cast<qreal>(asciiX);
            for (int k = 0; k < 5; ++k) {
                const unsigned char ch = static_cast<unsigned char>(kAsciiHdr[k]);
                const quint32 gid = cache->asciiGlyph[ch];
                if (gid != 0) {
                    cache->appendGlyph(BucketMuted, gid, ax, headerBaseline);
                    ax += cache->asciiAdvance[ch];
                }
            }
        } else {
            painter.drawText(QRect(asciiX, 0, view->bytesPerLine_ * charWidth, headerH),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QStringLiteral("ASCII"));
        }
    }
    painter.setPen(currentPalette.color(QPalette::Mid));
    painter.drawLine(0, headerH - 1, view->viewport()->width(), headerH - 1);

    if (view->showAsciiColumn_) {
        painter.setPen(currentPalette.color(QPalette::Mid));
        painter.drawLine(dividerX, headerH, dividerX, view->viewport()->height());
    }
    if (view->bytesPerLine_ > 8) {
        const int midGroupX = hexX + 8 * bytePitch + groupGap / 2;
        painter.setPen(tk.border);
        painter.drawLine(midGroupX, headerH, midGroupX, view->viewport()->height());
    }

    const quint64 visualLimit = view->effectiveVisualBytes();
    const quint64 totalLineCount = view->totalLines();
    const quint64 selStart = view->selectionStart();
    const quint64 selEnd = view->selectionEnd();
    const bool multiSel = view->selectionLength() > 1;
    const bool hasAnyEdits = view->hasEdits();
    const bool hasBookmarks = !view->bookmarks_.isEmpty();
    const bool hasCurrent = view->currentLength_ > 0;
    const bool hasSearch = view->searchLength_ > 0;

    cache->rowCells.resize(view->bytesPerLine_);
    if (view->hasAlignmentGaps_) {
        cache->rowSlots.resize(view->bytesPerLine_);
    }

    for (int line = 0; line < lines; ++line) {
        const quint64 displayLine = view->firstLine_ + static_cast<quint64>(line);
        if (displayLine >= totalLineCount) break;
        const quint64 visualRow = view->toLogicalLine(displayLine)
            * static_cast<quint64>(view->bytesPerLine_);
        if (visualRow >= visualLimit) break;

        const int rowY = headerH + line * lineHeight;
        if (view->differencesOnly_ && line > 0) {
            const quint64 previousLogicalLine = view->toLogicalLine(displayLine - 1);
            if (visualRow / static_cast<quint64>(view->bytesPerLine_) > previousLogicalLine + 1) {
                painter.setPen(tk.borderStrong);
                painter.drawLine(0, rowY, view->viewport()->width(), rowY);
            }
        }
        const int addrBaseline = rowY + cache->ascent + 2;
        const qreal cellBaseline = static_cast<qreal>(rowY) + vCenterOffset;

        bool rowBookmarked = false;
        bool rowHasAddress = true;
        quint64 rowAddressValue = 0;
        QVector<CellState>& rowCells = cache->rowCells;

        if (!view->hasAlignmentGaps_) {
            const QByteArray visibleBytes = view->differencesOnly_
                ? view->readOwnLogical(visualRow, view->bytesPerLine_)
                : bulkBytes;
            const QByteArray visibleOtherBytes = view->differencesOnly_
                ? view->readOtherLogical(visualRow, view->bytesPerLine_)
                : bulkOtherBytes;
            const int lineBase = view->differencesOnly_ ? 0 : line * view->bytesPerLine_;
            const quint64 absolute = view->startOffset_ + visualRow;
            rowAddressValue = absolute;

            for (int column = 0; column < view->bytesPerLine_; ++column) {
                const int index = lineBase + column;
                const bool hasByte = index < visibleBytes.size();
                const bool hasOther = index < visibleOtherBytes.size();
                const unsigned char value = hasByte ? static_cast<unsigned char>(visibleBytes.at(index)) : 0;
                const unsigned char otherValue = hasOther ? static_cast<unsigned char>(visibleOtherBytes.at(index)) : 0;
                const quint64 logicalByte = visualRow + static_cast<quint64>(column);
                const quint64 absoluteByte = absolute + static_cast<quint64>(column);

                CellState& cell = rowCells[column];
                cell.hasByte = hasByte;
                cell.isVirtualGap = false;
                cell.value = value;
                cell.different = hasByte != hasOther || (hasByte && value != otherValue);
                cell.current = hasCurrent && logicalByte >= view->currentOffset_
                    && logicalByte - view->currentOffset_ < view->currentLength_;
                cell.search = hasSearch && absoluteByte >= view->searchOffset_
                    && absoluteByte - view->searchOffset_ < view->searchLength_;
                cell.edited = hasByte && hasAnyEdits && view->byteEdited(logicalByte);
                cell.selected = hasByte && view->hasSelection_ && logicalByte >= selStart && logicalByte <= selEnd;
                cell.multiSelected = multiSel;
                cell.isCursor = hasByte && view->hasSelection_ && logicalByte == view->selectedLogicalOffset_;
                cell.isBookmarked = hasByte && hasBookmarks && hasBookmarkAt(view->bookmarks_, logicalByte);
                cell.showPendingNibble = cell.isCursor && !view->asciiColumnActive_ && view->pendingHexNibble_ >= 0;
                cell.pendingNibble = view->pendingHexNibble_;
                cell.asciiColumnActive = view->asciiColumnActive_;
                if (cell.isBookmarked) rowBookmarked = true;
            }
        } else {
            rowHasAddress = false;
            quint64 rowFirstOwnLogical = 0;
            QVector<SlotInfo>& rowSlots = cache->rowSlots;
            std::fill(rowSlots.begin(), rowSlots.end(), SlotInfo{});
            quint64 minOwn = (std::numeric_limits<quint64>::max)();
            quint64 maxOwn = 0;
            quint64 minPeer = (std::numeric_limits<quint64>::max)();
            quint64 maxPeer = 0;
            for (int column = 0; column < view->bytesPerLine_; ++column) {
                const quint64 vSlot = visualRow + static_cast<quint64>(column);
                if (vSlot >= visualLimit) break;
                SlotInfo& slot = rowSlots[column];
                slot.inRange = true;
                view->visualToLogicalOffset(vSlot, &slot.ownLogical, &slot.ownGap,
                                            &slot.peerLogical, &slot.peerGap);
                if (!slot.ownGap) {
                    if (!rowHasAddress) {
                        rowHasAddress = true;
                        rowFirstOwnLogical = slot.ownLogical;
                    }
                    if (slot.ownLogical < minOwn) minOwn = slot.ownLogical;
                    if (slot.ownLogical > maxOwn) maxOwn = slot.ownLogical;
                }
                if (!slot.peerGap) {
                    if (slot.peerLogical < minPeer) minPeer = slot.peerLogical;
                    if (slot.peerLogical > maxPeer) maxPeer = slot.peerLogical;
                }
            }
            const QByteArray rowOwnBuf = minOwn <= maxOwn
                ? view->readOwnLogical(minOwn, static_cast<int>(maxOwn - minOwn + 1))
                : QByteArray();
            const QByteArray rowPeerBuf = minPeer <= maxPeer
                ? view->readOtherLogical(minPeer, static_cast<int>(maxPeer - minPeer + 1))
                : QByteArray();

            rowAddressValue = view->startOffset_ + rowFirstOwnLogical;

            for (int column = 0; column < view->bytesPerLine_; ++column) {
                const SlotInfo& slot = rowSlots.at(column);
                const bool hasByte = slot.inRange && !slot.ownGap && slot.ownLogical >= minOwn
                    && (slot.ownLogical - minOwn) < static_cast<quint64>(rowOwnBuf.size());
                const bool hasOther = slot.inRange && !slot.peerGap && slot.peerLogical >= minPeer
                    && (slot.peerLogical - minPeer) < static_cast<quint64>(rowPeerBuf.size());
                const unsigned char value = hasByte
                    ? static_cast<unsigned char>(rowOwnBuf.at(static_cast<int>(slot.ownLogical - minOwn)))
                    : 0;
                const unsigned char otherValue = hasOther
                    ? static_cast<unsigned char>(rowPeerBuf.at(static_cast<int>(slot.peerLogical - minPeer)))
                    : 0;
                const quint64 logicalByte = slot.ownLogical;
                const quint64 absoluteByte = view->startOffset_ + logicalByte;

                CellState& cell = rowCells[column];
                cell.hasByte = hasByte;
                cell.isVirtualGap = slot.inRange && slot.ownGap && hasOther;
                cell.value = value;
                cell.different = hasByte != hasOther || (hasByte && value != otherValue);
                cell.current = hasByte && hasCurrent && logicalByte >= view->currentOffset_
                    && logicalByte - view->currentOffset_ < view->currentLength_;
                cell.search = hasByte && hasSearch && absoluteByte >= view->searchOffset_
                    && absoluteByte - view->searchOffset_ < view->searchLength_;
                cell.edited = hasByte && hasAnyEdits && view->byteEdited(logicalByte);
                cell.selected = hasByte && view->hasSelection_ && logicalByte >= selStart && logicalByte <= selEnd;
                cell.multiSelected = multiSel;
                cell.isCursor = hasByte && view->hasSelection_ && logicalByte == view->selectedLogicalOffset_;
                cell.isBookmarked = hasByte && hasBookmarks && hasBookmarkAt(view->bookmarks_, logicalByte);
                cell.showPendingNibble = cell.isCursor && !view->asciiColumnActive_ && view->pendingHexNibble_ >= 0;
                cell.pendingNibble = view->pendingHexNibble_;
                cell.asciiColumnActive = view->asciiColumnActive_;
                if (cell.isBookmarked) rowBookmarked = true;
            }
        }

        if (rowBookmarked) {
            if (useGlyphRuns && cache->bookmarkGlyph != 0) {
                const qreal bx = static_cast<qreal>(bookmarkX)
                    + (static_cast<qreal>(bookmarkMargin) - cache->bookmarkAdvance) * 0.5;
                cache->appendGlyph(BucketBookmark, cache->bookmarkGlyph, bx, cellBaseline);
            } else {
                painter.setPen(pal.bookmarkColor);
                painter.drawText(QRect(bookmarkX, rowY, bookmarkMargin, lineHeight),
                                 Qt::AlignHCenter | Qt::AlignVCenter,
                                 QString::fromUtf8("◆"));
            }
        }

        if (useGlyphRuns && (rowHasAddress || cache->dotGlyph != 0)) {
            qreal ax = static_cast<qreal>(offsetX);
            if (rowHasAddress) {
                const int dCount = (std::min)(digits, 16);
                unsigned char addrChars[16];
                quint64 v = rowAddressValue;
                for (int i = dCount - 1; i >= 0; --i) {
                    addrChars[i] = static_cast<unsigned char>(kHexChars[v & 0xF]);
                    v >>= 4;
                }
                for (int i = 0; i < dCount; ++i) {
                    const unsigned char ch = addrChars[i];
                    cache->appendGlyph(BucketMuted, cache->asciiGlyph[ch], ax, static_cast<qreal>(addrBaseline));
                    ax += cache->asciiAdvance[ch];
                }
            } else {
                for (int i = 0; i < digits; ++i) {
                    cache->appendGlyph(BucketMuted, cache->dotGlyph, ax, static_cast<qreal>(addrBaseline));
                    ax += cache->dotAdvance;
                }
            }
        } else {
            const QString address = rowHasAddress
                ? view->offsetText(rowAddressValue).rightJustified(digits, QLatin1Char('0'))
                : QString(digits, QChar(0x00B7));
            painter.setPen(mutedTextColor);
            painter.drawText(offsetX, addrBaseline, address);
        }

        paintRowBackgroundRuns(painter, rowY, lineHeight, charWidth,
                               hexX, bytePitch, groupGap, asciiX,
                               view->showAsciiColumn_, hasCurrent, rowCells, pal);

        if (!useGlyphRuns) {
            for (int column = 0; column < view->bytesPerLine_; ++column) {
                const int gap = column >= 8 ? groupGap : 0;
                const int cellX = hexX + column * bytePitch + gap;
                const int asciiCellX = asciiX + column * charWidth;
                paintHexAndAsciiFallback(painter, rowY, lineHeight, charWidth,
                                         cellX, asciiCellX, view->showAsciiColumn_,
                                         rowCells.at(column), pal);
            }
            continue;
        }

        for (int column = 0; column < view->bytesPerLine_; ++column) {
            const CellState& cell = rowCells.at(column);
            const int gap = column >= 8 ? groupGap : 0;
            const int hexCellX = hexX + column * bytePitch + gap;
            const int asciiCellX = asciiX + column * charWidth;

            const bool highlighted = cell.hasByte
                && (cell.edited || cell.search || cell.current || cell.different);
            const int fgBucket = cell.hasByte
                ? (cell.different ? BucketDiff : (highlighted ? BucketHighlight : BucketText))
                : BucketMuted;

            if (cell.showPendingNibble) {
                const unsigned char hiCh = static_cast<unsigned char>(kHexChars[cell.pendingNibble & 0xF]);
                const unsigned char loCh = static_cast<unsigned char>('_');
                const qreal advHi = cache->asciiAdvance[hiCh];
                const qreal advLo = cache->asciiAdvance[loCh];
                const qreal x0 = static_cast<qreal>(hexCellX)
                    + (static_cast<qreal>(2 * charWidth) - (advHi + advLo)) * 0.5;
                cache->appendGlyph(BucketPending, cache->asciiGlyph[hiCh], x0, cellBaseline);
                cache->appendGlyph(BucketPending, cache->asciiGlyph[loCh], x0 + advHi, cellBaseline);
            } else if (cell.hasByte) {
                const unsigned char hiCh = static_cast<unsigned char>(kHexChars[(cell.value >> 4) & 0xF]);
                const unsigned char loCh = static_cast<unsigned char>(kHexChars[cell.value & 0xF]);
                const qreal advHi = cache->asciiAdvance[hiCh];
                const qreal advLo = cache->asciiAdvance[loCh];
                const qreal x0 = static_cast<qreal>(hexCellX)
                    + (static_cast<qreal>(2 * charWidth) - (advHi + advLo)) * 0.5;
                cache->appendGlyph(fgBucket, cache->asciiGlyph[hiCh], x0, cellBaseline);
                cache->appendGlyph(fgBucket, cache->asciiGlyph[loCh], x0 + advHi, cellBaseline);
            } else if (cell.isVirtualGap && cache->dotGlyph != 0) {
                const qreal x0 = static_cast<qreal>(hexCellX)
                    + (static_cast<qreal>(2 * charWidth) - 2.0 * cache->dotAdvance) * 0.5;
                cache->appendGlyph(BucketMuted, cache->dotGlyph, x0, cellBaseline);
                cache->appendGlyph(BucketMuted, cache->dotGlyph, x0 + cache->dotAdvance, cellBaseline);
            } else if (cell.isVirtualGap) {
                static const QString kGapToken = QString::fromUtf8("··");
                painter.setPen(pal.mutedTextColor);
                painter.drawText(QRect(hexCellX, rowY, 2 * charWidth, lineHeight),
                                 Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                                 kGapToken);
            } else {
                const unsigned char dash = static_cast<unsigned char>('-');
                const qreal adv = cache->asciiAdvance[dash];
                const qreal x0 = static_cast<qreal>(hexCellX)
                    + (static_cast<qreal>(2 * charWidth) - 2.0 * adv) * 0.5;
                cache->appendGlyph(BucketMuted, cache->asciiGlyph[dash], x0, cellBaseline);
                cache->appendGlyph(BucketMuted, cache->asciiGlyph[dash], x0 + adv, cellBaseline);
            }

            if (cell.hasByte && cell.isBookmarked) {
                painter.fillRect(QRect(hexCellX, rowY + lineHeight - 3, 2 * charWidth, 2),
                                 pal.bookmarkColor);
            }
            if (cell.isCursor) {
                const QRect tokenRect(hexCellX - 1, rowY, 2 * charWidth + 2, lineHeight);
                painter.setPen(QPen(pal.selectBorder, cell.asciiColumnActive ? 1 : 2));
                painter.drawRect(tokenRect.adjusted(0, 0, -1, -1));
            }

            if (view->showAsciiColumn_) {
                if (cell.hasByte) {
                    const unsigned char ac = (cell.value >= 32 && cell.value <= 126)
                        ? cell.value
                        : static_cast<unsigned char>('.');
                    if (ac != static_cast<unsigned char>(' ')) {
                        const quint32 gid = cache->asciiGlyph[ac];
                        if (gid != 0) {
                            const qreal ax = static_cast<qreal>(asciiCellX)
                                + (static_cast<qreal>(charWidth) - cache->asciiAdvance[ac]) * 0.5;
                            cache->appendGlyph(fgBucket, gid, ax, cellBaseline);
                        } else {
                            painter.setPen(cell.different ? pal.diffFg
                                : (highlighted ? pal.hiFg : pal.textColor));
                            painter.drawText(QRect(asciiCellX, rowY, charWidth, lineHeight),
                                             Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                                             QString(QChar(static_cast<char>(ac))));
                        }
                    }
                } else if (cell.isVirtualGap) {
                    if (cache->dotGlyph != 0) {
                        const qreal ax = static_cast<qreal>(asciiCellX)
                            + (static_cast<qreal>(charWidth) - cache->dotAdvance) * 0.5;
                        cache->appendGlyph(BucketMuted, cache->dotGlyph, ax, cellBaseline);
                    } else {
                        painter.setPen(pal.mutedTextColor);
                        painter.drawText(QRect(asciiCellX, rowY, charWidth, lineHeight),
                                         Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                                         QString(QChar(0x00B7)));
                    }
                }
                if (cell.isCursor) {
                    const QRect asciiRect(asciiCellX, rowY, charWidth, lineHeight);
                    painter.setPen(QPen(pal.selectBorder, cell.asciiColumnActive ? 2 : 1));
                    painter.drawRect(asciiRect.adjusted(0, 0, -1, -1));
                }
            }
        }
    }

    if (useGlyphRuns) {
        const std::array<QColor, BucketCount> bucketColors = {
            pal.textColor,
            pal.diffFg,
            pal.hiFg,
            pal.mutedTextColor,
            pal.selectBorder,
            pal.bookmarkColor
        };
        QGlyphRun run;
        run.setRawFont(cache->rawFont);
        for (int b = 0; b < BucketCount; ++b) {
            const GlyphBucket& bucket = cache->buckets[static_cast<size_t>(b)];
            if (bucket.glyphs.isEmpty()) {
                continue;
            }
            painter.setPen(bucketColors[static_cast<size_t>(b)]);
            run.setGlyphIndexes(bucket.glyphs);
            run.setPositions(bucket.positions);
            painter.drawGlyphRun(QPointF(0.0, 0.0), run);
        }
    }
}
