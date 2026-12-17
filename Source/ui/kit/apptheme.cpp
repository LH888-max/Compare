#include "apptheme.h"
#include "settingsstore.h"

#include <QApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QLibrary>
#include <QPainter>
#include <QPixmapCache>
#include <QQuickImageProvider>
#include <QSet>
#include <QSettings>
#include <QStyleHints>
#include <QSvgRenderer>
#include <QWidget>
#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace apptheme {

namespace {

constexpr const char* kThemeModeKey = settingsstore::kThemeMode;
constexpr const char* kAccentModeKey = settingsstore::kAccentMode;
constexpr const char* kClassicMenuKey = settingsstore::kClassicMenu;
constexpr const char* kSmoothScrollKey = "ui/smoothScrolling";
constexpr const char* kStartupPageKey = settingsstore::kStartupPage;
constexpr const char* kMonoFontKey = settingsstore::kMonoFontFamily;
constexpr const char* kMonoSizeKey = settingsstore::kMonoFontSize;

struct ThemeCache {
    bool modeValid = false;
    Mode mode = Mode::System;
    bool accentModeValid = false;
    AccentMode accentMode = AccentMode::Brand;
    bool sysAccentValid = false;
    QColor sysAccent;
    bool tokensValid[2] = {false, false};
    Tokens tkCache[2];
    bool monoMetaValid = false;
    bool smoothValid = false;
    bool smoothEnabled = true;
    QString monoFamily;
    int monoSize = -1;
    QString resolvedMono;
    QHash<int, QFont> monoFonts;
};

ThemeCache& themeCache()
{
    static ThemeCache cache;
    return cache;
}

void clearThemeCache()
{
    ThemeCache& c = themeCache();
    c.modeValid = false;
    c.accentModeValid = false;
    c.sysAccentValid = false;
    c.tokensValid[0] = false;
    c.tokensValid[1] = false;
    c.monoMetaValid = false;
    c.monoFonts.clear();
}

const QSet<QString>& fontFamilySet()
{
    static const QSet<QString> families = []() {
        QSet<QString> set;
        for (const QString& f : QFontDatabase::families()) {
            set.insert(f.toLower());
        }
        return set;
    }();
    return families;
}

QString normalizeStartupPage(const QString& page)
{
    const QString lowered = page.trimmed().toLower();
    if (lowered == QLatin1String("binary")
        || lowered == QLatin1String("text")
        || lowered == QLatin1String("folder")) {
        return lowered;
    }
    return QStringLiteral("home");
}

QColor blendColors(const QColor& base, const QColor& overlay, qreal ratio)
{
    const qreal t = std::clamp(ratio, 0.0, 1.0);
    return QColor(
        qRound((base.redF() * (1.0 - t) + overlay.redF() * t) * 255.0),
        qRound((base.greenF() * (1.0 - t) + overlay.greenF() * t) * 255.0),
        qRound((base.blueF() * (1.0 - t) + overlay.blueF() * t) * 255.0));
}

qreal relativeLuminance(const QColor& c)
{
    auto lin = [](qreal v) -> qreal {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

QColor rawSystemAccentColor()
{
#ifdef Q_OS_WIN
    using DwmColorFn = HRESULT(WINAPI*)(DWORD*, BOOL*);
    static DwmColorFn getDwmColor = []() -> DwmColorFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmColorFn>(dwm.resolve("DwmGetColorizationColor"));
    }();
    if (getDwmColor) {
        DWORD argb = 0;
        BOOL opaque = FALSE;
        if (SUCCEEDED(getDwmColor(&argb, &opaque))) {
            const int r = static_cast<int>((argb >> 16) & 0xffu);
            const int g = static_cast<int>((argb >> 8) & 0xffu);
            const int b = static_cast<int>(argb & 0xffu);
            const QColor dwmColor(r, g, b);
            if (dwmColor.isValid() && dwmColor.saturation() >= 18) {
                return dwmColor;
            }
        }
    }
    const QSettings dwmReg(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\DWM"),
        QSettings::NativeFormat);
    const QVariant accentVar = dwmReg.value(QStringLiteral("AccentColor"));
    if (accentVar.isValid()) {
        const quint32 abgr = accentVar.toUInt();
        const QColor c(static_cast<int>(abgr & 0xffu),
                       static_cast<int>((abgr >> 8) & 0xffu),
                       static_cast<int>((abgr >> 16) & 0xffu));
        if (c.isValid() && c.saturation() >= 18) {
            return c;
        }
    }
#endif
    return QColor(QStringLiteral("#2563EB"));
}

QColor clampAccentContrast(const QColor& base, bool dark, bool forFill)
{
    float h = 0.0f;
    float s = 0.0f;
    float l = 0.0f;
    base.toHsl().getHslF(&h, &s, &l);
    if (h < 0.0f) {
        h = 221.0f / 360.0f;
        s = 0.83f;
    }
    s = std::clamp(s, 0.35f, 0.85f);
    if (forFill) {
        float curL = std::clamp(l, 0.38f, 0.50f);
        QColor c = QColor::fromHslF(h, s, curL);
        while (relativeLuminance(c) > 0.22 && curL > 0.25f) {
            curL -= 0.03f;
            c = QColor::fromHslF(h, s, curL);
        }
        return QColor(c.red(), c.green(), c.blue());
    }
    if (dark) {
        const QColor c = QColor::fromHslF(h, std::clamp(s, 0.50f, 0.90f), std::clamp(l, 0.64f, 0.72f));
        return QColor(c.red(), c.green(), c.blue());
    }
    float curL = std::clamp(l, 0.40f, 0.52f);
    QColor c = QColor::fromHslF(h, s, curL);
    while (relativeLuminance(c) > 0.25 && curL > 0.26f) {
        curL -= 0.03f;
        c = QColor::fromHslF(h, s, curL);
    }
    return QColor(c.red(), c.green(), c.blue());
}

bool systemPrefersDark()
{
    if (QGuiApplication::instance()) {
        const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
        if (scheme == Qt::ColorScheme::Dark) {
            return true;
        }
        if (scheme == Qt::ColorScheme::Light) {
            return false;
        }
    }
#ifdef Q_OS_WIN
    const QSettings personalize(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    return personalize.value(QStringLiteral("AppsUseLightTheme"), 1).toInt() == 0;
#else
    return false;
#endif
}
} // namespace

QString modeKey(Mode mode)
{
    switch (mode) {
    case Mode::Light:
        return QStringLiteral("light");
    case Mode::Dark:
        return QStringLiteral("dark");
    case Mode::System:
    default:
        return QStringLiteral("system");
    }
}

Mode parseMode(const QString& key)
{
    const QString lowered = key.trimmed().toLower();
    if (lowered == QLatin1String("light")) {
        return Mode::Light;
    }
    if (lowered == QLatin1String("dark")) {
        return Mode::Dark;
    }
    return Mode::System;
}

Mode currentMode()
{
    ThemeCache& c = themeCache();
    if (!c.modeValid) {
        const QSettings settings = settingsstore::open();
        c.mode = parseMode(settings.value(QString::fromLatin1(kThemeModeKey),
                                          QStringLiteral("system")).toString());
        c.modeValid = true;
    }
    return c.mode;
}

void setMode(Mode mode)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kThemeModeKey), modeKey(mode));
    settings.remove(QStringLiteral("appearance/darkTheme"));
    settings.sync();
    clearThemeCache();
    QPixmapCache::clear();
}

bool isDark(Mode mode)
{
    if (mode == Mode::Dark) {
        return true;
    }
    if (mode == Mode::Light) {
        return false;
    }
    return systemPrefersDark();
}

bool isDark()
{
    return isDark(currentMode());
}

QString accentModeKey(AccentMode mode)
{
    return mode == AccentMode::System ? QStringLiteral("system") : QStringLiteral("brand");
}

AccentMode parseAccentMode(const QString& key)
{
    return key.trimmed().toLower() == QLatin1String("system")
        ? AccentMode::System
        : AccentMode::Brand;
}

AccentMode currentAccentMode()
{
    ThemeCache& c = themeCache();
    if (!c.accentModeValid) {
        const QSettings settings = settingsstore::open();
        c.accentMode = parseAccentMode(settings.value(QString::fromLatin1(kAccentModeKey),
                                                      QStringLiteral("brand")).toString());
        c.accentModeValid = true;
    }
    return c.accentMode;
}

void setAccentMode(AccentMode mode)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kAccentModeKey), accentModeKey(mode));
    settings.sync();
    clearThemeCache();
    QPixmapCache::clear();
}

bool classicMenu()
{
    const QSettings settings = settingsstore::open();
    return settings.value(QString::fromLatin1(kClassicMenuKey), false).toBool();
}

void setClassicMenu(bool enabled)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kClassicMenuKey), enabled);
    settings.sync();
}

QString startupPage()
{
    const QSettings settings = settingsstore::open();
    return normalizeStartupPage(settings.value(QString::fromLatin1(kStartupPageKey),
                                               QStringLiteral("home")).toString());
}

void setStartupPage(const QString& page)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kStartupPageKey), normalizeStartupPage(page));
    settings.sync();
}

bool smoothScrolling()
{
    ThemeCache& c = themeCache();
    if (!c.smoothValid) {
        const QSettings settings = settingsstore::open();
        c.smoothEnabled = settings.value(QString::fromLatin1(kSmoothScrollKey), true).toBool();
        c.smoothValid = true;
    }
    return c.smoothEnabled;
}

void setSmoothScrolling(bool enabled)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kSmoothScrollKey), enabled);
    settings.sync();
    ThemeCache& c = themeCache();
    c.smoothEnabled = enabled;
    c.smoothValid = true;
}

QString monoFontFamily()
{
    const QSettings settings = settingsstore::open();
    return settings.value(QString::fromLatin1(kMonoFontKey)).toString().trimmed();
}

void setMonoFontFamily(const QString& family)
{
    QSettings settings = settingsstore::open();
    if (family.trimmed().isEmpty()) {
        settings.remove(QString::fromLatin1(kMonoFontKey));
    } else {
        settings.setValue(QString::fromLatin1(kMonoFontKey), family.trimmed());
    }
    settings.sync();
    clearThemeCache();
}

int monoFontSize()
{
    const QSettings settings = settingsstore::open();
    const int val = settings.value(QString::fromLatin1(kMonoSizeKey), 10).toInt();
    return qBound(8, val, 24);
}

void setMonoFontSize(int pointSize)
{
    QSettings settings = settingsstore::open();
    settings.setValue(QString::fromLatin1(kMonoSizeKey), qBound(8, pointSize, 24));
    settings.sync();
    clearThemeCache();
}

Tokens tokens(bool dark)
{
    ThemeCache& c = themeCache();
    const int slot = dark ? 1 : 0;
    if (c.tokensValid[slot]) {
        return c.tkCache[slot];
    }

    Tokens tk;
    const bool useSystemAccent = (currentAccentMode() == AccentMode::System);
    QColor sysAccent;
    if (useSystemAccent) {
        if (!c.sysAccentValid) {
            c.sysAccent = rawSystemAccentColor();
            c.sysAccentValid = true;
        }
        sysAccent = c.sysAccent;
    }

    if (dark) {
        tk.canvas = QColor(QStringLiteral("#0F1115"));
        tk.surface = QColor(QStringLiteral("#161920"));
        tk.elevated = QColor(QStringLiteral("#1D212A"));
        tk.sunken = QColor(QStringLiteral("#12151B"));
        tk.border = QColor(QStringLiteral("#262B36"));
        tk.borderStrong = QColor(QStringLiteral("#343B49"));
        tk.textPrimary = QColor(QStringLiteral("#E8ECF4"));
        tk.textSecondary = QColor(QStringLiteral("#CBD5E1"));
        tk.textMuted = QColor(QStringLiteral("#94A3B8"));
        tk.textDisabled = QColor(QStringLiteral("#64748B"));
        tk.accent = useSystemAccent
            ? clampAccentContrast(sysAccent, true, false)
            : QColor(QStringLiteral("#60A5FA"));
        tk.accentFill = useSystemAccent
            ? clampAccentContrast(sysAccent, true, true)
            : QColor(QStringLiteral("#2563EB"));
        tk.accentHover = blendColors(tk.accentFill, Qt::white, 0.14);
        tk.accentPressed = blendColors(tk.accentFill, Qt::black, 0.16);
        tk.accentSoft = blendColors(tk.surface, tk.accent, 0.18);
        tk.accentBorder = blendColors(tk.borderStrong, tk.accent, 0.42);
    } else {
        tk.canvas = QColor(QStringLiteral("#F6F7F9"));
        tk.surface = QColor(QStringLiteral("#FFFFFF"));
        tk.elevated = QColor(QStringLiteral("#F1F4F8"));
        tk.sunken = QColor(QStringLiteral("#ECEFF4"));
        tk.border = QColor(QStringLiteral("#E2E8F0"));
        tk.borderStrong = QColor(QStringLiteral("#CBD5E1"));
        tk.textPrimary = QColor(QStringLiteral("#1E293B"));
        tk.textSecondary = QColor(QStringLiteral("#475569"));
        tk.textMuted = QColor(QStringLiteral("#64748B"));
        tk.textDisabled = QColor(QStringLiteral("#94A3B8"));
        tk.accent = useSystemAccent
            ? clampAccentContrast(sysAccent, false, false)
            : QColor(QStringLiteral("#2563EB"));
        tk.accentFill = useSystemAccent
            ? clampAccentContrast(sysAccent, false, true)
            : QColor(QStringLiteral("#2563EB"));
        tk.accentHover = blendColors(tk.accentFill, Qt::black, 0.12);
        tk.accentPressed = blendColors(tk.accentFill, Qt::black, 0.24);
        tk.accentSoft = blendColors(tk.surface, tk.accent, 0.11);
        tk.accentBorder = blendColors(tk.borderStrong, tk.accent, 0.45);
    }
    c.tkCache[slot] = tk;
    c.tokensValid[slot] = true;
    return tk;
}

QColor accentColor(bool dark)
{
    return tokens(dark).accent;
}

QColor accentSoftColor(bool dark)
{
    return tokens(dark).accentSoft;
}

QFont monoFont(int pointSize)
{
    ThemeCache& c = themeCache();
    if (!c.monoMetaValid) {
        const QSettings settings = settingsstore::open();
        c.monoFamily = settings.value(QString::fromLatin1(kMonoFontKey)).toString().trimmed();
        c.monoSize = settings.value(QString::fromLatin1(kMonoSizeKey), -1).toInt();

        const QFont systemFixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        QString chosenFamily = systemFixed.family();
        const QSet<QString>& families = fontFamilySet();
        const QStringList preferred = {
            c.monoFamily,
            QStringLiteral("Cascadia Mono"),
            QStringLiteral("JetBrains Mono"),
            QStringLiteral("Consolas")
        };
        for (const QString& candidate : preferred) {
            if (!candidate.isEmpty() && families.contains(candidate.toLower())) {
                chosenFamily = candidate;
                break;
            }
        }
        c.resolvedMono = chosenFamily;
        c.monoMetaValid = true;
    }

    int targetSize = pointSize > 0 ? pointSize : c.monoSize;
    if (targetSize <= 0) {
        const QFont systemFixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        targetSize = systemFixed.pointSize() > 0 ? systemFixed.pointSize() : 10;
    }
    auto it = c.monoFonts.constFind(targetSize);
    if (it != c.monoFonts.constEnd()) {
        return it.value();
    }

    QFont font(c.resolvedMono, targetSize);
    font.setFamilies(QStringList{
        c.resolvedMono,
        QStringLiteral("Cascadia Mono"),
        QStringLiteral("JetBrains Mono"),
        QStringLiteral("Consolas"),
        QStringLiteral("Microsoft YaHei UI")
    });
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    c.monoFonts.insert(targetSize, font);
    return font;
}

QPalette buildPalette(bool dark)
{
    clearThemeCache();
    const Tokens tk = tokens(dark);
    QPalette palette;
    palette.setColor(QPalette::Window, tk.canvas);
    palette.setColor(QPalette::WindowText, tk.textPrimary);
    palette.setColor(QPalette::Base, tk.surface);
    palette.setColor(QPalette::AlternateBase, tk.elevated);
    palette.setColor(QPalette::ToolTipBase, tk.elevated);
    palette.setColor(QPalette::ToolTipText, tk.textPrimary);
    palette.setColor(QPalette::Text, tk.textPrimary);
    palette.setColor(QPalette::PlaceholderText, tk.textMuted);
    palette.setColor(QPalette::Button, dark ? tk.elevated : tk.surface);
    palette.setColor(QPalette::ButtonText, tk.textPrimary);
    palette.setColor(QPalette::BrightText, Qt::white);
    palette.setColor(QPalette::Link, tk.accent);
    const QColor selectBg = blendColors(tk.surface, tk.accent, dark ? 0.34 : 0.24);
    palette.setColor(QPalette::Highlight, selectBg);
    palette.setColor(QPalette::HighlightedText, tk.textPrimary);
    palette.setColor(QPalette::Mid, tk.border);
    palette.setColor(QPalette::Dark, tk.sunken);
    palette.setColor(QPalette::Light, tk.surface);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, tk.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::Text, tk.textDisabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, tk.textDisabled);
    return palette;
}

static QString diffRoleKey(DiffColorRole role)
{
    switch (role) {
    case DiffColorRole::Equal: return QStringLiteral("equal");
    case DiffColorRole::Different: return QStringLiteral("different");
    case DiffColorRole::LeftOnly: return QStringLiteral("leftOnly");
    case DiffColorRole::RightOnly: return QStringLiteral("rightOnly");
    case DiffColorRole::Conflict: return QStringLiteral("conflict");
    case DiffColorRole::MinorDiff: return QStringLiteral("minorDiff");
    }
    return QStringLiteral("different");
}

QColor defaultDiffColor(DiffColorRole role, bool dark)
{
    switch (role) {
    case DiffColorRole::Equal:     return dark ? QColor(24, 48, 36) : QColor(225, 245, 230);
    case DiffColorRole::Different: return dark ? QColor(68, 32, 38) : QColor(255, 224, 228);
    case DiffColorRole::LeftOnly:  return dark ? QColor(58, 42, 24) : QColor(255, 236, 208);
    case DiffColorRole::RightOnly: return dark ? QColor(26, 48, 72) : QColor(218, 238, 255);
    case DiffColorRole::Conflict:  return dark ? QColor(82, 34, 58) : QColor(255, 214, 236);
    case DiffColorRole::MinorDiff: return dark ? QColor(42, 46, 56) : QColor(238, 242, 248);
    }
    return dark ? QColor(68, 32, 38) : QColor(255, 224, 228);
}

static QHash<int, QColor>& diffColorCache()
{
    static QHash<int, QColor> cache;
    return cache;
}

QColor diffColor(DiffColorRole role, bool dark)
{
    const int cacheKey = (static_cast<int>(role) << 1) | (dark ? 1 : 0);
    auto& cache = diffColorCache();
    const auto it = cache.constFind(cacheKey);
    if (it != cache.constEnd()) {
        return it.value();
    }
    QSettings s = settingsstore::open();
    const QString key = QStringLiteral("diffPalette/%1/%2")
                            .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                 diffRoleKey(role));
    const QString hex = s.value(key).toString().trimmed();
    const QColor c(hex);
    const QColor resolved = c.isValid() ? c : defaultDiffColor(role, dark);
    cache.insert(cacheKey, resolved);
    return resolved;
}

void setDiffColor(DiffColorRole role, const QColor& color, bool dark)
{
    if (!color.isValid()) return;
    QSettings s = settingsstore::open();
    const QString key = QStringLiteral("diffPalette/%1/%2")
                            .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                 diffRoleKey(role));
    s.setValue(key, color.name(QColor::HexRgb));
    s.sync();
    diffColorCache().clear();
}

void resetDiffColors()
{
    QSettings s = settingsstore::open();
    s.remove(QStringLiteral("diffPalette"));
    s.sync();
    diffColorCache().clear();
}

QVector<ShortcutEntry> shortcutDefinitions()
{
    return {
        {QStringLiteral("cmdPalette"), QString::fromUtf8("打开全局命令面板"), QStringLiteral("Ctrl+K")},
        {QStringLiteral("newWindow"), QString::fromUtf8("新建独立窗口"), QStringLiteral("Ctrl+N")},
        {QStringLiteral("recompare"), QString::fromUtf8("开始 / 重新比较"), QStringLiteral("F5")},
        {QStringLiteral("cancelTask"), QString::fromUtf8("取消当前比较任务"), QStringLiteral("Esc")},
        {QStringLiteral("nextDiff"), QString::fromUtf8("跳转到下一处差异"), QStringLiteral("F8")},
        {QStringLiteral("prevDiff"), QString::fromUtf8("跳转到上一处差异"), QStringLiteral("F7")},
        {QStringLiteral("find"), QString::fromUtf8("查找内容"), QStringLiteral("Ctrl+F")},
        {QStringLiteral("replace"), QString::fromUtf8("查找与替换"), QStringLiteral("Ctrl+H")},
        {QStringLiteral("goToLine"), QString::fromUtf8("跳转到行 / 偏移"), QStringLiteral("Ctrl+G")},
        {QStringLiteral("printPreview"), QString::fromUtf8("打印预览 / 导出 PDF"), QStringLiteral("Ctrl+P")},
        {QStringLiteral("folderCompare"), QString::fromUtf8("新建文件夹比较"), QStringLiteral("Ctrl+Shift+D")},
        {QStringLiteral("textCompare"), QString::fromUtf8("新建文本比较"), QStringLiteral("Ctrl+Shift+T")},
        {QStringLiteral("clipboardCompare"), QString::fromUtf8("新建剪贴板比较"), QStringLiteral("Ctrl+Shift+C")}
    };
}

QString customShortcut(const QString& id)
{
    QSettings s = settingsstore::open();
    const QString val = s.value(QStringLiteral("shortcuts/") + id).toString().trimmed();
    if (!val.isEmpty()) return val;
    for (const auto& def : shortcutDefinitions()) {
        if (def.id == id) return def.defaultSequence;
    }
    return QString();
}

void setCustomShortcut(const QString& id, const QString& sequence)
{
    QSettings s = settingsstore::open();
    s.setValue(QStringLiteral("shortcuts/") + id, sequence.trimmed());
    s.sync();
}

void resetCustomShortcuts()
{
    QSettings s = settingsstore::open();
    s.remove(QStringLiteral("shortcuts"));
    s.sync();
}

void invalidateCaches()
{
    clearThemeCache();
    diffColorCache().clear();
}

} // namespace apptheme
