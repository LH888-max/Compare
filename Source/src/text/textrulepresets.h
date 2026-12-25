#ifndef TEXTRULEPRESETS_H
#define TEXTRULEPRESETS_H

#include "textcomparer.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace textcompare {

struct UnimportantRulePreset {
    QString id;
    QString category;
    QString name;
    QString description;
    QString pattern;
    QString sampleText;
};

QVector<UnimportantRulePreset> builtinUnimportantPresets();

QStringList splitIgnorePatternString(const QString& raw);

QString mergeIgnorePatterns(const QStringList& existing,
                            const QStringList& additions);

QVector<InlineDifferenceRange> findUnimportantSpans(const QString& text,
                                                    const QStringList& ignorePatterns,
                                                    QString* error = nullptr);

InlineDifference filterInlineByUnimportantRules(const QString& textA,
                                                const QString& textB,
                                                const InlineDifference& raw,
                                                const QStringList& ignorePatterns);

} // namespace textcompare

#endif // TEXTRULEPRESETS_H
