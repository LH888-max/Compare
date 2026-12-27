#ifndef BFC_IMAGESESSIONSTATE_H
#define BFC_IMAGESESSIONSTATE_H

#include <QColor>
#include <QJsonObject>
#include <QString>

// Typed single-source-of-truth session state & BC5 defaults for ImageComparePage.
struct ImageSessionState {
    QString leftPath;
    QString rightPath;
    int tolerance = 0;
    bool compareAlpha = true;
    bool ignoreColorEnabled = false;
    QColor ignoreColor = QColor(255, 0, 255, 255);
    int ignoreTolerance = 0;
    int offsetX = 0;
    int offsetY = 0;
    int diffMode = 0;
    int channel = 0;
    bool perceptualTolerance = false;
    int zoomPercent = 100;
    bool fitToWindow = true;
    int leftRotation = 0;
    int rightRotation = 0;
    bool leftFlipH = false;
    bool leftFlipV = false;
    bool rightFlipH = false;
    bool rightFlipV = false;
    int flickerIntervalMs = 500;

    QJsonObject toJson() const;
    static ImageSessionState fromJson(const QJsonObject& obj);
};

#endif // BFC_IMAGESESSIONSTATE_H
