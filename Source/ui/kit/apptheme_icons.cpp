#include "apptheme.h"

#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPixmapCache>
#include <QQuickImageProvider>
#include <QSvgRenderer>
#include <utility>

namespace apptheme {

namespace {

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
    if (name == QLatin1String("close")) {
        return QStringLiteral("<path d='M7 7l10 10M17 7L7 17'/>");
    }
    if (name == QLatin1String("menu")) {
        return QStringLiteral("<path d='M4 7h16M4 12h16M4 17h16'/>");
    }
    if (name == QLatin1String("plus")) {
        return QStringLiteral("<path d='M12 5v14M5 12h14'/>");
    }
    if (name == QLatin1String("search")) {
        return QStringLiteral(
            "<circle cx='10.5' cy='10.5' r='6.5'/>"
            "<path d='M15.5 15.5L20 20'/>");
    }
    return QStringLiteral("<circle cx='12' cy='12' r='7'/>");
}

QByteArray buildSvgBytes(const QString& name, const QColor& color, bool active)
{
    const QString stroke = color.name(QColor::HexRgb);
    const QString opacity = QString::number(color.alphaF(), 'f', 2);
    const QString strokeWidth = active ? QStringLiteral("1.9") : QStringLiteral("1.65");
    QString body = svgBodyForName(name);
    if (active) {
        const QString fillAttr = QStringLiteral(" fill='%1' fill-opacity='0.18' ").arg(stroke);
        body.replace(QLatin1String("<rect "), QLatin1String("<rect") + fillAttr);
        body.replace(QLatin1String("<circle "), QLatin1String("<circle") + fillAttr);
        body.replace(QLatin1String("<polygon "), QLatin1String("<polygon") + fillAttr);
    }
    const QString svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' "
        "fill='none' stroke='%1' stroke-opacity='%2' stroke-width='%3' "
        "stroke-linecap='round' stroke-linejoin='round'>%4</svg>")
        .arg(stroke, opacity, strokeWidth, body);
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
    const Tokens tk = tokens(dark);
    if (mode == QIcon::Disabled) {
        return tk.textDisabled;
    }
    if (mode == QIcon::Selected || state == QIcon::On) {
        return tk.accent;
    }
    if (mode == QIcon::Active) {
        return tk.textPrimary;
    }
    return tk.textSecondary;
}

QPixmap renderSvgPixmap(const QString& name,
                        const QSize& size,
                        const QColor& color,
                        qreal dpr,
                        bool active)
{
    const qreal safeDpr = dpr > 0.0 ? dpr : 1.0;
    const QSize logicalSize = size.isValid() && !size.isEmpty() ? size : QSize(16, 16);
    const QSize pixelSize(qMax(1, qRound(logicalSize.width() * safeDpr)),
                          qMax(1, qRound(logicalSize.height() * safeDpr)));
    const QString cacheKey = QStringLiteral("svg:%1:%2x%3:%4:%5:%6")
        .arg(name)
        .arg(pixelSize.width())
        .arg(pixelSize.height())
        .arg(color.rgba(), 0, 16)
        .arg(qRound(safeDpr * 100.0))
        .arg(active ? 1 : 0);
    QPixmap pixmap;
    if (QPixmapCache::find(cacheKey, &pixmap)) {
        return pixmap;
    }
    pixmap = QPixmap(pixelSize);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(safeDpr);

    QSvgRenderer renderer(buildSvgBytes(name, color, active));
    if (renderer.isValid()) {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&painter, QRectF(0, 0, logicalSize.width(), logicalSize.height()));
    }
    QPixmapCache::insert(cacheKey, pixmap);
    return pixmap;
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
        const bool active = (mode == QIcon::Selected || state == QIcon::On);
        const QPixmap pm = renderSvgPixmap(
            name_, rect.size(), resolveIconColor(mode, state, tint_), dpr, active);
        painter->drawPixmap(rect, pm);
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
        const bool active = (mode == QIcon::Selected || state == QIcon::On);
        return renderSvgPixmap(name_, size, resolveIconColor(mode, state, tint_), dpr, active);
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
    case IconId::Close: return QStringLiteral("close");
    case IconId::Menu: return QStringLiteral("menu");
    case IconId::Plus: return QStringLiteral("plus");
    case IconId::Search: return QStringLiteral("search");
    }
    return QStringLiteral("file");
}

QPixmap renderIcon(const QString& name,
                   const QSize& size,
                   const QColor& color,
                   qreal dpr)
{
    return renderSvgPixmap(name, size, color, dpr, false);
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
