#ifndef BFC_CACHEDOVERVIEWLANE_H
#define BFC_CACHEDOVERVIEWLANE_H

#include <QPixmap>
#include <QSize>
#include <QtGlobal>

#include <functional>

class QPainter;

namespace overviewcache {

// Bounded, DPR-aware offscreen QPixmap cache (~50 KB per overview strip).
// Rebuilds only when logical size, devicePixelRatioF, theme, or data revision changes.
class CachedOverviewLane final {
public:
    void invalidate();
    void clear();

    const QPixmap& ensure(const QSize& logicalSize,
                          qreal dpr,
                          bool dark,
                          const std::function<void(QPainter&)>& render);

    quint64 revision() const { return revision_; }
    qreal cachedDpr() const { return cachedDpr_; }
    bool isValid() const { return valid_ && !pixmap_.isNull(); }

private:
    QPixmap pixmap_;
    QSize cachedSize_;
    qreal cachedDpr_ = 1.0;
    int cachedDprKey_ = 100;
    bool cachedDark_ = false;
    quint64 revision_ = 1;
    quint64 renderedRevision_ = 0;
    bool valid_ = false;
};

} // namespace overviewcache

#endif // BFC_CACHEDOVERVIEWLANE_H
