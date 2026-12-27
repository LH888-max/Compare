#include "imagesessionstate.h"

#include <QtGlobal>

QJsonObject ImageSessionState::toJson() const
{
    return {
        {QStringLiteral("imageLeftPath"), leftPath},
        {QStringLiteral("imageRightPath"), rightPath},
        {QStringLiteral("imageTolerance"), tolerance},
        {QStringLiteral("imageCompareAlpha"), compareAlpha},
        {QStringLiteral("imageIgnoreColorEnabled"), ignoreColorEnabled},
        {QStringLiteral("imageIgnoreColor"), ignoreColor.name(QColor::HexArgb)},
        {QStringLiteral("imageIgnoreTolerance"), ignoreTolerance},
        {QStringLiteral("imageOffsetX"), offsetX},
        {QStringLiteral("imageOffsetY"), offsetY},
        {QStringLiteral("imageDiffMode"), diffMode},
        {QStringLiteral("imageChannel"), channel},
        {QStringLiteral("imagePerceptualTolerance"), perceptualTolerance},
        {QStringLiteral("imageZoomPercent"), zoomPercent},
        {QStringLiteral("imageFitToWindow"), fitToWindow},
        {QStringLiteral("imageLeftRotation"), leftRotation},
        {QStringLiteral("imageRightRotation"), rightRotation},
        {QStringLiteral("imageLeftFlipH"), leftFlipH},
        {QStringLiteral("imageLeftFlipV"), leftFlipV},
        {QStringLiteral("imageRightFlipH"), rightFlipH},
        {QStringLiteral("imageRightFlipV"), rightFlipV},
        {QStringLiteral("imageFlickerIntervalMs"), flickerIntervalMs}
    };
}

ImageSessionState ImageSessionState::fromJson(const QJsonObject& state)
{
    ImageSessionState s;
    s.leftPath = state.value(QStringLiteral("imageLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("imageRightPath")).toString();
    s.tolerance = qBound(0, state.value(QStringLiteral("imageTolerance")).toInt(0), 255);
    s.compareAlpha = state.value(QStringLiteral("imageCompareAlpha")).toBool(true);
    s.ignoreColorEnabled = state.value(QStringLiteral("imageIgnoreColorEnabled")).toBool(false);
    const QColor c(state.value(QStringLiteral("imageIgnoreColor")).toString(QStringLiteral("#ffff00ff")));
    s.ignoreColor = c.isValid() ? c : QColor(255, 0, 255, 255);
    s.ignoreTolerance = qBound(0, state.value(QStringLiteral("imageIgnoreTolerance")).toInt(0), 255);
    s.offsetX = state.value(QStringLiteral("imageOffsetX")).toInt(0);
    s.offsetY = state.value(QStringLiteral("imageOffsetY")).toInt(0);
    s.diffMode = state.value(QStringLiteral("imageDiffMode")).toInt(0);
    s.channel = state.value(QStringLiteral("imageChannel")).toInt(0);
    s.perceptualTolerance = state.value(QStringLiteral("imagePerceptualTolerance")).toBool(false);
    s.zoomPercent = qBound(25, state.value(QStringLiteral("imageZoomPercent")).toInt(100), 800);
    s.fitToWindow = state.value(QStringLiteral("imageFitToWindow")).toBool(true);
    s.leftRotation = state.value(QStringLiteral("imageLeftRotation")).toInt(0);
    s.rightRotation = state.value(QStringLiteral("imageRightRotation")).toInt(0);
    s.leftFlipH = state.value(QStringLiteral("imageLeftFlipH")).toBool(false);
    s.leftFlipV = state.value(QStringLiteral("imageLeftFlipV")).toBool(false);
    s.rightFlipH = state.value(QStringLiteral("imageRightFlipH")).toBool(false);
    s.rightFlipV = state.value(QStringLiteral("imageRightFlipV")).toBool(false);
    s.flickerIntervalMs = qBound(150, state.value(QStringLiteral("imageFlickerIntervalMs")).toInt(500), 2000);
    return s;
}
