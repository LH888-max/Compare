#include "cachedoverviewlane.h"

#include <QPainter>
#include <QtMath>

namespace overviewcache {

void CachedOverviewLane::invalidate()
{
    ++revision_;
    valid_ = false;
}

void CachedOverviewLane::clear()
{
    pixmap_ = QPixmap();
    cachedSize_ = QSize();
    valid_ = false;
    ++revision_;
}

const QPixmap& CachedOverviewLane::ensure(const QSize& logicalSize,
                                          qreal dpr,
                                          bool dark,
                                          const std::function<void(QPainter&)>& render,
                                          quint64 styleKey)
{
    const qreal clampedDpr = qBound<qreal>(1.0, dpr > 0.0 ? dpr : 1.0, 4.0);
    const int dprKey = qRound(clampedDpr * 100.0);
    if (logicalSize.isEmpty()) {
        pixmap_ = QPixmap();
        valid_ = false;
        return pixmap_;
    }
    if (valid_
        && !pixmap_.isNull()
        && renderedRevision_ == revision_
        && cachedSize_ == logicalSize
        && cachedDprKey_ == dprKey
        && cachedDark_ == dark
        && cachedStyleKey_ == styleKey) {
        return pixmap_;
    }

    const int physW = qMax(1, qRound(logicalSize.width() * clampedDpr));
    const int physH = qMax(1, qRound(logicalSize.height() * clampedDpr));
    QPixmap next(physW, physH);
    next.setDevicePixelRatio(clampedDpr);
    next.fill(Qt::transparent);

    if (render) {
        QPainter p(&next);
        render(p);
    }

    pixmap_ = std::move(next);
    cachedSize_ = logicalSize;
    cachedDpr_ = clampedDpr;
    cachedDprKey_ = dprKey;
    cachedDark_ = dark;
    cachedStyleKey_ = styleKey;
    renderedRevision_ = revision_;
    valid_ = true;
    return pixmap_;
}

} // namespace overviewcache
