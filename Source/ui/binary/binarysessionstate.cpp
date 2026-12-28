#include "binarysessionstate.h"

#include <QJsonArray>

QJsonObject BinarySessionState::toJson() const
{
    QJsonObject state;
    state.insert(QStringLiteral("binaryLeftPath"), leftPath);
    state.insert(QStringLiteral("binaryRightPath"), rightPath);
    state.insert(QStringLiteral("binaryStartOffsetA"), startOffsetA);
    state.insert(QStringLiteral("binaryStartOffsetB"), startOffsetB);
    state.insert(QStringLiteral("binaryCompareLength"), compareLength);
    state.insert(QStringLiteral("binaryLineBytes"), lineBytes);
    state.insert(QStringLiteral("binaryBlockSizeMb"), blockSizeMb);
    state.insert(QStringLiteral("maxDifferences"), maxDifferences);
    state.insert(QStringLiteral("showAllDifferences"), showAllDifferences);
    state.insert(QStringLiteral("stopAtMaxDifferences"), stopAtMaxDifferences);
    QJsonArray arr;
    for (quint64 b : bookmarks) {
        arr.append(QString::number(b));
    }
    state.insert(QStringLiteral("binaryBookmarks"), arr);
    return state;
}

BinarySessionState BinarySessionState::fromJson(const QJsonObject& state)
{
    BinarySessionState s;
    s.leftPath = state.value(QStringLiteral("binaryLeftPath")).toString();
    s.rightPath = state.value(QStringLiteral("binaryRightPath")).toString();
    if (state.contains(QStringLiteral("binaryStartOffsetA"))) {
        s.hasStartOffsetA = true;
        s.startOffsetA = state.value(QStringLiteral("binaryStartOffsetA")).toString();
    }
    if (state.contains(QStringLiteral("binaryStartOffsetB"))) {
        s.hasStartOffsetB = true;
        s.startOffsetB = state.value(QStringLiteral("binaryStartOffsetB")).toString();
    }
    if (state.contains(QStringLiteral("binaryCompareLength"))) {
        s.hasCompareLength = true;
        s.compareLength = state.value(QStringLiteral("binaryCompareLength")).toString();
    }
    if (state.contains(QStringLiteral("binaryLineBytes"))) {
        s.hasLineBytes = true;
        s.lineBytes = state.value(QStringLiteral("binaryLineBytes")).toString();
    }
    if (state.contains(QStringLiteral("binaryBlockSizeMb"))) {
        s.hasBlockSizeMb = true;
        s.blockSizeMb = state.value(QStringLiteral("binaryBlockSizeMb")).toString();
    }
    if (state.contains(QStringLiteral("maxDifferences"))) {
        s.hasMaxDifferences = true;
        s.maxDifferences = state.value(QStringLiteral("maxDifferences")).toString();
    }
    if (state.contains(QStringLiteral("showAllDifferences"))) {
        s.hasShowAllDifferences = true;
        s.showAllDifferences = state.value(QStringLiteral("showAllDifferences")).toBool();
    }
    if (state.contains(QStringLiteral("stopAtMaxDifferences"))) {
        s.hasStopAtMaxDifferences = true;
        s.stopAtMaxDifferences = state.value(QStringLiteral("stopAtMaxDifferences")).toBool();
    }
    const QJsonArray arr = state.value(QStringLiteral("binaryBookmarks")).toArray();
    for (const QJsonValue& v : arr) {
        s.bookmarks.append(v.toString().toULongLong());
    }
    return s;
}
