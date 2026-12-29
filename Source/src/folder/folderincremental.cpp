#include "folderincremental.h"
#include "folderpaireval.h"
#include "folderwinfs.h"
#include "i18n.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <algorithm>

namespace {


QString normalizeRelPath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QLatin1Char('/'))) path.remove(0, 1);
    while (path.endsWith(QLatin1Char('/'))) path.chop(1);
    return path;
}

bool isUnderDirPrefix(const QString& entryRel, const QString& dirPrefix)
{
    const QString normEntry = normalizeRelPath(entryRel);
    if (normEntry.compare(dirPrefix, Qt::CaseInsensitive) == 0) {
        return true;
    }
    return normEntry.startsWith(dirPrefix + QLatin1Char('/'), Qt::CaseInsensitive);
}

QString escapeRulePatternName(const QString& name)
{
    if (name.startsWith(QLatin1Char('#')) || name.startsWith(QLatin1Char('!'))) {
        return QLatin1Char('\\') + name;
    }
    return name;
}

void enumerateSingleSideSubtree(const QString& sideRoot,
                                const QString& dirPrefix,
                                bool isRightSide,
                                const foldercompare::FolderCompareOptions& options,
                                const foldercompare::CancelCallback& shouldCancel,
                                bool* canceled,
                                QVector<foldercompare::FolderEntry>* out)
{
    const QString subRoot = QDir::fromNativeSeparators(
        QDir::cleanPath(QDir(sideRoot).filePath(dirPrefix)));
    const QFileInfo subInfo(subRoot);
    if (!subInfo.exists() || !subInfo.isDir()) {
        return;
    }

    struct PendingDir {
        QString absPath;
        QString relPrefix;
    };
    QVector<PendingDir> stack;
    stack.append(PendingDir{subRoot, normalizeRelPath(dirPrefix)});
    QVector<foldercompare::winfs::RawDirEntry> rawChildren;

    while (!stack.isEmpty()) {
        if (shouldCancel && shouldCancel()) {
            *canceled = true;
            return;
        }
        const PendingDir cur = stack.takeLast();
        if (!foldercompare::winfs::enumerateDirectory(cur.absPath, &rawChildren)) {
            continue;
        }
        for (const foldercompare::winfs::RawDirEntry& raw : std::as_const(rawChildren)) {
            if (shouldCancel && shouldCancel()) {
                *canceled = true;
                return;
            }
            if (!options.includeHidden && raw.isHidden) {
                continue;
            }
            const QString rel = cur.relPrefix.isEmpty()
                ? raw.name
                : (cur.relPrefix + QLatin1Char('/') + raw.name);
            const QString absPath = cur.absPath.endsWith(QLatin1Char('/'))
                ? (cur.absPath + raw.name)
                : (cur.absPath + QLatin1Char('/') + raw.name);
            const bool isLink = raw.isReparsePoint
                && foldercompare::isReparseLinkKind(raw.linkKind);
            if (isLink) {
                if (!options.compareSymlinks) {
                    continue;
                }
                const qint64 linkSize = raw.isDirectory ? 0 : raw.size;
                if (!foldercompare::shouldIncludePath(options, rel)
                    || !foldercompare::matchesMetadataFilter(options, linkSize, raw.modifiedMs, raw.attributes)) {
                    continue;
                }
                foldercompare::winfs::LinkMetadata linkMeta;
                (void)foldercompare::winfs::inspectReparsePoint(absPath, raw.linkKind, &linkMeta);
                const foldercompare::LinkKind resolvedKind = linkMeta.kind != foldercompare::LinkKind::None
                    ? linkMeta.kind : raw.linkKind;
                foldercompare::FolderEntry entry;
                entry.relativePath = rel;
                entry.isDirectory = false;
                if (!isRightSide) {
                    entry.leftPath = absPath;
                    entry.leftSize = linkSize;
                    entry.leftModifiedMs = raw.modifiedMs;
                    entry.leftAttributes = raw.attributes;
                    entry.leftLinkKind = resolvedKind;
                    if (!linkMeta.target.isEmpty() || linkMeta.broken) {
                        auto& ex = entry.ensureExtra();
                        ex.leftLinkTarget = linkMeta.target;
                        ex.leftLinkBroken = linkMeta.broken;
                    }
                    entry.status = foldercompare::LeftOnly;
                    entry.detail = i18n::tr("仅左侧存在");
                } else {
                    entry.rightPath = absPath;
                    entry.rightSize = linkSize;
                    entry.rightModifiedMs = raw.modifiedMs;
                    entry.rightAttributes = raw.attributes;
                    entry.rightLinkKind = resolvedKind;
                    if (!linkMeta.target.isEmpty() || linkMeta.broken) {
                        auto& ex = entry.ensureExtra();
                        ex.rightLinkTarget = linkMeta.target;
                        ex.rightLinkBroken = linkMeta.broken;
                    }
                    entry.status = foldercompare::RightOnly;
                    entry.detail = i18n::tr("仅右侧存在");
                }
                out->append(std::move(entry));
                continue;
            }
            if (raw.isDirectory) {
                if (foldercompare::shouldExcludeDirectory(options, rel)) {
                    continue;
                }
                stack.append(PendingDir{absPath, rel});
                continue;
            }
            if (!foldercompare::shouldIncludePath(options, rel)
                || !foldercompare::matchesMetadataFilter(options, raw.size, raw.modifiedMs, raw.attributes)) {
                continue;
            }
            foldercompare::FolderEntry entry;
            entry.relativePath = rel;
            entry.isDirectory = false;
            QString peVer;
            if (options.compareFileVersions && options.versionExtractor) {
                (void)options.versionExtractor(absPath, &peVer);
            }
            if (!isRightSide) {
                entry.leftPath = absPath;
                entry.leftSize = raw.size;
                entry.leftModifiedMs = raw.modifiedMs;
                entry.leftAttributes = raw.attributes;
                if (!peVer.isEmpty()) entry.ensureExtra().leftVersion = peVer;
                entry.status = foldercompare::LeftOnly;
                entry.detail = i18n::tr("仅左侧存在");
            } else {
                entry.rightPath = absPath;
                entry.rightSize = raw.size;
                entry.rightModifiedMs = raw.modifiedMs;
                entry.rightAttributes = raw.attributes;
                if (!peVer.isEmpty()) entry.ensureExtra().rightVersion = peVer;
                entry.status = foldercompare::RightOnly;
                entry.detail = i18n::tr("仅右侧存在");
            }
            out->append(std::move(entry));
        }
    }
}

bool compareSingleFilePair(const QString& leftRoot,
                           const QString& rightRoot,
                           const QString& relPath,
                           const foldercompare::FolderCompareOptions& options,
                           const foldercompare::CancelCallback& shouldCancel,
                           bool* canceled,
                           bool* existsAny,
                           foldercompare::FolderEntry* outEntry)
{
    const QString leftAbs = QDir(leftRoot).filePath(relPath);
    const QString rightAbs = QDir(rightRoot).filePath(relPath);
    const foldercompare::winfs::FileStatResult lStat = foldercompare::winfs::statSinglePath(leftAbs);
    const foldercompare::winfs::FileStatResult rStat = foldercompare::winfs::statSinglePath(rightAbs);
    const bool leftIsLink = lStat.exists && foldercompare::isReparseLinkKind(lStat.linkKind);
    const bool rightIsLink = rStat.exists && foldercompare::isReparseLinkKind(rStat.linkKind);
    const bool hasLeft = lStat.exists
        && (options.compareSymlinks ? (!lStat.isDirectory || leftIsLink) : (!lStat.isDirectory && !leftIsLink));
    const bool hasRight = rStat.exists
        && (options.compareSymlinks ? (!rStat.isDirectory || rightIsLink) : (!rStat.isDirectory && !rightIsLink));

    if (!hasLeft && !hasRight) {
        *existsAny = false;
        return true;
    }

    if (hasLeft != hasRight) {
        const bool isLeft = hasLeft;
        const auto& st = isLeft ? lStat : rStat;
        const QString& abs = isLeft ? leftAbs : rightAbs;
        const bool isLink = isLeft ? leftIsLink : rightIsLink;
        const qint64 effSize = (isLink && st.isDirectory) ? 0 : st.size;
        if ((!options.includeHidden && st.isHidden)
            || !foldercompare::shouldIncludePath(options, relPath)
            || !foldercompare::matchesMetadataFilter(options, effSize, st.modifiedMs, st.attributes)) {
            *existsAny = false;
            return true;
        }
        *existsAny = true;
        foldercompare::FolderEntry e;
        e.relativePath = relPath;
        foldercompare::winfs::LinkMetadata linkMeta;
        foldercompare::LinkKind resolvedKind = foldercompare::LinkKind::None;
        if (isLink) {
            (void)foldercompare::winfs::inspectReparsePoint(abs, st.linkKind, &linkMeta);
            resolvedKind = linkMeta.kind != foldercompare::LinkKind::None ? linkMeta.kind : st.linkKind;
        }
        QString peVer;
        if (!isLink && options.compareFileVersions && options.versionExtractor) {
            (void)options.versionExtractor(abs, &peVer);
        }
        if (isLeft) {
            e.leftPath = abs;
            e.leftSize = effSize;
            e.leftModifiedMs = st.modifiedMs;
            e.leftAttributes = st.attributes;
            e.leftLinkKind = resolvedKind;
            if (!linkMeta.target.isEmpty() || linkMeta.broken || !peVer.isEmpty()) {
                auto& ex = e.ensureExtra();
                ex.leftLinkTarget = linkMeta.target;
                ex.leftLinkBroken = linkMeta.broken;
                ex.leftVersion = peVer;
            }
            e.status = foldercompare::LeftOnly;
            e.detail = i18n::tr("仅左侧存在");
        } else {
            e.rightPath = abs;
            e.rightSize = effSize;
            e.rightModifiedMs = st.modifiedMs;
            e.rightAttributes = st.attributes;
            e.rightLinkKind = resolvedKind;
            if (!linkMeta.target.isEmpty() || linkMeta.broken || !peVer.isEmpty()) {
                auto& ex = e.ensureExtra();
                ex.rightLinkTarget = linkMeta.target;
                ex.rightLinkBroken = linkMeta.broken;
                ex.rightVersion = peVer;
            }
            e.status = foldercompare::RightOnly;
            e.detail = i18n::tr("仅右侧存在");
        }
        *outEntry = e;
        return true;
    }

    *existsAny = true;
    // Both sides exist: compare only this parent directory with an exact filename filter
    // so all rules (exact content, rules compare, structured JSON/XML/INI, DST, tolerance)
    // behave identically to full compareFolders().
    const int lastSlash = relPath.lastIndexOf(QLatin1Char('/'));
    const QString parentRel = lastSlash >= 0 ? relPath.left(lastSlash) : QString();
    const QString fileName = lastSlash >= 0 ? relPath.mid(lastSlash + 1) : relPath;
    const QString subLeft = parentRel.isEmpty() ? leftRoot : QDir(leftRoot).filePath(parentRel);
    const QString subRight = parentRel.isEmpty() ? rightRoot : QDir(rightRoot).filePath(parentRel);

    foldercompare::FolderCompareOptions singleOpts = options;
    singleOpts.includePatterns = {escapeRulePatternName(fileName)};
    singleOpts.excludePatterns.clear();
    singleOpts.compareEmptyDirs = false;
    singleOpts.expandArchives = false;
    singleOpts.scanCache.reset();

    // Exclude immediate subdirectories inside parentRel (dir-only trailing '/') so we never
    // recurse into unrelated subtrees or exclude a file sharing the same name as a sibling dir.
    const auto collectSubdirs = [](const QString& dirPath, QSet<QString>* names) {
        QVector<foldercompare::winfs::RawDirEntry> entries;
        if (foldercompare::winfs::enumerateDirectory(dirPath, &entries)) {
            for (const auto& entry : std::as_const(entries)) {
                if (entry.isDirectory && !entry.isReparsePoint) {
                    names->insert(entry.name);
                }
            }
        }
    };
    QSet<QString> subdirsToPrune;
    collectSubdirs(subLeft, &subdirsToPrune);
    collectSubdirs(subRight, &subdirsToPrune);
    for (const QString& sd : std::as_const(subdirsToPrune)) {
        singleOpts.excludePatterns.append(escapeRulePatternName(sd) + QLatin1Char('/'));
    }

    const foldercompare::FolderCompareResult subRes = foldercompare::compareFolders(
        subLeft, subRight, singleOpts, shouldCancel);
    if (subRes.canceled) {
        *canceled = true;
        return false;
    }
    if (!subRes.ok) {
        foldercompare::FolderEntry errEntry;
        errEntry.relativePath = relPath;
        errEntry.leftPath = leftAbs;
        errEntry.rightPath = rightAbs;
        errEntry.leftSize = lStat.size;
        errEntry.rightSize = rStat.size;
        errEntry.leftModifiedMs = lStat.modifiedMs;
        errEntry.rightModifiedMs = rStat.modifiedMs;
        errEntry.leftAttributes = lStat.attributes;
        errEntry.rightAttributes = rStat.attributes;
        errEntry.status = foldercompare::ReadError;
        errEntry.detail = subRes.error.isEmpty() ? i18n::tr("局部刷新读取失败") : subRes.error;
        *outEntry = errEntry;
        return true;
    }
    for (const foldercompare::FolderEntry& cand : subRes.entries) {
        if (!cand.isDirectory
            && cand.relativePath.compare(fileName, Qt::CaseInsensitive) == 0) {
            foldercompare::FolderEntry fixed = cand;
            fixed.relativePath = relPath;
            *outEntry = fixed;
            return true;
        }
    }
    *existsAny = false;
    return true;
}

} // namespace

namespace foldercompare {

IncrementalRefreshResult refreshFolderSubset(const QString& leftRoot,
                                             const QString& rightRoot,
                                             const QVector<FolderEntry>& existingEntries,
                                             const IncrementalRefreshRequest& request,
                                             const FolderCompareOptions& options,
                                             CancelCallback shouldCancel)
{
    IncrementalRefreshResult result;
    if (leftRoot.trimmed().isEmpty() || rightRoot.trimmed().isEmpty()) {
        result.error = i18n::tr("请先完成文件夹比较，再执行局部刷新。");
        return result;
    }
    if (isSnapshotPath(leftRoot) || isSnapshotPath(rightRoot)) {
        result.error = i18n::tr("目录快照模式暂不支持局部刷新，请使用重新比较。");
        return result;
    }
    if (!QFileInfo(leftRoot).isDir() || !QFileInfo(rightRoot).isDir()) {
        result.error = i18n::tr("左右根目录不存在或不是本地文件夹。");
        return result;
    }

    // Deduplicate and prune nested directory prefixes.
    QStringList dirPrefixes;
    for (const QString& raw : request.relativeDirPrefixes) {
        const QString norm = normalizeRelPath(raw);
        if (!norm.isEmpty() && !dirPrefixes.contains(norm, Qt::CaseInsensitive)) {
            dirPrefixes.append(norm);
        }
    }
    std::sort(dirPrefixes.begin(), dirPrefixes.end(), [](const QString& a, const QString& b) {
        return a.size() < b.size();
    });
    QStringList minimalDirs;
    for (const QString& d : dirPrefixes) {
        bool covered = false;
        for (const QString& parent : minimalDirs) {
            if (isUnderDirPrefix(d, parent)) {
                covered = true;
                break;
            }
        }
        if (!covered) minimalDirs.append(d);
    }

    QStringList fileTargets;
    for (const QString& raw : request.relativeFilePaths) {
        const QString norm = normalizeRelPath(raw);
        if (norm.isEmpty() || norm.contains(QLatin1String("::"))) {
            continue; // Skip archive virtual entries
        }
        bool coveredByDir = false;
        for (const QString& d : minimalDirs) {
            if (isUnderDirPrefix(norm, d)) {
                coveredByDir = true;
                break;
            }
        }
        if (!coveredByDir && !fileTargets.contains(norm, Qt::CaseInsensitive)) {
            fileTargets.append(norm);
        }
    }

    if (minimalDirs.isEmpty() && fileTargets.isEmpty()) {
        result.error = i18n::tr("当前选中项没有可局部刷新的本地普通文件或子目录。");
        return result;
    }

    // Separate untouched entries from targets being refreshed.
    QSet<QString> fileTargetKeys;
    for (const QString& f : fileTargets) {
        fileTargetKeys.insert(f.toLower());
    }

    QVector<FolderEntry> kept;
    kept.reserve(existingEntries.size());
    QSet<QString> oldTargetKeys;
    QHash<QString, FolderEntry> oldTargetedByKey;
    for (const FolderEntry& entry : existingEntries) {
        const QString norm = normalizeRelPath(entry.relativePath);
        const QString lowerKey = norm.toLower();
        bool targeted = fileTargetKeys.contains(lowerKey);
        if (!targeted) {
            for (const QString& d : minimalDirs) {
                if (isUnderDirPrefix(norm, d)) {
                    targeted = true;
                    break;
                }
            }
        }
        if (targeted) {
            oldTargetKeys.insert(lowerKey);
            oldTargetedByKey.insert(lowerKey, entry);
        } else {
            kept.append(entry);
        }
    }

    QVector<FolderEntry> refreshed;
    bool canceled = false;

    for (const QString& dirPrefix : minimalDirs) {
        if (shouldCancel && shouldCancel()) {
            canceled = true;
            break;
        }
        const QString leftSub = QDir(leftRoot).filePath(dirPrefix);
        const QString rightSub = QDir(rightRoot).filePath(dirPrefix);
        const bool leftExists = QFileInfo(leftSub).isDir();
        const bool rightExists = QFileInfo(rightSub).isDir();
        if (leftExists && rightExists) {
            FolderCompareOptions subOpts = options;
            subOpts.scanCache.reset();
            const FolderCompareResult sub = compareFolders(leftSub, rightSub, subOpts, shouldCancel);
            if (sub.canceled) {
                canceled = true;
                break;
            }
            if (!sub.ok) {
                result.error = i18n::tr("子目录局部刷新失败（%1）：%2").arg(dirPrefix, sub.error);
                return result;
            }
            for (FolderEntry e : sub.entries) {
                const QString subRel = normalizeRelPath(e.relativePath);
                e.relativePath = subRel.isEmpty()
                    ? dirPrefix
                    : (dirPrefix + QLatin1Char('/') + subRel);
                if (e.isDirectory && !e.relativePath.endsWith(QLatin1Char('/'))) {
                    e.relativePath.append(QLatin1Char('/'));
                }
                refreshed.append(e);
            }
        } else if (leftExists) {
            enumerateSingleSideSubtree(leftRoot, dirPrefix, false, options, shouldCancel, &canceled, &refreshed);
        } else if (rightExists) {
            enumerateSingleSideSubtree(rightRoot, dirPrefix, true, options, shouldCancel, &canceled, &refreshed);
        }
        if (canceled) break;
    }

    if (!canceled) {
        const auto toRootPrefix = [](const QString& root) {
            QString clean = QDir::cleanPath(root);
            if (!clean.isEmpty() && !clean.endsWith(QLatin1Char('/'))) {
                clean.append(QLatin1Char('/'));
            }
            return clean;
        };
        const QString leftRootPrefix = toRootPrefix(leftRoot);
        const QString rightRootPrefix = toRootPrefix(rightRoot);
        std::atomic<quint64> bytesCompared{0};
        for (const QString& fileRel : fileTargets) {
            if (shouldCancel && shouldCancel()) {
                canceled = true;
                break;
            }
            const auto oldIt = oldTargetedByKey.constFind(fileRel.toLower());
            const bool preserveCustomPair = (oldIt != oldTargetedByKey.constEnd())
                && !oldIt->isDirectory
                && (options.ignoreFolderStructure || !oldIt->rightRelativePath.isEmpty());
            if (preserveCustomPair) {
                const FolderEntry& prev = *oldIt;
                const foldercompare::winfs::FileStatResult lStat =
                    prev.leftPath.isEmpty() ? foldercompare::winfs::FileStatResult{}
                                            : foldercompare::winfs::statSinglePath(prev.leftPath);
                const foldercompare::winfs::FileStatResult rStat =
                    prev.rightPath.isEmpty() ? foldercompare::winfs::FileStatResult{}
                                             : foldercompare::winfs::statSinglePath(prev.rightPath);
                const bool hasLeft = lStat.exists && !lStat.isDirectory;
                const bool hasRight = rStat.exists && !rStat.isDirectory;
                if (!hasLeft && !hasRight) {
                    continue;
                }
                FolderEntry updated = prev;
                updated.detail.clear();
                quint8 pairFlags = 0;
                if (hasLeft) {
                    pairFlags |= detail::PairHasLeft;
                    updated.leftSize = lStat.size;
                    updated.leftModifiedMs = lStat.modifiedMs;
                    updated.leftAttributes = lStat.attributes;
                } else {
                    updated.leftPath.clear();
                    updated.leftSize = -1;
                    updated.leftModifiedMs = 0;
                }
                if (hasRight) {
                    pairFlags |= detail::PairHasRight;
                    updated.rightSize = rStat.size;
                    updated.rightModifiedMs = rStat.modifiedMs;
                    updated.rightAttributes = rStat.attributes;
                } else {
                    updated.rightPath.clear();
                    updated.rightSize = -1;
                    updated.rightModifiedMs = 0;
                }
                if (!prev.rightRelativePath.isEmpty()) {
                    pairFlags |= detail::PairAlignedOverride;
                }
                const QString savedRel = updated.relativePath;
                const QString savedRightRel = updated.rightRelativePath;
                if (hasLeft) {
                    updated.relativePath = normalizeRelPath(QDir(leftRoot).relativeFilePath(prev.leftPath));
                }
                if (hasRight) {
                    updated.rightRelativePath = normalizeRelPath(QDir(rightRoot).relativeFilePath(prev.rightPath));
                }
                detail::evaluateEntryInPlace(
                    updated, pairFlags, nullptr, leftRootPrefix, rightRootPrefix,
                    options, &bytesCompared, shouldCancel, {}, &canceled);
                if (canceled) break;
                updated.relativePath = savedRel;
                updated.rightRelativePath = savedRightRel;
                refreshed.append(std::move(updated));
                continue;
            }
            bool existsAny = false;
            FolderEntry updated;
            if (!compareSingleFilePair(leftRoot, rightRoot, fileRel, options,
                                       shouldCancel, &canceled, &existsAny, &updated)) {
                if (canceled) break;
                continue;
            }
            if (existsAny) {
                refreshed.append(updated);
            }
        }
    }

    if (canceled) {
        result.canceled = true;
        result.error = i18n::tr("局部刷新已取消。");
        return result;
    }

    QSet<QString> newKeys;
    for (const FolderEntry& e : refreshed) {
        const QString key = normalizeRelPath(e.relativePath).toLower();
        if (newKeys.contains(key)) continue;
        newKeys.insert(key);
        if (oldTargetKeys.contains(key)) {
            ++result.refreshedItems;
        } else {
            ++result.addedItems;
        }
        kept.append(e);
    }
    for (const QString& oldKey : oldTargetKeys) {
        if (!newKeys.contains(oldKey)) {
            ++result.removedItems;
        }
    }

    std::sort(kept.begin(), kept.end(), [](const FolderEntry& a, const FolderEntry& b) {
        return a.relativePath.compare(b.relativePath, Qt::CaseInsensitive) < 0;
    });

    result.mergedEntries = std::move(kept);
    result.ok = true;
    return result;
}

} // namespace foldercompare
