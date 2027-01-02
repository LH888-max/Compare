#ifndef APPTHEME_H
#define APPTHEME_H

#include "apptheme_tokens.h"
#include "apptheme_dialogs.h"

#include <QIcon>
#include <QMap>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QVector>

namespace apptheme {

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
    Keyboard,
    Star,
    Lock,
    Unlock,
    Bookmark
};

void setMode(Mode mode);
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
void setMonoFontFamily(const QString& family);
void setMonoFontSize(int pointSize);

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
