#ifndef APPTHEME_TOKENS_H
#define APPTHEME_TOKENS_H

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QPair>
#include <QString>
#include <QVariantMap>

class QWidget;

namespace apptheme {

enum class Mode {
    System,
    Light,
    Dark
};

enum class AccentMode {
    Brand,
    System
};

struct Tokens {
    QColor canvas;
    QColor sidebar;
    QColor surface;
    QColor elevated;
    QColor sunken;
    QColor segmentedTrack;
    QColor border;
    QColor borderStrong;
    QColor borderOpaque;
    QColor edgeLight;
    QColor edgeShadow;
    QColor textPrimary;
    QColor textSecondary;
    QColor textMuted;
    QColor textDisabled;
    QColor accent;
    QColor accentFill;
    QColor accentHover;
    QColor accentPressed;
    QColor accentSoft;
    QColor accentBorder;
    QColor danger;
    QColor dangerText;
    QColor warning;
    QColor success;
    QColor hoverSurface;
    QColor pressedSurface;
    QColor altRow;
    QColor accentText;
    QColor dangerBg;
    QColor dangerHover;
    QColor dangerPressed;
    QColor dangerBorder;
    QColor warningBg;
    QColor warningBorder;
    QColor successBg;
    QColor successBorder;
    QColor controlTrack;
    QColor shadow;
};

enum class DiffColorRole {
    Equal = 0,
    Different = 1,
    LeftOnly = 2,
    RightOnly = 3,
    Conflict = 4,
    MinorDiff = 5,
    Moved = 6
};

struct SyntaxColors {
    QColor keyword;
    QColor type;
    QColor string;
    QColor number;
    QColor comment;
    QColor accent;
};

Mode currentMode();
bool isSyncingColorScheme();
quint64 styleVersion();
bool isDark();
bool isDark(Mode mode);
bool isDarkColor(const QColor& color, qreal threshold = 0.5);
bool isDarkPalette(const QPalette& palette);
bool isDarkPalette(const QWidget* widget);
bool isAppDarkPalette();

QColor defaultDiffColor(DiffColorRole role, bool dark);
QColor diffColor(DiffColorRole role, bool dark = isDark());

QString monoFontFamily();
int monoFontSize();
QFont monoFont(int pointSize = -1);

Tokens tokens(bool dark);
SyntaxColors syntaxColors(bool dark = isDark());
QVariantMap themeTokensMap(bool dark = isDark());
QColor blendOver(const QColor& fg, const QColor& bg);
QString toCssRgba(const QColor& color);
QBrush missingHatchBrush(bool dark = isDark());
QColor bookmarkColor(bool dark = isDark());
QColor bookmarkBorderColor(bool dark = isDark());
QColor editorGutterColor(bool dark = isDark());
QColor manualAlignmentColor(bool dark = isDark());
QPair<QColor, QColor> checkerboardColors(bool dark = isDark());
QPair<QColor, QColor> regionHighlightColors(bool dark, bool selected);
QColor accentColor(bool dark);
QColor accentSoftColor(bool dark);

} // namespace apptheme

#endif // APPTHEME_TOKENS_H
