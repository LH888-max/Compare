#ifndef APPTHEME_H
#define APPTHEME_H

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QIcon>
#include <QMap>
#include <QPalette>
#include <QPair>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QVariantMap>
#include <QVector>

class QApplication;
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

enum class IconId {
    Home,
    Sessions,
    Settings,
    Help,
    Info,
    Sun,
    Moon,
    Monitor,
    Open,
    Save,
    Folder,
    File,
    Reset,
    Binary,
    FolderCompare,
    TextCompare,
    TextMerge,
    FolderMerge,
    ImageCompare,
    ArchiveCompare,
    TableCompare,
    ExecutableCompare,
    MediaCompare,
    RegistryCompare,
    Play,
    Cancel,
    Reload,
    Swap,
    PrevDiff,
    NextDiff,
    CopyRight,
    CopyLeft,
    ExpandAll,
    CollapseAll,
    Sync,
    FilterAll,
    FilterDiff,
    FilterSame,
    FilterContext,
    FilterMinor,
    Rules,
    Format,
    Structure,
    Upload,
    Clipboard,
    Close,
    Menu,
    Plus,
    Search,
    ChevronRight,
    ChevronDown,
    ZoomIn,
    ZoomOut,
    FitView,
    RotateLeft,
    RotateRight,
    FlipHorizontal,
    FlipVertical,
    Keyboard
};

Mode currentMode();
void setMode(Mode mode);
bool isSyncingColorScheme();
quint64 styleVersion();
bool isDark();
bool isDark(Mode mode);
bool isDarkColor(const QColor& color, qreal threshold = 0.5);
bool isDarkPalette(const QPalette& palette);
bool isDarkPalette(const QWidget* widget);
bool isAppDarkPalette();

QString modeKey(Mode mode);
Mode parseMode(const QString& key);

AccentMode currentAccentMode();
void setAccentMode(AccentMode mode);
QString accentModeKey(AccentMode mode);
AccentMode parseAccentMode(const QString& key);

bool classicMenu();
void setClassicMenu(bool enabled);
bool smoothScrolling();
void setSmoothScrolling(bool enabled);
bool singleInstance();
void setSingleInstance(bool enabled);
QString startupPage();
void setStartupPage(const QString& page);
QString monoFontFamily();
void setMonoFontFamily(const QString& family);

enum class DiffColorRole {
    Equal = 0,
    Different = 1,
    LeftOnly = 2,
    RightOnly = 3,
    Conflict = 4,
    MinorDiff = 5,
    Moved = 6
};

QColor defaultDiffColor(DiffColorRole role, bool dark);
QColor diffColor(DiffColorRole role, bool dark = isDark());
void setDiffColor(DiffColorRole role, const QColor& color, bool dark);
void resetDiffColors();

struct ShortcutEntry {
    QString id;
    QString label;
    QString defaultSequence;
};

QVector<ShortcutEntry> shortcutDefinitions();
QString customShortcut(const QString& id);
void setCustomShortcut(const QString& id, const QString& sequence);
void resetCustomShortcuts();
void invalidateCaches();
void invalidateSystemDarkCache();

int monoFontSize();
void setMonoFontSize(int pointSize);

struct SyntaxColors {
    QColor keyword;
    QColor type;
    QColor string;
    QColor number;
    QColor comment;
    QColor accent;
};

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
QFont monoFont(int pointSize = -1);

QPalette buildPalette(bool dark);
QString buildStyleSheet(bool dark);

// Unified Qt 6.8 platform entry shared by production main() and BfcUiTestApp.
void applyApplicationStyle(QApplication& app);
void applyThemeToApplication(QApplication& app, bool dark);
void syncColorScheme(Mode mode);
void installDialogFrameHook(QApplication& app);
void refreshTopLevelFrames(bool dark);

void applyWindowFrame(QWidget* window, bool dark);
void applyMainChrome(QWidget* window, bool dark);

QString iconName(IconId id);
IconId workflowIcon(const QString& workflowId);
QIcon icon(IconId id, const QColor& tint = QColor());
QIcon iconForName(const QString& name, const QColor& tint = QColor());
QPixmap renderIcon(const QString& name,
                   const QSize& size,
                   const QColor& color,
                   qreal dpr = 1.0);

} // namespace apptheme

#endif // APPTHEME_H
