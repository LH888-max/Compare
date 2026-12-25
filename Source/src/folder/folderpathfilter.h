#ifndef BFC_FOLDERPATHFILTER_H
#define BFC_FOLDERPATHFILTER_H

#include "foldercomparer.h"

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

namespace foldercompare {
namespace detail {

struct CompiledRule {
    bool negated = false;
    bool anchored = false;
    bool dirOnly = false;
    bool hasSlash = false;
    bool matchAll = false;
    QRegularExpression regex;
};

struct CompiledRuleSet {
    bool matchAllFast = false;
    bool hasNegation = false;
    QVector<CompiledRule> rules;

    void compile(const QStringList& patterns, bool emptyMeansMatchAll);
    [[nodiscard]] bool matches(const QString& relativePath) const;
};

struct CompiledPathFilter {
    CompiledRuleSet includeSet;
    CompiledRuleSet excludeSet;

    explicit CompiledPathFilter(const FolderCompareOptions& options);

    [[nodiscard]] bool shouldPruneDir(const QString& relativeDir) const;
    [[nodiscard]] bool shouldInclude(const QString& relativePath) const;
    [[nodiscard]] QStringList prunedExcludeList(const FolderCompareOptions& options) const;
};

} // namespace detail
} // namespace foldercompare

#endif // BFC_FOLDERPATHFILTER_H
