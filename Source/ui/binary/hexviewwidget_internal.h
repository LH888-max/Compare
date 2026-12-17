#ifndef BFC_HEXVIEWWIDGET_INTERNAL_H
#define BFC_HEXVIEWWIDGET_INTERNAL_H

#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QtGlobal>
#include <algorithm>
#include <cmath>

namespace hexview_detail {

inline int hexCellStep(const QFont& font)
{
    const QFontMetricsF metricsF(font);
    const qreal advance = qMax(metricsF.horizontalAdvance(QLatin1Char('0')),
                               metricsF.horizontalAdvance(QLatin1Char('W')));
    return qMax(5, static_cast<int>(std::ceil(advance)));
}

inline int hexLineHeight(const QFontMetrics& metrics)
{
    return (std::max)(16, metrics.height() + 3);
}

inline int hexHeaderHeight(const QFontMetrics& metrics)
{
    return hexLineHeight(metrics) + 2;
}

inline int hexBookmarkMargin(int charWidth)
{
    return (std::max)(14, charWidth + 6);
}

inline int hexBytePitch(int charWidth)
{
    return 2 * charWidth + qMax(4, (charWidth + 1) / 2);
}

inline int hexAddressGap(int charWidth)
{
    return qMax(8, charWidth);
}

inline int hexGroupGap(int bytesPerLine, int charWidth)
{
    return bytesPerLine > 8 ? qMax(6, charWidth) : 0;
}

inline int asciiSeparatorGap(int cellStep)
{
    return qMax(8, cellStep);
}

} // namespace hexview_detail

#endif // BFC_HEXVIEWWIDGET_INTERNAL_H
