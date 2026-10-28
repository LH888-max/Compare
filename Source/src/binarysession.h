#ifndef BINARYSESSION_H
#define BINARYSESSION_H

#include <QString>
#include <QStringList>

namespace bincompare {

enum class BinaryInputSide {
    Neutral = 0,
    Left,
    Right
};

struct BinaryDropRequest {
    QStringList paths;
    BinaryInputSide side = BinaryInputSide::Neutral;
    bool running = false;
    bool leftOccupied = false;
    bool rightOccupied = false;
};

struct BinaryDropDecision {
    bool accepted = false;
    bool compareImmediately = false;
    bool replacementConfirmationRequired = false;
    QString error;
};

BinaryDropDecision decideBinaryDrop(const BinaryDropRequest& request);

} // namespace bincompare

#endif // BINARYSESSION_H
