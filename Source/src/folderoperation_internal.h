#ifndef BFC_FOLDEROPERATION_INTERNAL_H
#define BFC_FOLDEROPERATION_INTERNAL_H

#include "folderoperation.h"

#include <QFileInfo>
#include <QString>

namespace folderoperation {
namespace detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString absoluteCleanPath(const QString& path);
bool checkTarget(const Operation& op, QString* error, Operation* snapshot = nullptr);
bool canonicalRoots(const Plan& plan, QString* left, QString* right, QString* error);
bool operationAlreadyCommitted(const Operation& operation);
bool validateOperation(const Operation& operation,
                       const QString& left,
                       const QString& right,
                       QString* error);

} // namespace detail
} // namespace folderoperation

#endif // BFC_FOLDEROPERATION_INTERNAL_H
