#include "apptheme.h"

#include <QApplication>
#include <QGuiApplication>
#include <QIconEngine>
#include <QLibrary>
#include <QPainter>
#include <QPixmapCache>
#include <QQuickImageProvider>
#include <QSettings>
#include <QStyleHints>
#include <QSvgRenderer>
#include <QWidget>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace apptheme {

namespace {

constexpr const char* kSettingsOrg = "LiHao";
constexpr const char* kSettingsApp = "Compare";
constexpr const char* kThemeModeKey = "appearance/themeMode";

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

QString svgBodyForName(const QString& name)
{
    if (name == QLatin1String("home")) {
        return QStringLiteral(
            "<path d='M3 10.5L12 3l9 7.5'/>"
            "<path d='M5 9.5V20h5v-6h4v6h5V9.5'/>");
    }
    if (name == QLatin1String("sessions")) {
        return QStringLiteral(
            "<rect x='3' y='4' width='18' height='6' rx='1.5'/>"
            "<rect x='3' y='14' width='18' height='6' rx='1.5'/>"
            "<path d='M7 7h.01M7 17h.01'/>");
    }
    if (name == QLatin1String("settings")) {
        return QStringLiteral(
            "<circle cx='12' cy='12' r='3'/>"
            "<path d='M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06"
            "a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09"
            "a1.65 1.65 0 0 0-1-1.51 1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83"
            "l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09"
            "a1.65 1.65 0 0 0 1.51-1 1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83"
            "l.06.06a1.65 1.65 0 0 0 1.82.33h.01a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09"
            "a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83"
            "l-.06.06a1.65 1.65 0 0 0-.33 1.82v.01a1.65 1.65 0 0 0 1.51 1H21a2 2 0 1 1 0 4h-.09"
            "a1.65 1.65 0 0 0-1.51 1z'/>");
    }
    if (name == QLatin1String("help")) {
        return QStringLiteral(
            "<circle cx='12' cy='12' r='9'/>"
            "<path d='M9.5 9.2a2.6 2.6 0 0 1 5 1c0 1.8-2.5 2.2-2.5 3.6'/>"
            "<path d='M12 17h.01'/>");
    }
    if (name == QLatin1String("info")) {
        return QStringLiteral(
            "<circle cx='12' cy='12' r='9'/>"
            "<path d='M12 16v-4.5'/>"
            "<path d='M12 8h.01'/>");
    }
    if (name == QLatin1String("sun")) {
        return QStringLiteral(
            "<circle cx='12' cy='12' r='4'/>"
            "<path d='M12 2.5v2M12 19.5v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41"
            "M2.5 12h2M19.5 12h2M4.93 19.07l1.41-1.41M17.66 6.34l1.41-1.41'/>");
    }
    if (name == QLatin1String("moon")) {
        return QStringLiteral(
            "<path d='M20.5 14.5A8.5 8.5 0 0 1 9.5 3.5a8.5 8.5 0 1 0 11 11z'/>");
    }
    if (name == QLatin1String("monitor")) {
        return QStringLiteral(
            "<rect x='3' y='4' width='18' height='12' rx='2'/>"
            "<path d='M8 20h8M12 16v4'/>");
    }
    if (name == QLatin1String("open")) {
        return QStringLiteral(
            "<path d='M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v1H3V7z'/>"
            "<path d='M3 10h18l-1.5 8a2 2 0 0 1-2 1.5H6.5a2 2 0 0 1-2-1.5L3 10z'/>");
    }
    if (name == QLatin1String("save")) {
        return QStringLiteral(
            "<path d='M5 3h11l4 4v13a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z'/>"
            "<path d='M8 3v5h7V3'/>"
            "<rect x='7' y='13' width='10' height='7' rx='1'/>");
    }
    if (name == QLatin1String("folder")) {
        return QStringLiteral(
            "<path d='M3 6.5A1.5 1.5 0 0 1 4.5 5H9l2 2h8.5A1.5 1.5 0 0 1 21 8.5v9"
            "a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 17.5v-11z'/>");
    }
    if (name == QLatin1String("file")) {
        return QStringLiteral(
            "<path d='M6 3h8l5 5v12a1 1 0 0 1-1 1H6a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z'/>"
            "<path d='M14 3v5h5'/>");
    }
    if (name == QLatin1String("reset")) {
        return QStringLiteral(
            "<path d='M3 12a9 9 0 1 0 3-6.7L3 8'/>"
            "<path d='M3 3v5h5'/>");
    }
    if (name == QLatin1String("binary")) {
        return QStringLiteral(
            "<rect x='4' y='4' width='6' height='7' rx='1.5'/>"
            "<rect x='14' y='13' width='6' height='7' rx='1.5'/>"
            "<path d='M15 4h2v7M15 11h4'/>"
            "<path d='M5 13h2v7M5 20h4'/>");
    }
    if (name == QLatin1String("foldercompare") || name == QLatin1String("folder_compare")) {
        return QStringLiteral(
            "<path d='M3 6.5A1.5 1.5 0 0 1 4.5 5H9l2 2h8.5A1.5 1.5 0 0 1 21 8.5v9"
            "a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 17.5v-11z'/>"
            "<path d='M12 10v6M9.5 13h5'/>");
    }
    if (name == QLatin1String("text") || name == QLatin1String("textcompare")) {
        return QStringLiteral(
            "<rect x='3.5' y='4' width='17' height='16' rx='2'/>"
            "<path d='M12 4v16M6.5 9h3M6.5 13h3M14.5 9h3M14.5 13h3'/>");
    }
    if (name == QLatin1String("merge") || name == QLatin1String("textmerge")) {
        return QStringLiteral(
            "<circle cx='6' cy='6' r='2.5'/>"
            "<circle cx='18' cy='6' r='2.5'/>"
            "<circle cx='12' cy='18' r='2.5'/>"
            "<path d='M6 8.5c0 3 6 3 6 7M18 8.5c0 3-6 3-6 7'/>");
    }
    if (name == QLatin1String("foldermerge")) {
        return QStringLiteral(
            "<path d='M3 6.5A1.5 1.5 0 0 1 4.5 5H9l2 2h8.5A1.5 1.5 0 0 1 21 8.5v9"
            "a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 17.5v-11z'/>"
            "<path d='M9 11l3 3 3-3M12 14v3'/>");
    }
    if (name == QLatin1String("image") || name == QLatin1String("imagecompare")) {
        return QStringLiteral(
            "<rect x='3' y='4' width='18' height='16' rx='2'/>"
            "<circle cx='8.5' cy='9' r='1.5'/>"
            "<path d='M21 16l-5-5-4 4-2.5-2.5L4 18'/>");
    }
    if (name == QLatin1String("archive") || name == QLatin1String("archivecompare")) {
        return QStringLiteral(
            "<rect x='3' y='4' width='18' height='5' rx='1.5'/>"
            "<path d='M5 9v10a1.5 1.5 0 0 0 1.5 1.5h11A1.5 1.5 0 0 0 19 19V9'/>"
            "<path d='M10 13h4'/>");
    }
    if (name == QLatin1String("table") || name == QLatin1String("tablecompare")) {
        return QStringLiteral(
            "<rect x='3' y='4' width='18' height='16' rx='2'/>"
            "<path d='M3 9.5h18M3 14.5h18M9.5 9.5V20M15 9.5V20'/>");
    }
    if (name == QLatin1String("executable") || name == QLatin1String("executablecompare")) {
        return QStringLiteral(
            "<rect x='7' y='7' width='10' height='10' rx='1.5'/>"
            "<path d='M9 3v4M15 3v4M9 17v4M15 17v4M3 9h4M3 15h4M17 9h4M17 15h4'/>");
    }
    if (name == QLatin1String("media") || name == QLatin1String("mediacompare")) {
        return QStringLiteral(
            "<path d='M9 17V6l11-2v11'/>"
            "<circle cx='6.5' cy='17.5' r='2.5'/>"
            "<circle cx='17.5' cy='15.5' r='2.5'/>");
    }
    if (name == QLatin1String("registry") || name == QLatin1String("registrycompare")) {
        return QStringLiteral(
            "<path d='M4 6h16M4 12h16M4 18h16'/>"
            "<circle cx='9' cy='6' r='2'/>"
            "<circle cx='15' cy='12' r='2'/>"
            "<circle cx='10' cy='18' r='2'/>");
    }
    if (name == QLatin1String("play")) {
        return QStringLiteral("<polygon points='6,4 20,12 6,20'/>");
    }
    if (name == QLatin1String("cancel")) {
        return QStringLiteral("<path d='M6 6l12 12M18 6L6 18'/>");
    }
    if (name == QLatin1String("reload")) {
        return QStringLiteral(
            "<path d='M20 12a8 8 0 1 1-2.34-5.66L20 8.5'/>"
            "<path d='M20 3.5v5h-5'/>");
    }
    if (name == QLatin1String("swap")) {
        return QStringLiteral(
            "<path d='M7 8h13M16 4l4 4-4 4'/>"
            "<path d='M17 16H4M8 12l-4 4 4 4'/>");
    }
    if (name == QLatin1String("prevdiff")) {
        return QStringLiteral("<path d='M18 15l-6-6-6 6'/>");
    }
    if (name == QLatin1String("nextdiff")) {
        return QStringLiteral("<path d='M6 9l6 6 6-6'/>");
    }
    if (name == QLatin1String("copyright")) {
        return QStringLiteral("<path d='M5 12h14M13 6l6 6-6 6'/>");
    }
    if (name == QLatin1String("copyleft")) {
        return QStringLiteral("<path d='M19 12H5M11 6l-6 6 6 6'/>");
    }
    if (name == QLatin1String("expandall")) {
        return QStringLiteral("<path d='M7 7l5 5 5-5M7 13l5 5 5-5'/>");
    }
    if (name == QLatin1String("collapseall")) {
        return QStringLiteral("<path d='M7 17l5-5 5 5M7 11l5-5 5 5'/>");
    }
    if (name == QLatin1String("sync")) {
        return QStringLiteral(
            "<path d='M20 7h-5V2'/>"
            "<path d='M4 17h5v5'/>"
            "<path d='M5.5 11A7 7 0 0 1 18.4 6.5'/>"
            "<path d='M18.5 13A7 7 0 0 1 5.6 17.5'/>");
    }
    if (name == QLatin1String("filterall")) {
        return QStringLiteral("<path d='M4 7h16M4 12h16M4 17h16'/>");
    }
    if (name == QLatin1String("filterdiff")) {
        return QStringLiteral(
            "<path d='M5 9h14M5 15h14M16 5L8 19'/>");
    }
    if (name == QLatin1String("filtersame")) {
        return QStringLiteral(
            "<path d='M5 9h14M5 15h14'/>");
    }
    if (name == QLatin1String("filtercontext")) {
        return QStringLiteral(
            "<path d='M4 6h16M7 12h10M4 18h16'/>");
    }
    if (name == QLatin1String("filterminor")) {
        return QStringLiteral(
            "<path d='M12 4l2.2 4.8L19 11l-4.8 2.2L12 18l-2.2-4.8L5 11l4.8-2.2z'/>");
    }
    if (name == QLatin1String("rules")) {
        return QStringLiteral(
            "<path d='M4 7h10M18 7h2M4 12h4M12 12h8M4 17h12M20 17h0'/>"
            "<circle cx='16' cy='7' r='2'/>"
            "<circle cx='10' cy='12' r='2'/>"
            "<circle cx='18' cy='17' r='2'/>");
    }
    if (name == QLatin1String("format")) {
        return QStringLiteral(
            "<path d='M8 7L3 12l5 5M16 7l5 5-5 5M13.5 5l-3 14'/>");
    }
    if (name == QLatin1String("structure")) {
        return QStringLiteral(
            "<path d='M5 5h6v4H5zM13 10h6v4h-6zM13 16h6v4h-6z'/>"
            "<path d='M8 9v9h5M8 12h5'/>");
    }
    if (name == QLatin1String("upload")) {
        return QStringLiteral(
            "<path d='M12 16V5M7.5 9.5L12 5l4.5 4.5'/>"
            "<path d='M4 16v2.5A1.5 1.5 0 0 0 5.5 20h13a1.5 1.5 0 0 0 1.5-1.5V16'/>");
    }
    if (name == QLatin1String("clipboard")) {
        return QStringLiteral(
            "<rect x='9' y='3' width='6' height='4' rx='1'/>"
            "<path d='M9 5H6.5A1.5 1.5 0 0 0 5 6.5v13A1.5 1.5 0 0 0 6.5 21h11a1.5 1.5 0 0 0 1.5-1.5v-13A1.5 1.5 0 0 0 17.5 5H15'/>"
            "<path d='M9 12h6M9 16h4'/>");
    }
    return QStringLiteral("<circle cx='12' cy='12' r='7'/>");
}

QByteArray buildSvgBytes(const QString& name, const QColor& color)
{
    const QString stroke = color.name(QColor::HexRgb);
    const QString opacity = QString::number(color.alphaF(), 'f', 2);
    const QString svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' "
        "fill='none' stroke='%1' stroke-opacity='%2' stroke-width='1.85' "
        "stroke-linecap='round' stroke-linejoin='round'>%3</svg>")
        .arg(stroke, opacity, svgBodyForName(name));
    return svg.toUtf8();
}

QColor resolveIconColor(QIcon::Mode mode, QIcon::State state, const QColor& tint)
{
    if (tint.isValid()) {
        QColor result = tint;
        if (mode == QIcon::Disabled) {
            result.setAlphaF(0.40);
        }
        return result;
    }
    const bool dark = isDark();
    if (mode == QIcon::Disabled) {
        return dark ? QColor(QStringLiteral("#5d6775")) : QColor(QStringLiteral("#9aa4b2"));
    }
    if (mode == QIcon::Selected || state == QIcon::On) {
        return dark ? QColor(QStringLiteral("#60cdff")) : QColor(QStringLiteral("#0067c0"));
    }
    if (mode == QIcon::Active) {
        return dark ? QColor(QStringLiteral("#f0f6fc")) : QColor(QStringLiteral("#005a9e"));
    }
    return dark ? QColor(QStringLiteral("#dce3ec")) : QColor(QStringLiteral("#2c3440"));
}

class SvgIconEngine : public QIconEngine {
public:
    SvgIconEngine(QString name, QColor tint)
        : name_(std::move(name)), tint_(tint)
    {
    }

    void paint(QPainter* painter,
               const QRect& rect,
               QIcon::Mode mode,
               QIcon::State state) override
    {
        if (!painter || rect.isEmpty()) {
            return;
        }
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        const QPixmap pm = renderIcon(name_, rect.size(), resolveIconColor(mode, state, tint_), dpr);
        painter->drawPixmap(rect, pm);
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
        return renderIcon(name_, size, resolveIconColor(mode, state, tint_), dpr);
    }

    QIconEngine* clone() const override
    {
        return new SvgIconEngine(name_, tint_);
    }

private:
    QString name_;
    QColor tint_;
};

class ThemeIconProvider : public QQuickImageProvider {
public:
    ThemeIconProvider()
        : QQuickImageProvider(QQuickImageProvider::Pixmap)
    {
    }

    QPixmap requestPixmap(const QString& id, QSize* size, const QSize& requestedSize) override
    {
        const QStringList parts = id.split(QLatin1Char('/'));
        const QString name = parts.value(0);
        QColor color;
        if (parts.size() >= 2 && !parts.at(1).isEmpty()) {
            const QString rawColor = parts.at(1).startsWith(QLatin1Char('#'))
                ? parts.at(1)
                : QLatin1Char('#') + parts.at(1);
            color = QColor(rawColor);
        }
        if (!color.isValid()) {
            color = isDark() ? QColor(QStringLiteral("#dce3ec")) : QColor(QStringLiteral("#2c3440"));
        }
        const QSize target = requestedSize.isValid() && !requestedSize.isEmpty()
            ? requestedSize
            : QSize(24, 24);
        if (size) {
            *size = target;
        }
        const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
        return renderIcon(name, target, color, dpr);
    }
};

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
    const QSettings settings(QSettings::defaultFormat(),
                             QSettings::UserScope,
                             QString::fromLatin1(kSettingsOrg),
                             QString::fromLatin1(kSettingsApp));
    return parseMode(settings.value(QString::fromLatin1(kThemeModeKey),
                                    QStringLiteral("system")).toString());
}

void setMode(Mode mode)
{
    QSettings settings(QSettings::defaultFormat(),
                       QSettings::UserScope,
                       QString::fromLatin1(kSettingsOrg),
                       QString::fromLatin1(kSettingsApp));
    settings.setValue(QString::fromLatin1(kThemeModeKey), modeKey(mode));
    settings.remove(QStringLiteral("appearance/darkTheme"));
    settings.sync();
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

QPalette buildPalette(bool dark)
{
    QPalette palette;
    if (dark) {
        const QColor windowBg(QStringLiteral("#16191e"));
        const QColor surfaceBg(QStringLiteral("#1e222a"));
        const QColor altBg(QStringLiteral("#232833"));
        const QColor buttonBg(QStringLiteral("#262b36"));
        const QColor textPrimary(QStringLiteral("#e6edf3"));
        const QColor textMuted(QStringLiteral("#8b949e"));
        const QColor textDisabled(QStringLiteral("#606a78"));
        const QColor borderMid(QStringLiteral("#303642"));
        const QColor accent(QStringLiteral("#0078d4"));
        const QColor accentLight(QStringLiteral("#4cc2ff"));

        palette.setColor(QPalette::Window, windowBg);
        palette.setColor(QPalette::WindowText, textPrimary);
        palette.setColor(QPalette::Base, surfaceBg);
        palette.setColor(QPalette::AlternateBase, altBg);
        palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#252a34")));
        palette.setColor(QPalette::ToolTipText, textPrimary);
        palette.setColor(QPalette::Text, textPrimary);
        palette.setColor(QPalette::PlaceholderText, textMuted);
        palette.setColor(QPalette::Button, buttonBg);
        palette.setColor(QPalette::ButtonText, textPrimary);
        palette.setColor(QPalette::BrightText, Qt::white);
        palette.setColor(QPalette::Link, accentLight);
        palette.setColor(QPalette::Highlight, accent);
        palette.setColor(QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::Mid, borderMid);
        palette.setColor(QPalette::Dark, QColor(QStringLiteral("#101318")));
        palette.setColor(QPalette::Light, QColor(QStringLiteral("#363e4a")));

        palette.setColor(QPalette::Disabled, QPalette::WindowText, textDisabled);
        palette.setColor(QPalette::Disabled, QPalette::Text, textDisabled);
        palette.setColor(QPalette::Disabled, QPalette::ButtonText, textDisabled);
    } else {
        const QColor windowBg(QStringLiteral("#f3f4f6"));
        const QColor surfaceBg(QStringLiteral("#ffffff"));
        const QColor altBg(QStringLiteral("#f8fafc"));
        const QColor buttonBg(QStringLiteral("#ffffff"));
        const QColor textPrimary(QStringLiteral("#1a1f26"));
        const QColor textMuted(QStringLiteral("#64748b"));
        const QColor textDisabled(QStringLiteral("#9aa4b2"));
        const QColor borderMid(QStringLiteral("#d8dee6"));
        const QColor accent(QStringLiteral("#0067c0"));

        palette.setColor(QPalette::Window, windowBg);
        palette.setColor(QPalette::WindowText, textPrimary);
        palette.setColor(QPalette::Base, surfaceBg);
        palette.setColor(QPalette::AlternateBase, altBg);
        palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#ffffff")));
        palette.setColor(QPalette::ToolTipText, textPrimary);
        palette.setColor(QPalette::Text, textPrimary);
        palette.setColor(QPalette::PlaceholderText, textMuted);
        palette.setColor(QPalette::Button, buttonBg);
        palette.setColor(QPalette::ButtonText, textPrimary);
        palette.setColor(QPalette::BrightText, Qt::white);
        palette.setColor(QPalette::Link, accent);
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#dceaf8")));
        palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#0f3a66")));
        palette.setColor(QPalette::Mid, borderMid);
        palette.setColor(QPalette::Dark, QColor(QStringLiteral("#c5ced8")));
        palette.setColor(QPalette::Light, Qt::white);

        palette.setColor(QPalette::Disabled, QPalette::WindowText, textDisabled);
        palette.setColor(QPalette::Disabled, QPalette::Text, textDisabled);
        palette.setColor(QPalette::Disabled, QPalette::ButtonText, textDisabled);
    }
    return palette;
}

QString buildStyleSheet(bool dark)
{
    if (dark) {
        return QStringLiteral(
            "QWidget { font-family: 'Microsoft YaHei UI', 'Segoe UI'; font-size: 9pt; color: #e6edf3; }"
            "QMainWindow, QDialog { background: #16191e; color: #e6edf3; }"
            "QToolTip { background: #252a34; color: #e6edf3; border: 1px solid #3c4554; border-radius: 6px; padding: 4px 8px; }"
            "QMenuBar { background: #16191e; color: #dce3ec; border-bottom: 1px solid #262c35; padding: 2px 6px; }"
            "QMenuBar::item { padding: 4px 9px; border-radius: 5px; background: transparent; }"
            "QMenuBar::item:selected { background: #262d38; color: #ffffff; }"
            "QMenu { background: #20252e; color: #e6edf3; border: 1px solid #343c4a; border-radius: 8px; padding: 4px; }"
            "QMenu::item { padding: 6px 28px 6px 12px; border-radius: 5px; }"
            "QMenu::item:selected { background: #29384a; color: #60cdff; }"
            "QMenu::item:disabled { color: #606a78; }"
            "QMenu::separator { height: 1px; background: #2f3744; margin: 4px 8px; }"
            "QTabWidget::pane { background: #1e222a; border: 1px solid #2c323c; border-radius: 6px; }"
            "QTabBar::tab { background: transparent; color: #9aa4b2; border: 0; border-bottom: 2px solid transparent; padding: 6px 14px; }"
            "QTabBar::tab:hover { color: #e6edf3; background: #222730; border-top-left-radius: 6px; border-top-right-radius: 6px; }"
            "QTabBar::tab:selected { color: #60cdff; border-bottom: 2px solid #4cc2ff; font-weight: 600; }"
            "QTextEdit, QPlainTextEdit, QTextBrowser { background: #1e222a; color: #e6edf3; border: 1px solid #2d333d; border-radius: 6px; padding: 5px; selection-background-color: #1f4b78; selection-color: #ffffff; }"
            "QToolBar#mainToolBar { background: #1b1f26; border: 0; border-bottom: 1px solid #262c35; spacing: 3px; padding: 3px 8px; }"
            "QToolBar#mainToolBar::separator { width: 1px; background: #2d333d; margin: 4px 4px; }"
            "QToolBar#mainToolBar QToolButton { min-height: 24px; border: 1px solid transparent; border-radius: 6px; padding: 2px 7px; font-size: 8.5pt; color: #dce3ec; background: transparent; }"
            "QToolBar#mainToolBar QToolButton:hover:enabled { background: #272d38; border-color: #363f4e; color: #ffffff; }"
            "QToolBar#mainToolBar QToolButton:pressed:enabled { background: #1f3347; border-color: #3a5d80; }"
            "QToolBar#mainToolBar QToolButton:checked:enabled { background: #1c3147; color: #60cdff; border-color: #2f5c87; }"
            "QToolBar#mainToolBar QToolButton:disabled { background: transparent; color: #5d6775; border-color: transparent; }"
            "QTabBar#sessionTabs { background: #14171c; border-bottom: 1px solid #262c35; }"
            "QTabBar#sessionTabs::tab { background: transparent; color: #9aa4b2; border: 1px solid transparent; border-bottom: 0; border-top-left-radius: 6px; border-top-right-radius: 6px; min-width: 144px; padding: 3px 14px; margin-left: 4px; margin-top: 1px; }"
            "QTabBar#sessionTabs::tab:hover:!selected { background: #1d2129; color: #e6edf3; }"
            "QTabBar#sessionTabs::tab:selected { background: #1e222a; color: #60cdff; border-color: #2c323c; border-top: 2px solid #4cc2ff; padding-top: 2px; font-weight: 600; }"
            "QFrame#pathFrame { background: #1b1f26; border-bottom: 1px solid #262c35; }"
            "QFrame#leftPathPane, QFrame#rightPathPane { background: transparent; border: 0; }"
            "QFrame#pathPane { background: #222730; border: 1px solid #313845; border-radius: 6px; }"
            "QWidget[compareShellSection=\"header\"] { background: #1b1f26; }"
            "QWidget[compareShellSection=\"command\"] { background: #1b1f26; border-bottom: 1px solid #262c35; }"
            "QWidget[compareShellSection=\"path\"] { background: #1b1f26; border-bottom: 1px solid #262c35; }"
            "QWidget[compareShellSection=\"content\"] { background: #16191e; }"
            "QWidget[compareShellSection=\"status\"], QWidget#sessionStatusBar { background: #181c22; border-top: 1px solid #262c35; }"
            "QFrame#textStatusBar { background: #181c22; border-top: 1px solid #262c35; border-left: 0; border-right: 0; border-bottom: 0; }"
            "QLabel[sessionPathLabel=\"true\"] { color: #cbd5e1; font-weight: 600; }"
            "QLineEdit[sessionPathEdit=\"true\"], QComboBox[sessionPathEdit=\"true\"] { border-radius: 6px; padding-left: 7px; padding-right: 7px; }"
            "QAbstractButton[sessionPathBrowse=\"true\"] { min-height: 24px; padding-left: 9px; padding-right: 9px; }"
            "QLabel#sideBadge, QLabel#folderLeftPathSideBadge, QLabel#textLeftPathSideBadge { background: #0078d4; color: #ffffff; border-radius: 5px; font-weight: 700; min-width: 22px; max-width: 22px; qproperty-alignment: AlignCenter; }"
            "QLabel#folderRightPathSideBadge, QLabel#textRightPathSideBadge { background: #0d9488; color: #ffffff; border-radius: 5px; font-weight: 700; min-width: 22px; max-width: 22px; qproperty-alignment: AlignCenter; }"
            "QFrame#ruleFrame { background: #1b1f26; border-bottom: 1px solid #262c35; }"
            "QWidget[sessionSection=\"commandBar\"] QPushButton, QWidget[sessionSection=\"commandBar\"] QToolButton { min-width: 0px; min-height: 24px; border-radius: 6px; padding: 2px 6px; }"
            "QFrame#legendFrame { background: #181c22; border-bottom: 1px solid #262c35; }"
            "QLabel#viewModeLabel { color: #9aa4b2; font-weight: 600; }"
            "QLabel#paneInfoLabel { color: #9aa4b2; background: #1b1f26; border: 1px solid #2a303a; border-bottom: 0; font-size: 8pt; padding: 3px 8px; }"
            "QWidget#folderSyncPreview { background: #1b2838; border: 1px solid #2f4d6d; border-radius: 6px; }"
            "QWidget#folderSyncPreview QLabel { color: #d8ecff; background: transparent; }"
            "QWidget#textLeftRuler, QWidget#textRightRuler { background: #1b1f26; border-top: 1px solid #2c323c; }"
            "QWidget#textLeftRuler QLabel, QWidget#textRightRuler QLabel { background: transparent; color: #9aa4b2; }"
            "QLabel[textLineDetail=\"true\"] { background: #1b1f26; border-top: 1px solid #2c323c; padding-left: 42px; color: #e6edf3; }"
            "QLabel[textStatusSegment=\"true\"] { border-left: 1px solid #2e3540; padding-left: 6px; }"
            "QWidget#textCustomTitleBar { background: #16191e; border: 1px solid #2c323c; border-bottom: 0; }"
            "QLabel#textCustomTitle { color: #e6edf3; padding-left: 4px; }"
            "QGroupBox { background: #1e222a; border: 1px solid #2d333d; border-radius: 8px; margin-top: 14px; padding: 14px; font-weight: 600; }"
            "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 5px; color: #e6edf3; }"
            "QLabel { color: #d0d7de; }"
            "QLabel[dialogTitle=\"true\"] { font-size: 14pt; font-weight: 700; color: #f0f6fc; }"
            "QLineEdit { min-height: 24px; background: #1e222a; color: #e6edf3; border: 1px solid #343c49; border-radius: 6px; padding: 2px 8px; selection-background-color: #0078d4; selection-color: #ffffff; }"
            "QLineEdit:hover:enabled { border-color: #4b5668; }"
            "QLineEdit:focus:enabled { border: 2px solid #4cc2ff; padding: 1px 7px; }"
            "QLineEdit:disabled { background: #191d24; color: #606a78; border-color: #282e38; }"
            "QComboBox, QSpinBox, QDoubleSpinBox { min-height: 24px; background: #1e222a; color: #e6edf3; border: 1px solid #343c49; border-radius: 6px; padding: 2px 8px; }"
            "QComboBox:hover:enabled, QSpinBox:hover:enabled, QDoubleSpinBox:hover:enabled { border-color: #4b5668; }"
            "QComboBox:focus:enabled, QSpinBox:focus:enabled, QDoubleSpinBox:focus:enabled { border: 2px solid #4cc2ff; padding: 1px 7px; }"
            "QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { background: #191d24; color: #606a78; border-color: #282e38; }"
            "QComboBox QAbstractItemView { background: #20252e; color: #e6edf3; border: 1px solid #343c49; selection-background-color: #29384a; selection-color: #60cdff; }"
            "QWidget QToolButton { min-height: 24px; border: 1px solid #333b48; border-radius: 6px; padding: 2px 8px; background: #242933; color: #e6edf3; }"
            "QWidget QToolButton:hover:enabled { background: #2c3340; border-color: #4b586e; color: #ffffff; }"
            "QWidget QToolButton:pressed:enabled { background: #1f3347; color: #60cdff; }"
            "QWidget QToolButton:checked:enabled { background: #1c3147; color: #60cdff; border-color: #2f5c87; }"
            "QWidget QToolButton:disabled { color: #606a78; background: #1b1f26; border-color: #272d37; }"
            "QToolButton[sectionToggle=\"true\"] { min-height: 24px; background: transparent; color: #cbd5e1; border: 1px solid transparent; border-radius: 6px; padding: 2px 8px; }"
            "QToolButton[sectionToggle=\"true\"]:hover:enabled { background: #262d38; color: #ffffff; border-color: #363f4e; }"
            "QToolButton[sectionToggle=\"true\"]:pressed:enabled { background: #1f3347; color: #60cdff; border-color: #2f5c87; }"
            "QToolButton[sectionToggle=\"true\"]:checked:enabled { background: #1c3147; color: #60cdff; border-color: #2f5c87; }"
            "QToolButton[sectionToggle=\"true\"]:disabled { background: transparent; color: #5d6775; border-color: transparent; }"
            "QAbstractItemView { background: #1e222a; color: #e6edf3; alternate-background-color: #222730; gridline-color: #2a303a; border: 1px solid #2c323c; border-radius: 6px; selection-background-color: #1f3d5c; selection-color: #ffffff; }"
            "QHeaderView::section { background: #1b1f26; color: #9aa4b2; border: 0; border-right: 1px solid #2a303a; border-bottom: 1px solid #2c323c; padding: 5px 8px; font-weight: 600; }"
            "QCheckBox { color: #d0d7de; spacing: 6px; }"
            "QCheckBox:hover:enabled { color: #ffffff; }"
            "QCheckBox:focus:enabled { color: #60cdff; }"
            "QCheckBox:disabled { color: #606a78; }"
            "QPushButton { min-width: 72px; min-height: 28px; border: 1px solid #353e4c; border-radius: 6px; padding: 2px 10px; background: #252b36; color: #e6edf3; }"
            "QPushButton[compactAction=\"true\"] { min-width: 48px; padding-left: 6px; padding-right: 6px; }"
            "QPushButton:hover:enabled { background: #2e3644; border-color: #4d5a70; color: #ffffff; }"
            "QPushButton:pressed:enabled { background: #20252f; }"
            "QPushButton#primaryButton:enabled, QPushButton[primaryAction=\"true\"]:enabled { background: #0078d4; color: #ffffff; border-color: #0078d4; font-weight: 600; }"
            "QPushButton#primaryButton:hover:enabled, QPushButton[primaryAction=\"true\"]:hover:enabled { background: #1084dc; border-color: #1084dc; color: #ffffff; }"
            "QPushButton#primaryButton:pressed:enabled, QPushButton[primaryAction=\"true\"]:pressed:enabled { background: #0066b4; }"
            "QPushButton#cancelButton:enabled { background: #b42318; color: #ffffff; border-color: #b42318; }"
            "QPushButton#cancelButton:pressed:enabled { background: #912018; }"
            "QPushButton[dangerAction=\"true\"]:enabled { background: #2b1d20; color: #ff8a8a; border-color: #6e3036; }"
            "QPushButton[dangerAction=\"true\"]:enabled:hover { background: #3b2328; border-color: #a33a43; }"
            "QPushButton[dangerAction=\"true\"]:pressed:enabled { background: #4a282f; }"
            "QPushButton:disabled { color: #606a78; background: #1c2028; border-color: #272d37; }"
            "QLabel[statusRole=\"true\"] { background: #1c2836; color: #9ecbff; border: 1px solid #2b415a; border-radius: 6px; padding: 5px 9px; }"
            "QLabel#reportTitle { color: #f0f6fc; font-size: 18pt; font-weight: 700; }"
            "QFrame#reportSummary, QFrame#reportFiles { background: #1e222a; border: 1px solid #2c323c; border-radius: 8px; }"
            "QLabel[reportValue=\"true\"] { color: #60cdff; font-weight: 600; }"
            "QProgressBar { height: 20px; border: 1px solid #303846; border-radius: 6px; background: #222731; text-align: center; color: #e6edf3; }"
            "QProgressBar::chunk { background: #0078d4; border-radius: 5px; }"
            "HexViewWidget { background: #1e222a; border: 1px solid #2c323c; border-radius: 6px; color: #e6edf3; }"
            "QSplitter::handle { background: #262c35; }"
            "QSplitter::handle:horizontal { width: 2px; }"
            "QSplitter::handle:vertical { height: 2px; }"
            "QSplitter#comparisonSplitter::handle { background: #2d3542; width: 3px; }"
            "QStatusBar { background: #181c22; border-top: 1px solid #262c35; color: #9aa4b2; }"
            "QScrollBar:vertical { background: transparent; width: 9px; margin: 2px 1px; }"
            "QScrollBar::handle:vertical { background: #3c4452; min-height: 28px; border-radius: 4px; }"
            "QScrollBar::handle:vertical:hover { background: #556072; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical, QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; height: 0px; }"
            "QScrollBar:horizontal { background: transparent; height: 9px; margin: 1px 2px; }"
            "QScrollBar::handle:horizontal { background: #3c4452; min-width: 28px; border-radius: 4px; }"
            "QScrollBar::handle:horizontal:hover { background: #556072; }"
            "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal, QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; width: 0px; }"
        );
    }

    return QStringLiteral(
        "QWidget { font-family: 'Microsoft YaHei UI', 'Segoe UI'; font-size: 9pt; color: #1a1f26; }"
        "QMainWindow, QDialog { background: #f3f4f6; color: #1a1f26; }"
        "QToolTip { background: #ffffff; color: #1a1f26; border: 1px solid #d5dce4; border-radius: 6px; padding: 4px 8px; }"
        "QMenuBar { background: #f8f9fb; color: #1a1f26; border-bottom: 1px solid #e2e6ec; padding: 2px 6px; }"
        "QMenuBar::item { padding: 4px 9px; border-radius: 5px; background: transparent; }"
        "QMenuBar::item:selected { background: #e6eff9; color: #005a9e; }"
        "QMenu { background: #ffffff; color: #1a1f26; border: 1px solid #d6dde6; border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 6px 28px 6px 12px; border-radius: 5px; }"
        "QMenu::item:selected { background: #e8f2fc; color: #005a9e; }"
        "QMenu::item:disabled { color: #9aa4b2; }"
        "QMenu::separator { height: 1px; background: #e6ebf0; margin: 4px 8px; }"
        "QTabWidget::pane { background: #ffffff; border: 1px solid #e2e6ec; border-radius: 6px; }"
        "QTabBar::tab { background: transparent; color: #525e6c; border: 0; border-bottom: 2px solid transparent; padding: 6px 14px; }"
        "QTabBar::tab:hover { color: #1a1f26; background: #edf1f5; border-top-left-radius: 6px; border-top-right-radius: 6px; }"
        "QTabBar::tab:selected { color: #0067c0; border-bottom: 2px solid #0067c0; font-weight: 600; }"
        "QTextEdit, QPlainTextEdit, QTextBrowser { background: #ffffff; color: #1a1f26; border: 1px solid #dde3eb; border-radius: 6px; padding: 5px; selection-background-color: #cfe4fa; selection-color: #0f3a66; }"
        "QToolBar#mainToolBar { background: #f8f9fb; border: 0; border-bottom: 1px solid #e2e6ec; spacing: 3px; padding: 3px 8px; }"
        "QToolBar#mainToolBar::separator { width: 1px; background: #dde3eb; margin: 4px 4px; }"
        "QToolBar#mainToolBar QToolButton { min-height: 24px; border: 1px solid transparent; border-radius: 6px; padding: 2px 7px; font-size: 8.5pt; color: #242b35; background: transparent; }"
        "QToolBar#mainToolBar QToolButton:hover:enabled { background: #e9eff6; border-color: #d2dce8; color: #005a9e; }"
        "QToolBar#mainToolBar QToolButton:pressed:enabled { background: #d5e5f7; border-color: #a9c7e6; }"
        "QToolBar#mainToolBar QToolButton:checked:enabled { background: #e3f0fc; color: #005a9e; border-color: #b4d2f0; }"
        "QToolBar#mainToolBar QToolButton:disabled { background: transparent; color: #9aa4b2; border-color: transparent; }"
        "QTabBar#sessionTabs { background: #eceff3; border-bottom: 1px solid #dce1e8; }"
        "QTabBar#sessionTabs::tab { background: transparent; color: #525e6c; border: 1px solid transparent; border-bottom: 0; border-top-left-radius: 6px; border-top-right-radius: 6px; min-width: 144px; padding: 3px 14px; margin-left: 4px; margin-top: 1px; }"
        "QTabBar#sessionTabs::tab:hover:!selected { background: #e2e7ee; color: #1a1f26; }"
        "QTabBar#sessionTabs::tab:selected { background: #ffffff; color: #0067c0; border-color: #dce1e8; border-top: 2px solid #0067c0; padding-top: 2px; font-weight: 600; }"
        "QFrame#pathFrame { background: #ffffff; border-bottom: 1px solid #e2e6ec; }"
        "QFrame#leftPathPane, QFrame#rightPathPane { background: transparent; border: 0; }"
        "QFrame#pathPane { background: #f8f9fb; border: 1px solid #dde3eb; border-radius: 6px; }"
        "QWidget[compareShellSection=\"header\"] { background: #f8f9fb; }"
        "QWidget[compareShellSection=\"command\"] { background: #f8f9fb; border-bottom: 1px solid #e2e6ec; }"
        "QWidget[compareShellSection=\"path\"] { background: #ffffff; border-bottom: 1px solid #e2e6ec; }"
        "QWidget[compareShellSection=\"content\"] { background: #ffffff; }"
        "QWidget[compareShellSection=\"status\"], QWidget#sessionStatusBar { background: #f8f9fb; border-top: 1px solid #e2e6ec; }"
        "QFrame#textStatusBar { background: #f8f9fb; border-top: 1px solid #e2e6ec; border-left: 0; border-right: 0; border-bottom: 0; }"
        "QLabel[sessionPathLabel=\"true\"] { color: #334155; font-weight: 600; }"
        "QLineEdit[sessionPathEdit=\"true\"], QComboBox[sessionPathEdit=\"true\"] { border-radius: 6px; padding-left: 7px; padding-right: 7px; }"
        "QAbstractButton[sessionPathBrowse=\"true\"] { min-height: 24px; padding-left: 9px; padding-right: 9px; }"
        "QLabel#sideBadge, QLabel#folderLeftPathSideBadge, QLabel#textLeftPathSideBadge { background: #0067c0; color: #ffffff; border-radius: 5px; font-weight: 700; min-width: 22px; max-width: 22px; qproperty-alignment: AlignCenter; }"
        "QLabel#folderRightPathSideBadge, QLabel#textRightPathSideBadge { background: #0f766e; color: #ffffff; border-radius: 5px; font-weight: 700; min-width: 22px; max-width: 22px; qproperty-alignment: AlignCenter; }"
        "QFrame#ruleFrame { background: #f8f9fb; border-bottom: 1px solid #e2e6ec; }"
        "QWidget[sessionSection=\"commandBar\"] QPushButton, QWidget[sessionSection=\"commandBar\"] QToolButton { min-width: 0px; min-height: 24px; border-radius: 6px; padding: 2px 6px; }"
        "QFrame#legendFrame { background: #fafbfc; border-bottom: 1px solid #e5e9ef; }"
        "QLabel#viewModeLabel { color: #525e6c; font-weight: 600; }"
        "QLabel#paneInfoLabel { color: #475569; background: #f8fafc; border: 1px solid #e2e6ec; border-bottom: 0; font-size: 8pt; padding: 3px 8px; }"
        "QWidget#folderSyncPreview { background: #eef6fc; border: 1px solid #bed7ee; border-radius: 6px; }"
        "QWidget#folderSyncPreview QLabel { color: #183247; background: transparent; }"
        "QWidget#textLeftRuler, QWidget#textRightRuler { background: #f8f9fb; border-top: 1px solid #e2e6ec; }"
        "QWidget#textLeftRuler QLabel, QWidget#textRightRuler QLabel { background: transparent; color: #475569; }"
        "QLabel[textLineDetail=\"true\"] { background: #f8f9fb; border-top: 1px solid #e2e6ec; padding-left: 42px; color: #1a1f26; }"
        "QLabel[textStatusSegment=\"true\"] { border-left: 1px solid #dce1e8; padding-left: 6px; }"
        "QWidget#textCustomTitleBar { background: #f3f4f6; border: 1px solid #dce1e8; border-bottom: 0; }"
        "QLabel#textCustomTitle { color: #1a1f26; padding-left: 4px; }"
        "QGroupBox { background: #ffffff; border: 1px solid #e2e6ec; border-radius: 8px; margin-top: 14px; padding: 14px; font-weight: 600; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 5px; color: #1a1f26; }"
        "QLabel { color: #2b3440; }"
        "QLabel[dialogTitle=\"true\"] { font-size: 14pt; font-weight: 700; color: #0f172a; }"
        "QLineEdit { min-height: 24px; background: #ffffff; color: #1a1f26; border: 1px solid #cfd6df; border-radius: 6px; padding: 2px 8px; selection-background-color: #0067c0; selection-color: #ffffff; }"
        "QLineEdit:hover:enabled { border-color: #9fb1c4; }"
        "QLineEdit:focus:enabled { border: 2px solid #0067c0; padding: 1px 7px; }"
        "QLineEdit:disabled { background: #f1f4f7; color: #8c96a4; border-color: #e2e6ec; }"
        "QComboBox, QSpinBox, QDoubleSpinBox { min-height: 24px; background: #ffffff; color: #1a1f26; border: 1px solid #cfd6df; border-radius: 6px; padding: 2px 8px; }"
        "QComboBox:hover:enabled, QSpinBox:hover:enabled, QDoubleSpinBox:hover:enabled { border-color: #9fb1c4; }"
        "QComboBox:focus:enabled, QSpinBox:focus:enabled, QDoubleSpinBox:focus:enabled { border: 2px solid #0067c0; padding: 1px 7px; }"
        "QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { background: #f1f4f7; color: #8c96a4; border-color: #e2e6ec; }"
        "QComboBox QAbstractItemView { background: #ffffff; color: #1a1f26; border: 1px solid #cfd6df; selection-background-color: #e8f2fc; selection-color: #005a9e; }"
        "QWidget QToolButton { min-height: 24px; border: 1px solid #d5dce4; border-radius: 6px; padding: 2px 8px; background: #ffffff; color: #1f2933; }"
        "QWidget QToolButton:hover:enabled { background: #eef6fc; border-color: #8cc0e8; color: #005a9e; }"
        "QWidget QToolButton:pressed:enabled { background: #dcecf8; color: #004578; }"
        "QWidget QToolButton:checked:enabled { background: #e3f0fc; color: #005a9e; border-color: #99c6ec; }"
        "QWidget QToolButton:disabled { color: #9aa4b2; background: #f4f6f8; border-color: #e3e7ed; }"
        "QToolButton[sectionToggle=\"true\"] { min-height: 24px; background: transparent; color: #334155; border: 1px solid transparent; border-radius: 6px; padding: 2px 8px; }"
        "QToolButton[sectionToggle=\"true\"]:hover:enabled { background: #e9eff6; color: #005a9e; border-color: #d2dce8; }"
        "QToolButton[sectionToggle=\"true\"]:pressed:enabled { background: #d5e5f7; color: #004578; border-color: #a9c7e6; }"
        "QToolButton[sectionToggle=\"true\"]:checked:enabled { background: #e3f0fc; color: #005a9e; border-color: #b4d2f0; }"
        "QToolButton[sectionToggle=\"true\"]:disabled { background: transparent; color: #9aa4b2; border-color: transparent; }"
        "QAbstractItemView { background: #ffffff; color: #1a1f26; alternate-background-color: #f8fafc; gridline-color: #e8edf2; border: 1px solid #e2e6ec; border-radius: 6px; selection-background-color: #e3f0fc; selection-color: #0f3a66; }"
        "QHeaderView::section { background: #f4f6f9; color: #475569; border: 0; border-right: 1px solid #e5e9ef; border-bottom: 1px solid #dce1e8; padding: 5px 8px; font-weight: 600; }"
        "QCheckBox { color: #2b3440; spacing: 6px; }"
        "QCheckBox:hover:enabled { color: #005a9e; }"
        "QCheckBox:focus:enabled { color: #005a9e; }"
        "QCheckBox:disabled { color: #9aa4b2; }"
        "QPushButton { min-width: 72px; min-height: 28px; border: 1px solid #cfd6df; border-radius: 6px; padding: 2px 10px; background: #ffffff; color: #1a1f26; }"
        "QPushButton[compactAction=\"true\"] { min-width: 48px; padding-left: 6px; padding-right: 6px; }"
        "QPushButton:hover:enabled { background: #f3f7fb; border-color: #9cb4cc; color: #005a9e; }"
        "QPushButton:pressed:enabled { background: #e5eff9; }"
        "QPushButton#primaryButton:enabled, QPushButton[primaryAction=\"true\"]:enabled { background: #0067c0; color: #ffffff; border-color: #0067c0; font-weight: 600; }"
        "QPushButton#primaryButton:hover:enabled, QPushButton[primaryAction=\"true\"]:hover:enabled { background: #005a9e; border-color: #005a9e; color: #ffffff; }"
        "QPushButton#primaryButton:pressed:enabled, QPushButton[primaryAction=\"true\"]:pressed:enabled { background: #004578; }"
        "QPushButton#cancelButton:enabled { background: #c42b1c; color: #ffffff; border-color: #c42b1c; }"
        "QPushButton#cancelButton:pressed:enabled { background: #a42316; }"
        "QPushButton[dangerAction=\"true\"]:enabled { background: #ffffff; color: #c42b1c; border-color: #f0b9b4; }"
        "QPushButton[dangerAction=\"true\"]:enabled:hover { background: #fef2f2; border-color: #dc2626; }"
        "QPushButton[dangerAction=\"true\"]:pressed:enabled { background: #fee2e2; }"
        "QPushButton:disabled { color: #9aa4b2; background: #f4f6f8; border-color: #e3e7ed; }"
        "QLabel[statusRole=\"true\"] { background: #eef6fc; color: #1e4b75; border: 1px solid #d4e6f6; border-radius: 6px; padding: 5px 9px; }"
        "QLabel#reportTitle { color: #0f172a; font-size: 18pt; font-weight: 700; }"
        "QFrame#reportSummary, QFrame#reportFiles { background: #ffffff; border: 1px solid #e2e6ec; border-radius: 8px; }"
        "QLabel[reportValue=\"true\"] { color: #005a9e; font-weight: 600; }"
        "QProgressBar { height: 20px; border: 1px solid #d5dde6; border-radius: 6px; background: #edf2f7; text-align: center; color: #0f3a66; font-weight: 600; }"
        "QProgressBar::chunk { background: #93c5fd; border-radius: 5px; }"
        "HexViewWidget { background: #ffffff; border: 1px solid #e2e6ec; border-radius: 6px; color: #1a1f26; }"
        "QSplitter::handle { background: #e5e9ef; }"
        "QSplitter::handle:horizontal { width: 2px; }"
        "QSplitter::handle:vertical { height: 2px; }"
        "QSplitter#comparisonSplitter::handle { background: #d6dde6; width: 3px; }"
        "QStatusBar { background: #f8f9fb; border-top: 1px solid #e2e6ec; color: #475569; }"
        "QScrollBar:vertical { background: transparent; width: 9px; margin: 2px 1px; }"
        "QScrollBar::handle:vertical { background: #c8d0da; min-height: 28px; border-radius: 4px; }"
        "QScrollBar::handle:vertical:hover { background: #9aa6b5; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical, QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; height: 0px; }"
        "QScrollBar:horizontal { background: transparent; height: 9px; margin: 1px 2px; }"
        "QScrollBar::handle:horizontal { background: #c8d0da; min-width: 28px; border-radius: 4px; }"
        "QScrollBar::handle:horizontal:hover { background: #9aa6b5; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal, QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; width: 0px; }"
    );
}

void applyWindowFrame(QWidget* window, bool dark)
{
#ifdef Q_OS_WIN
    if (!window || !window->testAttribute(Qt::WA_WState_Created)) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmSetWindowAttributeFn>(
            dwm.resolve("DwmSetWindowAttribute"));
    }();
    if (!setAttr) {
        return;
    }
    const BOOL value = dark ? TRUE : FALSE;
    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaUseImmersiveDarkModeLegacy = 19;
    if (FAILED(setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &value, sizeof(value)))) {
        setAttr(hwnd, kDwmwaUseImmersiveDarkModeLegacy, &value, sizeof(value));
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(dark);
#endif
}

QString iconName(IconId id)
{
    switch (id) {
    case IconId::Home: return QStringLiteral("home");
    case IconId::Sessions: return QStringLiteral("sessions");
    case IconId::Settings: return QStringLiteral("settings");
    case IconId::Help: return QStringLiteral("help");
    case IconId::Info: return QStringLiteral("info");
    case IconId::Sun: return QStringLiteral("sun");
    case IconId::Moon: return QStringLiteral("moon");
    case IconId::Monitor: return QStringLiteral("monitor");
    case IconId::Open: return QStringLiteral("open");
    case IconId::Save: return QStringLiteral("save");
    case IconId::Folder: return QStringLiteral("folder");
    case IconId::File: return QStringLiteral("file");
    case IconId::Reset: return QStringLiteral("reset");
    case IconId::Binary: return QStringLiteral("binary");
    case IconId::FolderCompare: return QStringLiteral("foldercompare");
    case IconId::TextCompare: return QStringLiteral("text");
    case IconId::TextMerge: return QStringLiteral("merge");
    case IconId::FolderMerge: return QStringLiteral("foldermerge");
    case IconId::ImageCompare: return QStringLiteral("image");
    case IconId::ArchiveCompare: return QStringLiteral("archive");
    case IconId::TableCompare: return QStringLiteral("table");
    case IconId::ExecutableCompare: return QStringLiteral("executable");
    case IconId::MediaCompare: return QStringLiteral("media");
    case IconId::RegistryCompare: return QStringLiteral("registry");
    case IconId::Play: return QStringLiteral("play");
    case IconId::Cancel: return QStringLiteral("cancel");
    case IconId::Reload: return QStringLiteral("reload");
    case IconId::Swap: return QStringLiteral("swap");
    case IconId::PrevDiff: return QStringLiteral("prevdiff");
    case IconId::NextDiff: return QStringLiteral("nextdiff");
    case IconId::CopyRight: return QStringLiteral("copyright");
    case IconId::CopyLeft: return QStringLiteral("copyleft");
    case IconId::ExpandAll: return QStringLiteral("expandall");
    case IconId::CollapseAll: return QStringLiteral("collapseall");
    case IconId::Sync: return QStringLiteral("sync");
    case IconId::FilterAll: return QStringLiteral("filterall");
    case IconId::FilterDiff: return QStringLiteral("filterdiff");
    case IconId::FilterSame: return QStringLiteral("filtersame");
    case IconId::FilterContext: return QStringLiteral("filtercontext");
    case IconId::FilterMinor: return QStringLiteral("filterminor");
    case IconId::Rules: return QStringLiteral("rules");
    case IconId::Format: return QStringLiteral("format");
    case IconId::Structure: return QStringLiteral("structure");
    case IconId::Upload: return QStringLiteral("upload");
    case IconId::Clipboard: return QStringLiteral("clipboard");
    }
    return QStringLiteral("file");
}

QPixmap renderIcon(const QString& name,
                   const QSize& size,
                   const QColor& color,
                   qreal dpr)
{
    const qreal safeDpr = dpr > 0.0 ? dpr : 1.0;
    const QSize logicalSize = size.isValid() && !size.isEmpty() ? size : QSize(16, 16);
    const QSize pixelSize(qMax(1, qRound(logicalSize.width() * safeDpr)),
                          qMax(1, qRound(logicalSize.height() * safeDpr)));
    QPixmap pixmap(pixelSize);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(safeDpr);

    QSvgRenderer renderer(buildSvgBytes(name, color));
    if (renderer.isValid()) {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&painter, QRectF(0, 0, logicalSize.width(), logicalSize.height()));
    }
    return pixmap;
}

QIcon icon(IconId id, const QColor& tint)
{
    return QIcon(new SvgIconEngine(iconName(id), tint));
}

QIcon iconForName(const QString& name, const QColor& tint)
{
    return QIcon(new SvgIconEngine(name, tint));
}

QQmlImageProviderBase* createIconProvider()
{
    return new ThemeIconProvider();
}

} // namespace apptheme
