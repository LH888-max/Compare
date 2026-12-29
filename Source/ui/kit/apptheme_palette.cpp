#include "apptheme.h"
#include "apptheme_internal.h"
#include "settingsstore.h"
#include "workflowid.h"

#include <QHash>
#include <QPalette>
#include <cstdint>

namespace apptheme {

namespace {

QString diffRoleKey(DiffColorRole role)
{
    switch (role) {
    case DiffColorRole::Equal: return QStringLiteral("equal");
    case DiffColorRole::Different: return QStringLiteral("different");
    case DiffColorRole::LeftOnly: return QStringLiteral("leftOnly");
    case DiffColorRole::RightOnly: return QStringLiteral("rightOnly");
    case DiffColorRole::Conflict: return QStringLiteral("conflict");
    case DiffColorRole::MinorDiff: return QStringLiteral("minorDiff");
    case DiffColorRole::Moved: return QStringLiteral("moved");
    }
    return QStringLiteral("different");
}

struct PaletteAndShortcutCache {
    std::uint64_t gen = 0;
    QHash<int, QColor> diffColors;
    QHash<QString, QString> shortcuts;
};

PaletteAndShortcutCache& paletteCache()
{
    static PaletteAndShortcutCache cache;
    const std::uint64_t currentGen = settingsstore::cacheGeneration();
    if (cache.gen != currentGen) {
        cache.gen = currentGen;
        cache.diffColors.clear();
        cache.shortcuts.clear();
    }
    return cache;
}

} // namespace

namespace detail {

void clearPaletteAndShortcutCaches()
{
    PaletteAndShortcutCache& c = paletteCache();
    c.diffColors.clear();
    c.shortcuts.clear();
}

} // namespace detail

QColor defaultDiffColor(DiffColorRole role, bool dark)
{
    switch (role) {
    case DiffColorRole::Equal:     return dark ? QColor(34, 52, 40) : QColor(238, 248, 241);
    case DiffColorRole::Different: return dark ? QColor(72, 40, 44) : QColor(255, 239, 241);
    case DiffColorRole::LeftOnly:  return dark ? QColor(66, 53, 34) : QColor(255, 246, 232);
    case DiffColorRole::RightOnly: return dark ? QColor(33, 54, 76) : QColor(236, 245, 255);
    case DiffColorRole::Conflict:  return dark ? QColor(78, 40, 62) : QColor(255, 232, 244);
    case DiffColorRole::MinorDiff: return dark ? QColor(52, 52, 56) : QColor(244, 244, 248);
    case DiffColorRole::Moved:     return dark ? QColor(56, 44, 78) : QColor(242, 236, 255);
    }
    return dark ? QColor(72, 40, 44) : QColor(255, 239, 241);
}

QColor diffColor(DiffColorRole role, bool dark)
{
    auto& cache = paletteCache().diffColors;
    const int cacheKey = (static_cast<int>(role) << 1) | (dark ? 1 : 0);
    const auto it = cache.constFind(cacheKey);
    if (it != cache.constEnd()) {
        return it.value();
    }
    const QString key = QStringLiteral("diffPalette/%1/%2")
                            .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                 diffRoleKey(role));
    const QString hex = settingsstore::readCachedValue(key).toString().trimmed();
    const QColor c(hex);
    const QColor resolved = c.isValid() ? c : defaultDiffColor(role, dark);
    cache.insert(cacheKey, resolved);
    return resolved;
}

void setDiffColor(DiffColorRole role, const QColor& color, bool dark)
{
    if (!color.isValid()) return;
    const QString key = QStringLiteral("diffPalette/%1/%2")
                            .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                 diffRoleKey(role));
    settingsstore::writeCachedValue(key, color.name(QColor::HexRgb), true);
    paletteCache().diffColors.clear();
}

void resetDiffColors()
{
    settingsstore::removeCachedKey(QStringLiteral("diffPalette"), true);
    paletteCache().diffColors.clear();
}

QVector<ShortcutEntry> shortcutDefinitions()
{
    return {
        {QStringLiteral("cmdPalette"), QString::fromUtf8("打开全局命令面板"), QStringLiteral("Ctrl+K")},
        {QStringLiteral("newWindow"), QString::fromUtf8("新建独立窗口"), QStringLiteral("Ctrl+N")},
        {QStringLiteral("newTab"), QString::fromUtf8("新建主页标签"), QStringLiteral("Ctrl+T")},
        {QStringLiteral("closeTab"), QString::fromUtf8("关闭当前标签"), QStringLiteral("Ctrl+W")},
        {QStringLiteral("nextTab"), QString::fromUtf8("切换到下一个标签"), QStringLiteral("Ctrl+Tab")},
        {QStringLiteral("prevTab"), QString::fromUtf8("切换到上一个标签"), QStringLiteral("Ctrl+Shift+Tab")},
        {QStringLiteral("focusInput"), QString::fromUtf8("聚焦路径输入框"), QStringLiteral("Ctrl+L")},
        {QStringLiteral("saveActive"), QString::fromUtf8("保存当前文件或会话"), QStringLiteral("Ctrl+S")},
        {QStringLiteral("loadSession"), QString::fromUtf8("载入会话"), QStringLiteral("Ctrl+O")},
        {QStringLiteral("saveWorkspace"), QString::fromUtf8("保存完整工作区"), QStringLiteral("Ctrl+Alt+S")},
        {QStringLiteral("loadWorkspace"), QString::fromUtf8("载入完整工作区"), QStringLiteral("Ctrl+Alt+O")},
        {QStringLiteral("showHelp"), QString::fromUtf8("打开离线使用帮助"), QStringLiteral("F1")},
        {QStringLiteral("recompare"), QString::fromUtf8("开始 / 重新比较"), QStringLiteral("F5")},
        {QStringLiteral("recompareAlt"), QString::fromUtf8("快速刷新比较"), QStringLiteral("Ctrl+R")},
        {QStringLiteral("cancelTask"), QString::fromUtf8("取消当前比较任务"), QStringLiteral("Esc")},
        {QStringLiteral("nextDiff"), QString::fromUtf8("跳转到下一处差异"), QStringLiteral("F8")},
        {QStringLiteral("prevDiff"), QString::fromUtf8("跳转到上一处差异"), QStringLiteral("F7")},
        {QStringLiteral("find"), QString::fromUtf8("查找内容"), QStringLiteral("Ctrl+F")},
        {QStringLiteral("replace"), QString::fromUtf8("查找与替换"), QStringLiteral("Ctrl+H")},
        {QStringLiteral("goToLine"), QString::fromUtf8("跳转到行 / 偏移"), QStringLiteral("Ctrl+G")},
        {QStringLiteral("printPreview"), QString::fromUtf8("打印预览 / 导出 PDF"), QStringLiteral("Ctrl+P")},
        {QStringLiteral("copyRight"), QString::fromUtf8("复制到右侧"), QStringLiteral("Ctrl+Alt+Right")},
        {QStringLiteral("copyLeft"), QString::fromUtf8("复制到左侧"), QStringLiteral("Ctrl+Alt+Left")},
        {QStringLiteral("nextDiffFile"), QString::fromUtf8("打开下一差异文件"), QStringLiteral("Ctrl+M")},
        {QStringLiteral("prevDiffFile"), QString::fromUtf8("打开上一差异文件"), QStringLiteral("Ctrl+Alt+M")},
        {QStringLiteral("parentFolder"), QString::fromUtf8("返回父文件夹"), QStringLiteral("Alt+Up")},
        {QStringLiteral("copyRightNext"), QString::fromUtf8("复制到右侧并打开下一差异文件"), QStringLiteral("Alt+Shift+R")},
        {QStringLiteral("copyLeftNext"), QString::fromUtf8("复制到左侧并打开下一差异文件"), QStringLiteral("Alt+Shift+L")},
        {QStringLiteral("folderCompare"), QString::fromUtf8("新建文件夹比较"), QStringLiteral("Ctrl+Shift+D")},
        {QStringLiteral("folderMerge"), QString::fromUtf8("新建三方文件夹合并"), QStringLiteral("Ctrl+Shift+F")},
        {QStringLiteral("textCompare"), QString::fromUtf8("新建文本比较"), QStringLiteral("Ctrl+Shift+T")},
        {QStringLiteral("clipboardCompare"), QString::fromUtf8("新建剪贴板比较"), QStringLiteral("Ctrl+Shift+C")},
        {QStringLiteral("textMerge"), QString::fromUtf8("新建三方文本合并"), QStringLiteral("Ctrl+Shift+G")},
        {QStringLiteral("tableCompare"), QString::fromUtf8("新建表格比较"), QStringLiteral("Ctrl+Shift+B")},
        {QStringLiteral("imageCompare"), QString::fromUtf8("新建图像比较"), QStringLiteral("Ctrl+Shift+I")},
        {QStringLiteral("archiveCompare"), QString::fromUtf8("新建压缩包比较"), QStringLiteral("Ctrl+Shift+Z")},
        {QStringLiteral("executableCompare"), QString::fromUtf8("新建程序版本比较"), QStringLiteral("Ctrl+Shift+V")},
        {QStringLiteral("mediaCompare"), QString::fromUtf8("新建媒体标签比较"), QStringLiteral("Ctrl+Shift+M")},
        {QStringLiteral("registryCompare"), QString::fromUtf8("新建注册表比较"), QStringLiteral("Ctrl+Shift+R")}
    };
}

QString customShortcut(const QString& id)
{
    auto& cache = paletteCache().shortcuts;
    const auto it = cache.constFind(id);
    if (it != cache.constEnd()) {
        return it.value();
    }
    QString val = settingsstore::readCachedValue(QStringLiteral("shortcuts/") + id).toString().trimmed();
    if (val.isEmpty()) {
        for (const auto& def : shortcutDefinitions()) {
            if (def.id == id) {
                val = def.defaultSequence;
                break;
            }
        }
    }
    cache.insert(id, val);
    return val;
}

void setCustomShortcut(const QString& id, const QString& sequence)
{
    const QString trimmed = sequence.trimmed();
    settingsstore::writeCachedValue(QStringLiteral("shortcuts/") + id, trimmed, true);
    paletteCache().shortcuts.remove(id);
}

void resetCustomShortcuts()
{
    settingsstore::removeCachedKey(QStringLiteral("shortcuts"), true);
    paletteCache().shortcuts.clear();
}

QPair<QColor, QColor> checkerboardColors(bool dark)
{
    const Tokens tk = tokens(dark);
    return dark ? qMakePair(tk.elevated, tk.surface) : qMakePair(tk.surface, tk.sunken);
}

QPair<QColor, QColor> regionHighlightColors(bool dark, bool selected)
{
    const Tokens tk = tokens(dark);
    const QColor base = selected ? tk.warning.lighter(dark ? 125 : 118) : tk.warning;
    QColor fill = base;
    fill.setAlpha(selected ? 48 : 24);
    QColor stroke = base;
    stroke.setAlpha(selected ? 240 : 190);
    return qMakePair(fill, stroke);
}

IconId workflowIcon(const QString& workflowId)
{
    const QString id = workflowId.trimmed().toLower();
    if (id == QLatin1String(workflowid::kFolder)) return IconId::FolderCompare;
    if (id == QLatin1String(workflowid::kText)) return IconId::TextCompare;
    if (id == QLatin1String(workflowid::kTextMerge)) return IconId::TextMerge;
    if (id == QLatin1String(workflowid::kFolderMerge)) return IconId::FolderMerge;
    if (id == QLatin1String(workflowid::kTable)) return IconId::TableCompare;
    if (id == QLatin1String(workflowid::kBinary)) return IconId::Binary;
    if (id == QLatin1String(workflowid::kImage)) return IconId::ImageCompare;
    if (id == QLatin1String(workflowid::kArchive)) return IconId::ArchiveCompare;
    if (id == QLatin1String(workflowid::kExecutable)) return IconId::ExecutableCompare;
    if (id == QLatin1String(workflowid::kMedia)) return IconId::MediaCompare;
    if (id == QLatin1String(workflowid::kRegistry)) return IconId::RegistryCompare;
    return IconId::File;
}


QVariantMap themeTokensMap(bool dark)
{
    const Tokens tk = tokens(dark);
    const QColor hoverSurface = dark ? QColor(QStringLiteral("#48484A"))
                                     : QColor(QStringLiteral("#ECECF1"));
    const QColor pressedSurface = dark ? QColor(QStringLiteral("#545458"))
                                       : QColor(QStringLiteral("#E2E2E8"));
    const QColor cardHoverSurface = detail::blendColors(tk.surface, tk.textPrimary, dark ? 0.05 : 0.025);
    const QColor cardShadow = dark ? QColor(0, 0, 0, 96) : QColor(0, 0, 0, 18);
    const QColor dangerSoft = detail::blendColors(tk.surface, tk.danger, dark ? 0.18 : 0.09);
    const QColor dangerBorder = detail::blendColors(blendOver(tk.borderStrong, tk.surface), tk.danger, dark ? 0.50 : 0.40);
    auto toQmlColor = [](const QColor& color) -> QString {
        if (!color.isValid()) {
            return QStringLiteral("transparent");
        }
        return color.alpha() >= 255 ? color.name(QColor::HexRgb) : color.name(QColor::HexArgb);
    };
    return {
        {QStringLiteral("isDark"), dark},
        {QStringLiteral("canvas"), toQmlColor(tk.canvas)},
        {QStringLiteral("sidebar"), toQmlColor(tk.sidebar)},
        {QStringLiteral("surface"), toQmlColor(tk.surface)},
        {QStringLiteral("elevated"), toQmlColor(tk.elevated)},
        {QStringLiteral("sunken"), toQmlColor(tk.sunken)},
        {QStringLiteral("segmentedTrack"), toQmlColor(tk.segmentedTrack)},
        {QStringLiteral("hover"), toQmlColor(hoverSurface)},
        {QStringLiteral("cardHover"), toQmlColor(cardHoverSurface)},
        {QStringLiteral("cardShadow"), toQmlColor(cardShadow)},
        {QStringLiteral("pressed"), toQmlColor(pressedSurface)},
        {QStringLiteral("border"), toQmlColor(tk.border)},
        {QStringLiteral("borderStrong"), toQmlColor(tk.borderStrong)},
        {QStringLiteral("borderOpaque"), toQmlColor(tk.borderOpaque)},
        {QStringLiteral("edgeLight"), toQmlColor(tk.edgeLight)},
        {QStringLiteral("edgeShadow"), toQmlColor(tk.edgeShadow)},
        {QStringLiteral("textPrimary"), toQmlColor(tk.textPrimary)},
        {QStringLiteral("textSecondary"), toQmlColor(tk.textSecondary)},
        {QStringLiteral("textMuted"), toQmlColor(tk.textMuted)},
        {QStringLiteral("textDisabled"), toQmlColor(tk.textDisabled)},
        {QStringLiteral("accent"), toQmlColor(tk.accent)},
        {QStringLiteral("accentFill"), toQmlColor(tk.accentFill)},
        {QStringLiteral("accentHover"), toQmlColor(tk.accentHover)},
        {QStringLiteral("accentPressed"), toQmlColor(tk.accentPressed)},
        {QStringLiteral("accentSoft"), toQmlColor(tk.accentSoft)},
        {QStringLiteral("accentBorder"), toQmlColor(tk.accentBorder)},
        {QStringLiteral("accentForeground"), QStringLiteral("#ffffff")},
        {QStringLiteral("danger"), toQmlColor(tk.danger)},
        {QStringLiteral("dangerText"), toQmlColor(tk.dangerText)},
        {QStringLiteral("dangerSoft"), toQmlColor(dangerSoft)},
        {QStringLiteral("dangerBorder"), toQmlColor(dangerBorder)},
        {QStringLiteral("warning"), toQmlColor(tk.warning)},
        {QStringLiteral("success"), toQmlColor(tk.success)}
    };
}

QPalette buildPalette(bool dark)
{
    const Tokens tk = tokens(dark);
    QPalette palette;
    palette.setColor(QPalette::Window, tk.canvas);
    palette.setColor(QPalette::WindowText, tk.textPrimary);
    palette.setColor(QPalette::Base, tk.surface);
    palette.setColor(QPalette::AlternateBase, dark ? QColor(QStringLiteral("#323236"))
                                                   : QColor(QStringLiteral("#F9F9FB")));
    palette.setColor(QPalette::ToolTipBase, tk.elevated);
    palette.setColor(QPalette::ToolTipText, tk.textPrimary);
    palette.setColor(QPalette::Text, tk.textPrimary);
    palette.setColor(QPalette::PlaceholderText, tk.textDisabled);
    palette.setColor(QPalette::Button, dark ? tk.elevated : tk.surface);
    palette.setColor(QPalette::ButtonText, tk.textPrimary);
    palette.setColor(QPalette::BrightText, Qt::white);
    palette.setColor(QPalette::Link, tk.accent);
    const QColor selectBg = detail::blendColors(tk.surface, tk.accent, dark ? 0.34 : 0.22);
    palette.setColor(QPalette::Highlight, selectBg);
    palette.setColor(QPalette::HighlightedText, tk.textPrimary);
    palette.setColor(QPalette::Mid, tk.borderOpaque);
    palette.setColor(QPalette::Dark, tk.sunken);
    palette.setColor(QPalette::Light, tk.surface);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, tk.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::Text, tk.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, tk.textDisabled);
    return palette;
}

} // namespace apptheme
