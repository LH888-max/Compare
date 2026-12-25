#include "folderpathfilter.h"

#include <QDir>

namespace foldercompare {

namespace {

QString parentDirOf(const QString& normalizedRel)
{
    const int slash = normalizedRel.lastIndexOf(QLatin1Char('/'));
    return slash > 0 ? normalizedRel.left(slash) : QString();
}

void finalizeSummaryStatus(DirectorySummary* s)
{
    if (!s) return;
    if (s->readErrorCount > 0) {
        s->status = ReadError;
        return;
    }
    const bool anyLeft = s->leftFileCount > 0 || s->hasLeftEmptyDir;
    const bool anyRight = s->rightFileCount > 0 || s->hasRightEmptyDir;
    if (anyLeft && !anyRight) {
        s->status = LeftOnly;
        return;
    }
    if (anyRight && !anyLeft) {
        s->status = RightOnly;
        return;
    }
    if (s->diffCount == 0 && s->leftOnlyCount == 0 && s->rightOnlyCount == 0
        && s->leftNewerCount == 0 && s->rightNewerCount == 0) {
        s->status = Equal;
        return;
    }
    if ((s->leftNewerCount > 0 || s->leftOnlyCount > 0)
        && s->rightNewerCount == 0 && s->rightOnlyCount == 0 && s->diffCount == 0) {
        s->status = LeftNewer;
        return;
    }
    if ((s->rightNewerCount > 0 || s->rightOnlyCount > 0)
        && s->leftNewerCount == 0 && s->leftOnlyCount == 0 && s->diffCount == 0) {
        s->status = RightNewer;
        return;
    }
    s->status = Different;
}

void accumulateEntry(const FolderEntry& entry, QHash<QString, DirectorySummary>* out)
{
    QString norm = QDir::fromNativeSeparators(entry.relativePath);
    while (norm.startsWith(QLatin1Char('/'))) norm.remove(0, 1);
    while (norm.endsWith(QLatin1Char('/'))) norm.chop(1);
    if (norm.isEmpty()) return;

    QString dir = parentDirOf(norm);
    while (!dir.isEmpty()) {
        DirectorySummary& s = (*out)[dir];
        if (entry.isDirectory) {
            if (!entry.leftPath.isEmpty()) s.hasLeftEmptyDir = true;
            if (!entry.rightPath.isEmpty()) s.hasRightEmptyDir = true;
        } else {
            if (!entry.leftPath.isEmpty()) {
                ++s.leftFileCount;
                if (entry.leftSize >= 0) s.leftTotalBytes += entry.leftSize;
                if (entry.leftModifiedMs > s.leftNewestMs) s.leftNewestMs = entry.leftModifiedMs;
            }
            if (!entry.rightPath.isEmpty()) {
                ++s.rightFileCount;
                if (entry.rightSize >= 0) s.rightTotalBytes += entry.rightSize;
                if (entry.rightModifiedMs > s.rightNewestMs) s.rightNewestMs = entry.rightModifiedMs;
            }
        }
        switch (entry.status) {
        case Equal: ++s.equalCount; break;
        case Different: ++s.diffCount; break;
        case LeftOnly: ++s.leftOnlyCount; break;
        case RightOnly: ++s.rightOnlyCount; break;
        case LeftNewer: ++s.leftNewerCount; break;
        case RightNewer: ++s.rightNewerCount; break;
        case ReadError: ++s.readErrorCount; break;
        }
        dir = parentDirOf(dir);
    }
}

QRegularExpression globPatternToRegex(const QString& pattern)
{
    QString rx;
    rx.reserve(pattern.size() * 2 + 8);
    rx.append(QLatin1Char('^'));
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar ch = pattern.at(i);
        if (ch == QLatin1Char('*')) {
            if (i + 1 < pattern.size() && pattern.at(i + 1) == QLatin1Char('*')) {
                if (i + 2 < pattern.size() && pattern.at(i + 2) == QLatin1Char('/')) {
                    rx.append(QStringLiteral("(?:.*/)?"));
                    i += 2;
                } else {
                    rx.append(QStringLiteral(".*"));
                    ++i;
                }
            } else {
                rx.append(QStringLiteral("[^/]*"));
            }
        } else if (ch == QLatin1Char('?')) {
            rx.append(QStringLiteral("[^/]"));
        } else {
            rx.append(QRegularExpression::escape(QString(ch)));
        }
    }
    rx.append(QLatin1Char('$'));
    return QRegularExpression(rx, QRegularExpression::CaseInsensitiveOption);
}

} // namespace

namespace detail {

void CompiledRuleSet::compile(const QStringList& patterns, bool emptyMeansMatchAll)
{
    rules.clear();
    hasNegation = false;
    matchAllFast = false;
    if (patterns.isEmpty()) {
        matchAllFast = emptyMeansMatchAll;
        return;
    }
    rules.reserve(patterns.size());
    for (const QString& raw : patterns) {
        QString pattern = QDir::fromNativeSeparators(raw.trimmed());
        if (pattern.isEmpty() || pattern.startsWith(QLatin1Char('#'))) {
            continue;
        }
        CompiledRule r;
        if (pattern.startsWith(QLatin1Char('!'))) {
            r.negated = true;
            pattern.remove(0, 1);
            if (pattern.isEmpty()) continue;
            hasNegation = true;
        } else if (pattern.startsWith(QStringLiteral("\\#"))
                   || pattern.startsWith(QStringLiteral("\\!"))) {
            pattern.remove(0, 1);
        }
        if (pattern.startsWith(QLatin1Char('/'))) {
            r.anchored = true;
            pattern.remove(0, 1);
        }
        r.dirOnly = pattern.endsWith(QLatin1Char('/'));
        while (pattern.endsWith(QLatin1Char('/')) && pattern.size() > 1) {
            pattern.chop(1);
        }
        if (pattern.isEmpty()) continue;
        r.hasSlash = pattern.contains(QLatin1Char('/'));
        if (!r.negated && !r.anchored && !r.dirOnly && !r.hasSlash
            && (pattern == QLatin1String("*") || pattern == QLatin1String("**"))) {
            r.matchAll = true;
        } else {
            r.regex = globPatternToRegex(pattern);
        }
        rules.append(std::move(r));
    }
    if (rules.isEmpty()) {
        matchAllFast = emptyMeansMatchAll;
    } else if (rules.size() == 1 && rules.first().matchAll) {
        matchAllFast = true;
    }
}

bool CompiledRuleSet::matches(const QString& relativePath) const
{
    if (matchAllFast) return true;
    if (rules.isEmpty()) return false;

    const bool hasBackslash = relativePath.contains(QLatin1Char('\\'));
    const QString normalizedPath = hasBackslash
        ? QDir::fromNativeSeparators(relativePath)
        : relativePath;
    const bool pathIsDir = normalizedPath.endsWith(QLatin1Char('/'));
    const QString cleanPath = pathIsDir
        ? normalizedPath.left(normalizedPath.size() - 1)
        : normalizedPath;
    const int lastSlash = cleanPath.lastIndexOf(QLatin1Char('/'));
    const QString fileName = lastSlash >= 0 ? cleanPath.mid(lastSlash + 1) : cleanPath;

    QStringList segments;
    bool segmentsSplit = false;
    auto getSegments = [&]() -> const QStringList& {
        if (!segmentsSplit) {
            segments = cleanPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            segmentsSplit = true;
        }
        return segments;
    };

    bool matched = false;
    for (const CompiledRule& r : rules) {
        if (r.matchAll) {
            matched = !r.negated;
            continue;
        }
        bool hit = false;
        if (r.dirOnly) {
            const QStringList& segs = getSegments();
            const int dirSegCount = pathIsDir ? segs.size() : qMax(0, segs.size() - 1);
            if (r.anchored || r.hasSlash) {
                if (pathIsDir && r.regex.match(cleanPath).hasMatch()) {
                    hit = true;
                } else {
                    QString prefix;
                    for (int s = 0; s < dirSegCount; ++s) {
                        if (!prefix.isEmpty()) prefix.append(QLatin1Char('/'));
                        prefix.append(segs.at(s));
                        if (r.regex.match(prefix).hasMatch()) {
                            hit = true;
                            break;
                        }
                    }
                }
            } else {
                for (int s = 0; s < dirSegCount; ++s) {
                    if (r.regex.match(segs.at(s)).hasMatch()) {
                        hit = true;
                        break;
                    }
                }
            }
        } else if (r.anchored || r.hasSlash) {
            if (r.regex.match(cleanPath).hasMatch()) {
                hit = true;
            } else if (!pathIsDir) {
                const QStringList& segs = getSegments();
                QString prefix;
                for (int s = 0; s + 1 < segs.size(); ++s) {
                    if (!prefix.isEmpty()) prefix.append(QLatin1Char('/'));
                    prefix.append(segs.at(s));
                    if (r.regex.match(prefix).hasMatch()) {
                        hit = true;
                        break;
                    }
                }
            }
        } else {
            if (r.regex.match(fileName).hasMatch() || r.regex.match(cleanPath).hasMatch()) {
                hit = true;
            } else {
                const QStringList& segs = getSegments();
                for (const QString& seg : segs) {
                    if (r.regex.match(seg).hasMatch()) {
                        hit = true;
                        break;
                    }
                }
            }
        }
        if (hit) {
            matched = !r.negated;
        }
    }
    return matched;
}

CompiledPathFilter::CompiledPathFilter(const FolderCompareOptions& options)
{
    includeSet.compile(options.includePatterns, true);
    excludeSet.compile(options.excludePatterns, false);
}

bool CompiledPathFilter::shouldPruneDir(const QString& relativeDir) const
{
    if (relativeDir.isEmpty()) return false;
    if (isInternalBackupPath(relativeDir)) return true;
    if (excludeSet.rules.isEmpty() || excludeSet.hasNegation) return false;
    return excludeSet.matches(relativeDir) || excludeSet.matches(relativeDir + QLatin1Char('/'));
}

bool CompiledPathFilter::shouldInclude(const QString& relativePath) const
{
    if (isInternalBackupPath(relativePath)) return false;
    if (!includeSet.matchAllFast && !includeSet.matches(relativePath)) return false;
    if (!excludeSet.rules.isEmpty() && excludeSet.matches(relativePath)) return false;
    return true;
}

QStringList CompiledPathFilter::prunedExcludeList(const FolderCompareOptions& options) const
{
    if (excludeSet.rules.isEmpty() || excludeSet.hasNegation) {
        return {};
    }
    QStringList out;
    out.reserve(options.excludePatterns.size());
    for (const QString& raw : options.excludePatterns) {
        const QString t = raw.trimmed();
        if (!t.isEmpty() && !t.startsWith(QLatin1Char('#'))) {
            out.append(t);
        }
    }
    return out;
}

} // namespace detail

bool matchesPatterns(const QStringList& patterns, const QString& relativePath)
{
    detail::CompiledRuleSet set;
    set.compile(patterns, false);
    return set.matches(relativePath);
}

bool isInternalBackupPath(const QString& relativePath)
{
    if (relativePath.isEmpty()) return false;
    if (!relativePath.contains(QStringLiteral(".compare_backup"), Qt::CaseInsensitive)) {
        return false;
    }
    const QString norm = relativePath.contains(QLatin1Char('\\'))
        ? QDir::fromNativeSeparators(relativePath)
        : relativePath;
    const QStringList parts = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        if (part.compare(QStringLiteral(".compare_backup"), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool shouldExcludeDirectory(const FolderCompareOptions& options, const QString& relativeDir)
{
    if (relativeDir.isEmpty()) return false;
    if (isInternalBackupPath(relativeDir)) return true;
    if (options.excludePatterns.isEmpty()) return false;
    detail::CompiledRuleSet set;
    set.compile(options.excludePatterns, false);
    if (set.hasNegation) return false;
    return set.matches(relativeDir) || set.matches(relativeDir + QLatin1Char('/'));
}

bool shouldIncludePath(const FolderCompareOptions& options, const QString& relativePath)
{
    if (isInternalBackupPath(relativePath)) return false;
    detail::CompiledPathFilter filter(options);
    return filter.shouldInclude(relativePath);
}

QHash<QString, DirectorySummary> summarizeDirectories(const QVector<FolderEntry>& entries)
{
    QHash<QString, DirectorySummary> out;
    for (const FolderEntry& entry : entries) {
        accumulateEntry(entry, &out);
    }
    for (auto it = out.begin(); it != out.end(); ++it) {
        finalizeSummaryStatus(&it.value());
    }
    return out;
}

QHash<QString, DirectorySummary> summarizeDirectoriesSubset(const QVector<FolderEntry>& entries,
                                                            const QVector<int>& indices)
{
    QHash<QString, DirectorySummary> out;
    for (int idx : indices) {
        if (idx >= 0 && idx < entries.size()) {
            accumulateEntry(entries.at(idx), &out);
        }
    }
    for (auto it = out.begin(); it != out.end(); ++it) {
        finalizeSummaryStatus(&it.value());
    }
    return out;
}

} // namespace foldercompare
