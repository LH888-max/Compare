#ifndef BFC_BINARYSESSIONSTATE_H
#define BFC_BINARYSESSIONSTATE_H

#include <QJsonObject>
#include <QString>
#include <QVector>

// Typed single-source-of-truth session state & BC5 defaults for BinaryComparePage.
struct BinarySessionState {
    QString leftPath;
    QString rightPath;
    QString startOffsetA = QStringLiteral("0");
    QString startOffsetB = QStringLiteral("0");
    QString compareLength = QStringLiteral("0");
    QString lineBytes = QStringLiteral("16");
    QString blockSizeMb = QStringLiteral("64");
    QString maxDifferences = QStringLiteral("2000");
    bool showAllDifferences = false;
    bool stopAtMaxDifferences = false;
    QVector<quint64> bookmarks;

    bool hasStartOffsetA = false;
    bool hasStartOffsetB = false;
    bool hasCompareLength = false;
    bool hasLineBytes = false;
    bool hasBlockSizeMb = false;
    bool hasMaxDifferences = false;
    bool hasShowAllDifferences = false;
    bool hasStopAtMaxDifferences = false;

    QJsonObject toJson() const;
    static BinarySessionState fromJson(const QJsonObject& obj);
};

#endif // BFC_BINARYSESSIONSTATE_H
