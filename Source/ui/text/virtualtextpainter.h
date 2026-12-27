#ifndef BFC_VIRTUALTEXTPAINTER_H
#define BFC_VIRTUALTEXTPAINTER_H

#include "textcomparer.h"

#include <QFont>
#include <QHash>
#include <QPointF>
#include <QRawFont>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <array>
#include <memory>

class QPaintEvent;
class VirtualTextPane;

namespace virtualtext {

struct LineDiffTag {
    quint64 lineIndex0 = 0;
    int diffRow = -1;
    textcompare::DifferenceKind kind = textcompare::Modified;
    bool minor = false;
    bool moved = false;
};

struct PainterCache {
    static constexpr int kColorBucketCount = 6;
    static constexpr int kMaxInlineCacheEntries = 256;

    bool metricsValid = false;
    QFont font;
    int fontDpi = 96;
    int charWidth = 8;
    int lineHeight = 18;
    int ascent = 12;
    int descent = 3;
    int tabWidth = 4;

    bool glyphsValid = false;
    QRawFont rawFont;
    std::array<quint32, 128> asciiGlyph{};
    std::array<qreal, 128> asciiAdvance{};

    struct GlyphBucket {
        QList<quint32> glyphs;
        QList<QPointF> positions;
    };
    std::array<GlyphBucket, kColorBucketCount> buckets;

    QHash<int, textcompare::InlineDifference> inlineCache;

    void ensureMetrics(const QFont& f);
    void invalidateMetrics();
    void invalidateInlineCache();
    qreal columnXOffset(const QString& lineText, int column) const;
    int columnAtXOffset(const QString& lineText, qreal xOffset) const;
};

void paintVirtualTextPane(VirtualTextPane* pane, QPaintEvent* event);

} // namespace virtualtext

#endif // BFC_VIRTUALTEXTPAINTER_H
