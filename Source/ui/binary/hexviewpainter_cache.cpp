#include "hexviewpainter.h"
#include "hexviewpainter_internal.h"
#include "hexviewwidget_internal.h"

#include <QFile>
#include <QFontMetrics>

#include <algorithm>
#include <limits>

using namespace hexview_detail;

namespace {
constexpr int kOtherCacheBytes = 64 * 1024;
constexpr int kOtherCacheMask = ~0xFFF;
} // namespace

void HexPainterCache::ensureMetrics(const QFont& f)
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

HexPainterCachePtr HexViewPainter::createCache()
{
    return std::make_shared<HexPainterCache>();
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
