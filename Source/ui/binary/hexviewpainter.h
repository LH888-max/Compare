#ifndef BFC_HEXVIEWPAINTER_H
#define BFC_HEXVIEWPAINTER_H

#include <QByteArray>
#include <QtGlobal>
#include <memory>

class HexViewWidget;
class QFile;
class QPaintEvent;

struct HexPainterCache;

struct HexPainterCacheDeleter {
    void operator()(HexPainterCache* ptr) const noexcept;
};

using HexPainterCachePtr = std::unique_ptr<HexPainterCache, HexPainterCacheDeleter>;

struct HexViewPainter {
    static HexPainterCachePtr createCache();
    static void paint(HexViewWidget* view, QPaintEvent* event);
    static void invalidateMetrics(HexPainterCache* cache);
    static void invalidateReadCache(HexPainterCache* cache);
    static QByteArray readOtherCached(HexPainterCache* cache,
                                      QFile* device,
                                      quint64 offset,
                                      int length);
};

#endif // BFC_HEXVIEWPAINTER_H
