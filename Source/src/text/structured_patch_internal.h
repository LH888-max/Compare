#ifndef BFC_STRUCTURED_PATCH_INTERNAL_H
#define BFC_STRUCTURED_PATCH_INTERNAL_H

#include "structuredsemantic.h"

#include <QString>
#include <QVector>

namespace semantic {
namespace patch_detail {

struct PatchEdit {
    QVector<PathStep> steps;
    DiffStatus status = DiffStatus::Equal;
    const Node* newNode = nullptr;
    QString newAttrVal;
    bool isXmlAttr = false;
};

struct TextEdit {
    qsizetype start = 0;
    qsizetype end = 0;
    QString replacement;
};

bool applyTextEdits(const QString& original, QVector<TextEdit> edits, QString* out);
QString detectEol(const QString& text);
QString lineIndentAt(const QString& text, qsizetype pos);

bool patchJsonc(const QString& originalText,
                const QVector<PatchEdit>& edits,
                QString* out);

} // namespace patch_detail
} // namespace semantic

#endif // BFC_STRUCTURED_PATCH_INTERNAL_H
