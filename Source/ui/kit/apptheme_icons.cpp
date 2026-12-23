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

// Optically calibrated 24x24 SF Symbols-inspired 1.5px stroke icon geometry.
// All shapes use generous rounded joins/caps and balanced negative space.
QString svgBodyForName(const QString& name)
{
    if (name == QLatin1String("home")) {
        return QStringLiteral(
            "<path d='M3.75 10.6L11.35 4.2a1 1 0 0 1 1.3 0l7.6 6.4'/>"
            "<path d='M5.5 9.4V19a1.5 1.5 0 0 0 1.5 1.5h3.25v-4.75a1 1 0 0 1 1-1h1.5a1 1 0 0 1 1 1v4.75H17a1.5 1.5 0 0 0 1.5-1.5V9.4'/>");
    }
    if (name == QLatin1String("sessions")) {
        return QStringLiteral(
            "<rect x='3.75' y='4.25' width='16.5' height='6.25' rx='2'/>"
            "<rect x='3.75' y='13.5' width='16.5' height='6.25' rx='2'/>"
            "<circle cx='7.25' cy='7.38' r='0.9' fill='currentColor' stroke='none'/>"
            "<circle cx='7.25' cy='16.63' r='0.9' fill='currentColor' stroke='none'/>"
            "<path d='M10.5 7.38h6.25M10.5 16.63h6.25'/>");
    }
    if (name == QLatin1String("settings")) {
        // Clean 8-tooth precision gear (SF Symbols gearshape aesthetic)
        return QStringLiteral(
            "<circle cx='12' cy='12' r='3.1'/>"
            "<path d='M10.3 3.7h3.4l.5 2.05a6.5 6.5 0 0 1 1.65.68l1.82-1.1 2.4 2.4-1.1 1.82"
            "a6.5 6.5 0 0 1 .68 1.65l2.05.5v3.4l-2.05.5a6.5 6.5 0 0 1-.68 1.65l1.1 1.82"
            "-2.4 2.4-1.82-1.1a6.5 6.5 0 0 1-1.65.68l-.5 2.05h-3.4l-.5-2.05"
            "a6.5 6.5 0 0 1-1.65-.68l-1.82 1.1-2.4-2.4 1.1-1.82a6.5 6.5 0 0 1-.68-1.65"
            "L3.3 13.7v-3.4l2.05-.5a6.5 6.5 0 0 1 .68-1.65l-1.1-1.82 2.4-2.4 1.82 1.1"
            "a6.5 6.5 0 0 1 1.65-.68z'/>");
    }
    if (name == QLatin1String("help")) {
        return QStringLiteral(
            "<circle cx='12' cy='12' r='8.5'/>"
            "<path d='M9.55 9.35a2.55 2.55 0 0 1 4.95.85c0 1.65-2.5 2.15-2.5 3.65'/>"
            "<circle cx='12' cy='16.85' r='0.9' fill='currentColor' stroke='none'/>");
    }
    if (name == QLatin1String("info")) {
        return QStringLiteral(
            "<circle cx='12' cy='12' r='8.5'/>"
            "<path d='M12 11.2v5'/>"
            "<circle cx='12' cy='7.9' r='0.9' fill='currentColor' stroke='none'/>");
    }
    if (name == QLatin1String("sun")) {
        return QStringLiteral(
            "<circle cx='12' cy='12' r='3.8'/>"
            "<path d='M12 3.2v1.9M12 18.9v1.9M3.2 12h1.9M18.9 12h1.9"
            "M5.78 5.78l1.34 1.34M16.88 16.88l1.34 1.34M18.22 5.78l-1.34 1.34M7.12 16.88l-1.34 1.34'/>");
    }
    if (name == QLatin1String("moon")) {
        return QStringLiteral(
            "<path d='M19.4 14.35A7.6 7.6 0 0 1 9.65 4.6a7.75 7.75 0 1 0 9.75 9.75z'/>");
    }
    if (name == QLatin1String("monitor")) {
        return QStringLiteral(
            "<rect x='3.25' y='4.25' width='17.5' height='11.75' rx='2.25'/>"
            "<path d='M8.5 19.75h7M12 16v3.75'/>");
    }
    if (name == QLatin1String("open")) {
        return QStringLiteral(
            "<path d='M3.5 7.5a2 2 0 0 1 2-2h3.6a1.5 1.5 0 0 1 1.12.5l1.06 1.2a1.5 1.5 0 0 0 1.12.5H18.5a2 2 0 0 1 2 2v.8'/>"
            "<path d='M3.6 10.6a1.5 1.5 0 0 1 1.48-1.25h13.84a1.5 1.5 0 0 1 1.47 1.79l-1.2 6a2.25 2.25 0 0 1-2.2 1.81H7.01a2.25 2.25 0 0 1-2.2-1.81z'/>");
    }
    if (name == QLatin1String("save")) {
        // Minimal modern save tray with downward arrow (replaces dated floppy disk)
        return QStringLiteral(
            "<path d='M12 4v10.25M8.25 10.75L12 14.5l3.75-3.75'/>"
            "<path d='M4.5 15.25V18a2 2 0 0 0 2 2h11a2 2 0 0 0 2-2v-2.75'/>");
    }
    if (name == QLatin1String("folder")) {
        return QStringLiteral(
            "<path d='M3.5 7.25a2 2 0 0 1 2-2h3.55a1.5 1.5 0 0 1 1.12.5l1.06 1.2a1.5 1.5 0 0 0 1.12.5H18.5a2 2 0 0 1 2 2v7.3a2.25 2.25 0 0 1-2.25 2.25H5.75A2.25 2.25 0 0 1 3.5 16.75z'/>");
    }
    if (name == QLatin1String("file")) {
        return QStringLiteral(
            "<path d='M7 3.5h6.6a1.5 1.5 0 0 1 1.06.44l3.9 3.9a1.5 1.5 0 0 1 .44 1.06V18.5a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2v-13a2 2 0 0 1 2-2z'/>"
            "<path d='M13.5 3.75V8a1 1 0 0 0 1 1h4.25'/>");
    }
    if (name == QLatin1String("reset")) {
        return QStringLiteral(
            "<path d='M4.2 12.1a7.8 7.8 0 1 0 2.3-5.55L4 9.1'/>"
            "<path d='M4 4.5v4.6h4.6'/>");
    }
    if (name == QLatin1String("binary")) {
        return QStringLiteral(
            "<rect x='4.5' y='4.25' width='5.75' height='6.75' rx='1.8'/>"
            "<rect x='13.75' y='13' width='5.75' height='6.75' rx='1.8'/>"
            "<path d='M15 4.75h1.6v6M14.6 10.75h4M5.75 13.5h1.6v6M5.35 19.5h4'/>");
    }
    if (name == QLatin1String("foldercompare") || name == QLatin1String("folder_compare")) {
        // Dual overlapping folders / diff split inside clean rounded folder
        return QStringLiteral(
            "<path d='M3.5 7.25a2 2 0 0 1 2-2h3.45a1.5 1.5 0 0 1 1.12.5l1.02 1.15a1.5 1.5 0 0 0 1.12.5H18.5a2 2 0 0 1 2 2v7.35A2.25 2.25 0 0 1 18.25 19H5.75A2.25 2.25 0 0 1 3.5 16.75z'/>"
            "<path d='M12 10v6.5M8.25 13.25h7.5'/>");
    }
    if (name == QLatin1String("text") || name == QLatin1String("textcompare")) {
        return QStringLiteral(
            "<rect x='3.5' y='4.25' width='17' height='15.5' rx='2.5'/>"
            "<path d='M12 4.25v15.5M6.75 9.25h2.75M6.75 13h2.75M14.5 9.25h2.75M14.5 13h2.75'/>");
    }
    if (name == QLatin1String("merge") || name == QLatin1String("textmerge")) {
        return QStringLiteral(
            "<circle cx='6.5' cy='6.25' r='2.35'/>"
            "<circle cx='17.5' cy='6.25' r='2.35'/>"
            "<circle cx='12' cy='17.75' r='2.35'/>"
            "<path d='M6.5 8.6c0 3.35 5.5 3.15 5.5 6.8M17.5 8.6c0 3.35-5.5 3.15-5.5 6.8'/>");
    }
    if (name == QLatin1String("foldermerge")) {
        return QStringLiteral(
            "<path d='M3.5 7.25a2 2 0 0 1 2-2h3.45a1.5 1.5 0 0 1 1.12.5l1.02 1.15a1.5 1.5 0 0 0 1.12.5H18.5a2 2 0 0 1 2 2v7.35A2.25 2.25 0 0 1 18.25 19H5.75A2.25 2.25 0 0 1 3.5 16.75z'/>"
            "<path d='M9.4 11.4L12 14l2.6-2.6M12 10.2v6.1'/>");
    }
    if (name == QLatin1String("image") || name == QLatin1String("imagecompare")) {
        return QStringLiteral(
            "<rect x='3.5' y='4.5' width='17' height='15' rx='2.75'/>"
            "<circle cx='8.6' cy='9.2' r='1.6'/>"
            "<path d='M4.2 17.1l4.4-4.2a1.4 1.4 0 0 1 1.95.02l2.1 2.08 2.85-2.9a1.4 1.4 0 0 1 2-.02l2.3 2.35'/>");
    }
    if (name == QLatin1String("archive") || name == QLatin1String("archivecompare")) {
        return QStringLiteral(
            "<rect x='3.5' y='4.25' width='17' height='4.75' rx='1.6'/>"
            "<path d='M5.25 9v8.5a2 2 0 0 0 2 2h9.5a2 2 0 0 0 2-2V9'/>"
            "<path d='M10 13.25h4'/>");
    }
    if (name == QLatin1String("table") || name == QLatin1String("tablecompare")) {
        return QStringLiteral(
            "<rect x='3.5' y='4.25' width='17' height='15.5' rx='2.5'/>"
            "<path d='M3.5 9.5h17M3.5 14.5h17M9.25 9.5v10.25M14.75 9.5v10.25'/>");
    }
    if (name == QLatin1String("executable") || name == QLatin1String("executablecompare")) {
        return QStringLiteral(
            "<rect x='6.75' y='6.75' width='10.5' height='10.5' rx='2.2'/>"
            "<rect x='10' y='10' width='4' height='4' rx='0.8'/>"
            "<path d='M9.5 3.75v3M14.5 3.75v3M9.5 17.25v3M14.5 17.25v3"
            "M3.75 9.5h3M3.75 14.5h3M17.25 9.5h3M17.25 14.5h3'/>");
    }
    if (name == QLatin1String("media") || name == QLatin1String("mediacompare")) {
        return QStringLiteral(
            "<path d='M9.5 16.75V6.6a1.5 1.5 0 0 1 1.21-1.47l6.5-1.26A1.25 1.25 0 0 1 18.7 5.1v9.7'/>"
            "<circle cx='7.1' cy='16.9' r='2.4'/>"
            "<circle cx='16.3' cy='15' r='2.4'/>");
    }
    if (name == QLatin1String("registry") || name == QLatin1String("registrycompare")) {
        return QStringLiteral(
            "<path d='M4.5 6.75h15M4.5 12h15M4.5 17.25h15'/>"
            "<circle cx='9' cy='6.75' r='2.1' fill='none'/>"
            "<circle cx='15' cy='12' r='2.1' fill='none'/>"
            "<circle cx='10.25' cy='17.25' r='2.1' fill='none'/>");
    }
    if (name == QLatin1String("zoomin")) {
        return QStringLiteral(
            "<circle cx='10.8' cy='10.8' r='6.5'/>"
            "<path d='M15.6 15.6l4.4 4.4M8.1 10.8h5.4M10.8 8.1v5.4'/>");
    }
    if (name == QLatin1String("zoomout")) {
        return QStringLiteral(
            "<circle cx='10.8' cy='10.8' r='6.5'/>"
            "<path d='M15.6 15.6l4.4 4.4M8.1 10.8h5.4'/>");
    }
    if (name == QLatin1String("fitview")) {
        return QStringLiteral(
            "<path d='M4 8.5V5.5A1.5 1.5 0 0 1 5.5 4h3M15.5 4h3A1.5 1.5 0 0 1 20 5.5v3"
            "M20 15.5v3a1.5 1.5 0 0 1-1.5 1.5h-3M8.5 20h-3A1.5 1.5 0 0 1 4 18.5v-3'/>"
            "<rect x='8.5' y='8.5' width='7' height='7' rx='1.2'/>");
    }
    if (name == QLatin1String("rotateleft")) {
        return QStringLiteral(
            "<path d='M6.2 8.2A7 7 0 1 1 5.6 15'/>"
            "<path d='M4.2 5.2v4.1h4.1'/>");
    }
    if (name == QLatin1String("rotateright")) {
        return QStringLiteral(
            "<path d='M17.8 8.2A7 7 0 1 0 18.4 15'/>"
            "<path d='M19.8 5.2v4.1h-4.1'/>");
    }
    if (name == QLatin1String("fliph")) {
        return QStringLiteral(
            "<path d='M12 4v16'/>"
            "<path d='M8.5 7.5L4.5 12l4 4.5zM15.5 7.5l4 4.5-4 4.5z'/>");
    }
    if (name == QLatin1String("flipv")) {
        return QStringLiteral(
            "<path d='M4 12h16'/>"
            "<path d='M7.5 8.5L12 4.5l4.5 4zM7.5 15.5L12 19.5l4.5-4z'/>");
    }
    if (name == QLatin1String("keyboard")) {
        return QStringLiteral(
            "<rect x='3' y='5.5' width='18' height='13' rx='2.5'/>"
            "<path d='M7 9.5h.01M10.3 9.5h.01M13.7 9.5h.01M17 9.5h.01"
            "M7 12.5h.01M10.3 12.5h.01M13.7 12.5h.01M17 12.5h.01M8.5 15.5h7'/>");
    }
    if (name == QLatin1String("play")) {
        // Optically centered SF Symbols rounded play glyph
        return QStringLiteral(
            "<path d='M7.4 5.55a1.25 1.25 0 0 1 1.9-1.07l9.7 6.45a1.25 1.25 0 0 1 0 2.14l-9.7 6.45a1.25 1.25 0 0 1-1.9-1.07z'/>");
    }
    if (name == QLatin1String("cancel")) {
        return QStringLiteral("<path d='M6.5 6.5l11 11M17.5 6.5l-11 11'/>");
    }
    if (name == QLatin1String("reload")) {
        return QStringLiteral(
            "<path d='M19.5 12.2a7.5 7.5 0 1 1-2.2-5.3l2.2 2.2'/>"
            "<path d='M19.5 4.2v4.9h-4.9'/>");
    }
    if (name == QLatin1String("swap")) {
        return QStringLiteral(
            "<path d='M5 8.5h13.5M15.25 5.25l3.25 3.25-3.25 3.25'/>"
            "<path d='M19 15.5H5.5M8.75 12.25L5.5 15.5l3.25 3.25'/>");
    }
    if (name == QLatin1String("prevdiff")) {
        return QStringLiteral("<path d='M6.5 14.5L12 9l5.5 5.5'/>");
    }
    if (name == QLatin1String("nextdiff")) {
        return QStringLiteral("<path d='M6.5 9.5L12 15l5.5-5.5'/>");
    }
    if (name == QLatin1String("chevronleft")) {
        return QStringLiteral("<path d='M14.75 6.5L9.25 12l5.5 5.5'/>");
    }
    if (name == QLatin1String("chevronright")) {
        return QStringLiteral("<path d='M9.25 6.5L14.75 12l-5.5 5.5'/>");
    }
    if (name == QLatin1String("chevrondown")) {
        return QStringLiteral("<path d='M6.5 9.25L12 14.75l5.5-5.5'/>");
    }
    if (name == QLatin1String("copyright")) {
        return QStringLiteral("<path d='M5.5 12h13M13.25 6.75L18.5 12l-5.25 5.25'/>");
    }
    if (name == QLatin1String("copyleft")) {
        return QStringLiteral("<path d='M18.5 12h-13M10.75 6.75L5.5 12l5.25 5.25'/>");
    }
    if (name == QLatin1String("expandall")) {
        return QStringLiteral("<path d='M7.5 8l4.5 4.2L16.5 8M7.5 13.5l4.5 4.2 4.5-4.2'/>");
    }
    if (name == QLatin1String("collapseall")) {
        return QStringLiteral("<path d='M7.5 16l4.5-4.2 4.5 4.2M7.5 10.5l4.5-4.2 4.5 4.2'/>");
    }
    if (name == QLatin1String("sync")) {
        return QStringLiteral(
            "<path d='M19.25 8.75a7.5 7.5 0 0 0-13.2-2.1L4.75 8'/>"
            "<path d='M4.75 4.2V8h3.8'/>"
            "<path d='M4.75 15.25a7.5 7.5 0 0 0 13.2 2.1l1.3-1.35'/>"
            "<path d='M19.25 19.8V16h-3.8'/>");
    }
    if (name == QLatin1String("filterall")) {
        return QStringLiteral("<path d='M4.75 7.25h14.5M4.75 12h14.5M4.75 16.75h14.5'/>");
    }
    if (name == QLatin1String("filterdiff")) {
        return QStringLiteral(
            "<path d='M5 9.25h14M5 14.75h14M15.75 5.25l-7.5 13.5'/>");
    }
    if (name == QLatin1String("filtersame")) {
        return QStringLiteral(
            "<path d='M5.25 9.25h13.5M5.25 14.75h13.5'/>");
    }
    if (name == QLatin1String("filtercontext")) {
        return QStringLiteral(
            "<path d='M4.75 6.75h14.5M7.75 12h8.5M4.75 17.25h14.5'/>");
    }
    if (name == QLatin1String("filterminor")) {
        return QStringLiteral(
            "<path d='M12 4.25l2 4.65 4.65 2-4.65 2-2 4.65-2-4.65-4.65-2 4.65-2z'/>");
    }
    if (name == QLatin1String("rules")) {
        return QStringLiteral(
            "<path d='M4.5 7h8.25M17.25 7h2.25M4.5 12h3.5M12.5 12h7M4.5 17h10.25'/>"
            "<circle cx='15' cy='7' r='2'/>"
            "<circle cx='10.25' cy='12' r='2'/>"
            "<circle cx='17' cy='17' r='2'/>");
    }
    if (name == QLatin1String("format")) {
        return QStringLiteral(
            "<path d='M8.5 7.5L4 12l4.5 4.5M15.5 7.5L20 12l-4.5 4.5M13.5 5.5l-3 13'/>");
    }
    if (name == QLatin1String("structure")) {
        return QStringLiteral(
            "<rect x='4.5' y='4.5' width='5.75' height='4.25' rx='1.2'/>"
            "<rect x='13.25' y='9.75' width='6.25' height='4.25' rx='1.2'/>"
            "<rect x='13.25' y='15.5' width='6.25' height='4.25' rx='1.2'/>"
            "<path d='M7.4 8.75v8.85h5.85M7.4 11.88h5.85'/>");
    }
    if (name == QLatin1String("upload")) {
        return QStringLiteral(
            "<path d='M12 15.5V4.75M8.25 8.5L12 4.75l3.75 3.75'/>"
            "<path d='M4.5 15.25V18a2 2 0 0 0 2 2h11a2 2 0 0 0 2-2v-2.75'/>");
    }
    if (name == QLatin1String("clipboard")) {
        return QStringLiteral(
            "<rect x='8.75' y='3.5' width='6.5' height='3.5' rx='1.1'/>"
            "<path d='M8.75 5.25H6.75a2 2 0 0 0-2 2V18.25a2 2 0 0 0 2 2h10.5a2 2 0 0 0 2-2V7.25a2 2 0 0 0-2-2h-2'/>"
            "<path d='M9 12.25h6M9 16h4'/>");
    }
    if (name == QLatin1String("close")) {
        return QStringLiteral("<path d='M7.25 7.25l9.5 9.5M16.75 7.25l-9.5 9.5'/>");
    }
    if (name == QLatin1String("menu")) {
        return QStringLiteral("<path d='M4.75 7.25h14.5M4.75 12h14.5M4.75 16.75h14.5'/>");
    }
    if (name == QLatin1String("plus")) {
        return QStringLiteral("<path d='M12 5.25v13.5M5.25 12h13.5'/>");
    }
    if (name == QLatin1String("search")) {
        return QStringLiteral(
            "<circle cx='10.75' cy='10.75' r='5.85'/>"
            "<path d='M15.1 15.1L19.5 19.5'/>");
    }
    return QStringLiteral("<circle cx='12' cy='12' r='6.5'/>");
}

void injectSoftFill(QString& body, const QString& tagPrefix, const QString& fillAttr)
{
    qsizetype pos = 0;
    while ((pos = body.indexOf(tagPrefix, pos)) >= 0) {
        const qsizetype end = body.indexOf(QLatin1Char('>'), pos);
        if (end < 0) break;
        const QStringView tag = QStringView(body).mid(pos, end - pos);
        if (!tag.contains(QLatin1String("fill="))) {
            body.insert(pos + tagPrefix.size() - 1, fillAttr);
            pos = end + fillAttr.size() + 1;
        } else {
            pos = end + 1;
        }
    }
}

QByteArray buildSvgBytes(const QString& name, const QColor& color, bool active)
{
    const QString stroke = color.name(QColor::HexRgb);
    const QString opacity = QString::number(color.alphaF(), 'f', 2);
    const QString strokeWidth = active ? QStringLiteral("1.75") : QStringLiteral("1.5");
    QString body = svgBodyForName(name);
    body.replace(QLatin1String("currentColor"), stroke);
    if (active) {
        // Hierarchical SF Symbols tint: soft dual-tone fill only on shapes without explicit fill
        const QString fillAttr = QStringLiteral(" fill='%1' fill-opacity='0.14'").arg(stroke);
        injectSoftFill(body, QStringLiteral("<rect "), fillAttr);
        injectSoftFill(body, QStringLiteral("<circle "), fillAttr);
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
    if (mode == QIcon::Selected) {
        return QColor(Qt::white);
    }
    if (tint.isValid()) {
        QColor result = tint;
        if (mode == QIcon::Disabled) {
            result.setAlphaF(0.40f);
        }
        return result;
    }
    const bool dark = isDark();
    const Tokens tk = tokens(dark);
    if (mode == QIcon::Disabled) {
        return tk.textDisabled;
    }
    if (state == QIcon::On) {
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
            color = tokens(isDark()).textPrimary;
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
    case IconId::ChevronRight: return QStringLiteral("chevronright");
    case IconId::ChevronDown: return QStringLiteral("chevrondown");
    case IconId::ZoomIn: return QStringLiteral("zoomin");
    case IconId::ZoomOut: return QStringLiteral("zoomout");
    case IconId::FitView: return QStringLiteral("fitview");
    case IconId::RotateLeft: return QStringLiteral("rotateleft");
    case IconId::RotateRight: return QStringLiteral("rotateright");
    case IconId::FlipHorizontal: return QStringLiteral("fliph");
    case IconId::FlipVertical: return QStringLiteral("flipv");
    case IconId::Keyboard: return QStringLiteral("keyboard");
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
