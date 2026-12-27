#ifndef BFC_HEXVIEWPAINTER_INTERNAL_H
#define BFC_HEXVIEWPAINTER_INTERNAL_H

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QPointF>
#include <QRawFont>
#include <QVector>

#include <array>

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

    void ensureMetrics(const QFont& f);

    inline void appendGlyph(int bucket, quint32 gid, qreal x, qreal y)
    {
        buckets[static_cast<size_t>(bucket)].glyphs.append(gid);
        buckets[static_cast<size_t>(bucket)].positions.append(QPointF(x, y));
    }
};

#endif // BFC_HEXVIEWPAINTER_INTERNAL_H
