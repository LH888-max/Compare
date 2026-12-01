#ifndef APPTHEME_H
#define APPTHEME_H

#include <QColor>
#include <QIcon>
#include <QPalette>
#include <QPixmap>
#include <QSize>
#include <QString>

class QQmlImageProviderBase;
class QWidget;

namespace apptheme {

enum class Mode {
    System,
    Light,
    Dark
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
    Clipboard
};

Mode currentMode();
void setMode(Mode mode);
bool isDark();
bool isDark(Mode mode);

QString modeKey(Mode mode);
Mode parseMode(const QString& key);

QPalette buildPalette(bool dark);
QString buildStyleSheet(bool dark);
void applyWindowFrame(QWidget* window, bool dark);

QString iconName(IconId id);
QIcon icon(IconId id, const QColor& tint = QColor());
QIcon iconForName(const QString& name, const QColor& tint = QColor());
QPixmap renderIcon(const QString& name,
                   const QSize& size,
                   const QColor& color,
                   qreal dpr = 1.0);
QQmlImageProviderBase* createIconProvider();

} // namespace apptheme

#endif // APPTHEME_H
