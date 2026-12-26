#ifndef APPTHEME_INTERNAL_H
#define APPTHEME_INTERNAL_H

#include <QColor>
#include <QtGlobal>

class QWidget;

namespace apptheme::detail {

QColor blendColors(const QColor& base, const QColor& overlay, qreal ratio);
quint64 styleCacheVersion();
void clearPaletteAndShortcutCaches();

#ifdef Q_OS_WIN
quint32 windowsBuildNumber();
void applyPopupFrame(QWidget* popup, bool dark);
#endif

} // namespace apptheme::detail

#endif // APPTHEME_INTERNAL_H
