#include "sessionfoldertree.h"

#include "i18n.h"
#include "settingsstore.h"
#include "workflowid.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace sessionfoldertree {

namespace {

inline constexpr const char* kExplicitFoldersKey = "home/sessionFolders";
inline constexpr const char* kFolderRulesPrefix = "home/sessionFolderRules/";

QString folderRulesKey(const QString& folderPath)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(folderPath);
    if (norm.isEmpty()) {
        return {};
    }
    return QString::fromLatin1(kFolderRulesPrefix)
        + QString::fromLatin1(norm.toUtf8().toHex());
}

void addWithAncestors(const QString& rawPath, QSet<QString>* out)
{
    if (!out) return;
    const QString norm = settingsstore::normalizeSessionFolderPath(rawPath);
    if (norm.isEmpty()) return;
    for (const QString& anc : ancestorChain(norm)) {
        out->insert(anc);
    }
}

void mergeConfigInto(FolderRuleConfig* target, const FolderRuleConfig& overlay)
{
    if (!target) return;
    if (overlay.includePatterns.has_value()) target->includePatterns = overlay.includePatterns;
    if (overlay.excludePatterns.has_value()) target->excludePatterns = overlay.excludePatterns;
    if (overlay.includeHidden.has_value()) target->includeHidden = overlay.includeHidden;
    if (overlay.exactContent.has_value()) target->exactContent = overlay.exactContent;
    if (overlay.ignoreWhitespace.has_value()) target->ignoreWhitespace = overlay.ignoreWhitespace;
    if (overlay.ignoreCase.has_value()) target->ignoreCase = overlay.ignoreCase;
    if (overlay.ignoreComments.has_value()) target->ignoreComments = overlay.ignoreComments;
    if (overlay.ignoreRegex.has_value()) target->ignoreRegex = overlay.ignoreRegex;
    if (overlay.numericTolerance.has_value()) target->numericTolerance = overlay.numericTolerance;
    for (auto it = overlay.workflowOverrides.cbegin(); it != overlay.workflowOverrides.cend(); ++it) {
        QJsonObject merged = target->workflowOverrides.value(it.key());
        const QJsonObject clean = stripTransientKeys(it.value());
        for (auto jt = clean.constBegin(); jt != clean.constEnd(); ++jt) {
            merged.insert(jt.key(), jt.value());
        }
        if (!merged.isEmpty()) {
            target->workflowOverrides.insert(it.key(), merged);
        }
    }
}

QString remapSubtreePath(const QString& candidate,
                         const QString& oldPrefix,
                         const QString& newPrefix)
{
    if (candidate == oldPrefix) {
        return newPrefix;
    }
    const QString slashPrefix = oldPrefix + QLatin1Char('/');
    if (candidate.startsWith(slashPrefix)) {
        const QString suffix = candidate.mid(slashPrefix.size());
        return newPrefix.isEmpty() ? suffix : (newPrefix + QLatin1Char('/') + suffix);
    }
    return candidate;
}

} // namespace

bool FolderRuleConfig::isEmpty() const
{
    return ruleCount() == 0;
}

int FolderRuleConfig::ruleCount() const
{
    int count = 0;
    if (includePatterns.has_value()) ++count;
    if (excludePatterns.has_value()) ++count;
    if (includeHidden.has_value()) ++count;
    if (exactContent.has_value()) ++count;
    if (ignoreWhitespace.has_value()) ++count;
    if (ignoreCase.has_value()) ++count;
    if (ignoreComments.has_value()) ++count;
    if (ignoreRegex.has_value()) ++count;
    if (numericTolerance.has_value()) ++count;
    for (auto it = workflowOverrides.cbegin(); it != workflowOverrides.cend(); ++it) {
        count += it.value().size();
    }
    return count;
}

QJsonObject FolderRuleConfig::toJson() const
{
    QJsonObject obj;
    if (includePatterns.has_value()) obj.insert(QStringLiteral("includePatterns"), *includePatterns);
    if (excludePatterns.has_value()) obj.insert(QStringLiteral("excludePatterns"), *excludePatterns);
    if (includeHidden.has_value()) obj.insert(QStringLiteral("includeHidden"), *includeHidden);
    if (exactContent.has_value()) obj.insert(QStringLiteral("exactContent"), *exactContent);
    if (ignoreWhitespace.has_value()) obj.insert(QStringLiteral("ignoreWhitespace"), *ignoreWhitespace);
    if (ignoreCase.has_value()) obj.insert(QStringLiteral("ignoreCase"), *ignoreCase);
    if (ignoreComments.has_value()) obj.insert(QStringLiteral("ignoreComments"), *ignoreComments);
    if (ignoreRegex.has_value()) obj.insert(QStringLiteral("ignoreRegex"), *ignoreRegex);
    if (numericTolerance.has_value() && std::isfinite(*numericTolerance) && *numericTolerance >= 0.0) {
        obj.insert(QStringLiteral("numericTolerance"), *numericTolerance);
    }
    if (!workflowOverrides.isEmpty()) {
        QJsonObject wfMap;
        for (auto it = workflowOverrides.cbegin(); it != workflowOverrides.cend(); ++it) {
            const QJsonObject clean = stripTransientKeys(it.value());
            if (!clean.isEmpty()) {
                wfMap.insert(it.key(), clean);
            }
        }
        if (!wfMap.isEmpty()) {
            obj.insert(QStringLiteral("workflowOverrides"), wfMap);
        }
    }
    return obj;
}

FolderRuleConfig FolderRuleConfig::fromJson(const QJsonObject& obj)
{
    FolderRuleConfig cfg;
    if (obj.value(QStringLiteral("includePatterns")).isString()) {
        cfg.includePatterns = obj.value(QStringLiteral("includePatterns")).toString();
    }
    if (obj.value(QStringLiteral("excludePatterns")).isString()) {
        cfg.excludePatterns = obj.value(QStringLiteral("excludePatterns")).toString();
    }
    if (obj.value(QStringLiteral("includeHidden")).isBool()) {
        cfg.includeHidden = obj.value(QStringLiteral("includeHidden")).toBool();
    }
    if (obj.value(QStringLiteral("exactContent")).isBool()) {
        cfg.exactContent = obj.value(QStringLiteral("exactContent")).toBool();
    }
    if (obj.value(QStringLiteral("ignoreWhitespace")).isBool()) {
        cfg.ignoreWhitespace = obj.value(QStringLiteral("ignoreWhitespace")).toBool();
    }
    if (obj.value(QStringLiteral("ignoreCase")).isBool()) {
        cfg.ignoreCase = obj.value(QStringLiteral("ignoreCase")).toBool();
    }
    if (obj.value(QStringLiteral("ignoreComments")).isBool()) {
        cfg.ignoreComments = obj.value(QStringLiteral("ignoreComments")).toBool();
    }
    if (obj.value(QStringLiteral("ignoreRegex")).isString()) {
        cfg.ignoreRegex = obj.value(QStringLiteral("ignoreRegex")).toString();
    }
    if (obj.value(QStringLiteral("numericTolerance")).isDouble()) {
        const double val = obj.value(QStringLiteral("numericTolerance")).toDouble(-1.0);
        if (std::isfinite(val) && val >= 0.0 && val <= 1.0e12) {
            cfg.numericTolerance = val;
        }
    }
    if (obj.value(QStringLiteral("workflowOverrides")).isObject()) {
        const QJsonObject wfMap = obj.value(QStringLiteral("workflowOverrides")).toObject();
        for (auto it = wfMap.constBegin(); it != wfMap.constEnd(); ++it) {
            if (it.value().isObject()) {
                const QJsonObject clean = stripTransientKeys(it.value().toObject());
                if (!clean.isEmpty()) {
                    cfg.workflowOverrides.insert(it.key(), clean);
                }
            }
        }
    }
    return cfg;
}

bool isTransientRuleKey(const QString& key)
{
    return key.endsWith(QLatin1String("Path"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("PathEdit"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("TemporaryDirectory"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("Bookmarks"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("ManualAlignments"), Qt::CaseInsensitive)
        || key.endsWith(QLatin1String("InputOrigin"), Qt::CaseInsensitive);
}

QJsonObject stripTransientKeys(const QJsonObject& state)
{
    QJsonObject clean;
    for (auto it = state.constBegin(); it != state.constEnd(); ++it) {
        if (!isTransientRuleKey(it.key())) {
            clean.insert(it.key(), it.value());
        }
    }
    return clean;
}

QStringList ancestorChain(const QString& folderPath)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(folderPath);
    if (norm.isEmpty()) {
        return {};
    }
    const QStringList parts = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList chain;
    chain.reserve(parts.size());
    QString acc;
    for (const QString& seg : parts) {
        acc = acc.isEmpty() ? seg : (acc + QLatin1Char('/') + seg);
        chain.append(acc);
    }
    return chain;
}

QString parentFolderPath(const QString& folderPath)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(folderPath);
    const qsizetype slash = norm.lastIndexOf(QLatin1Char('/'));
    return slash > 0 ? norm.left(slash) : QString();
}

bool isSameOrDescendant(const QString& candidatePath, const QString& folderPath)
{
    const QString cand = settingsstore::normalizeSessionFolderPath(candidatePath);
    const QString base = settingsstore::normalizeSessionFolderPath(folderPath);
    if (base.isEmpty()) return false;
    return cand == base || cand.startsWith(base + QLatin1Char('/'));
}

QStringList readExplicitFolders()
{
    const QStringList raw = settingsstore::readCachedValue(
        QString::fromLatin1(kExplicitFoldersKey)).toStringList();
    QSet<QString> unique;
    for (const QString& f : raw) {
        addWithAncestors(f, &unique);
    }
    QStringList sorted(unique.cbegin(), unique.cend());
    std::sort(sorted.begin(), sorted.end(), [](const QString& a, const QString& b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return sorted;
}

void writeExplicitFolders(const QStringList& folders)
{
    QSet<QString> unique;
    for (const QString& f : folders) {
        addWithAncestors(f, &unique);
    }
    QStringList sorted(unique.cbegin(), unique.cend());
    std::sort(sorted.begin(), sorted.end(), [](const QString& a, const QString& b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    if (sorted.isEmpty()) {
        settingsstore::removeCachedKey(QString::fromLatin1(kExplicitFoldersKey), true);
    } else {
        settingsstore::writeCachedValue(QString::fromLatin1(kExplicitFoldersKey), sorted, true);
    }
}

QStringList allFolders(const QStringList& sessionPaths)
{
    QSet<QString> unique;
    for (const QString& f : readExplicitFolders()) {
        addWithAncestors(f, &unique);
    }
    for (const QString& sp : sessionPaths) {
        addWithAncestors(settingsstore::readSavedSessionFolder(sp), &unique);
    }
    QStringList sorted(unique.cbegin(), unique.cend());
    std::sort(sorted.begin(), sorted.end(), [](const QString& a, const QString& b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return sorted;
}

bool createFolder(const QString& rawPath, QString* error)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(rawPath);
    if (norm.isEmpty()) {
        if (error) *error = i18n::tr("分组名称不能为空，且不能使用保留名称“默认”。");
        return false;
    }
    QStringList folders = readExplicitFolders();
    folders.append(norm);
    writeExplicitFolders(folders);
    return true;
}

bool renameOrMoveFolder(const QString& rawOldPath,
                        const QString& rawNewPath,
                        const QStringList& sessionPaths,
                        QString* error)
{
    const QString oldNorm = settingsstore::normalizeSessionFolderPath(rawOldPath);
    const QString newNorm = settingsstore::normalizeSessionFolderPath(rawNewPath);
    if (oldNorm.isEmpty()) {
        if (error) *error = i18n::tr("无法移动或重命名“默认”根分组。");
        return false;
    }
    if (newNorm.isEmpty()) {
        if (error) *error = i18n::tr("目标分组名称不能为空，且不能使用保留名称“默认”。");
        return false;
    }
    if (oldNorm == newNorm) {
        return true;
    }
    if (isSameOrDescendant(newNorm, oldNorm)) {
        if (error) *error = i18n::tr("不能将分组移动到自身或其子分组中。");
        return false;
    }

    const QStringList existing = allFolders(sessionPaths);
    QSet<QString> existingSet;
    existingSet.reserve(existing.size());
    for (const QString& f : existing) {
        existingSet.insert(f);
    }
    QStringList affected;
    QSet<QString> affectedSet;
    for (const QString& f : existing) {
        if (isSameOrDescendant(f, oldNorm)) {
            affected.append(f);
            affectedSet.insert(f);
        }
    }
    if (existingSet.contains(newNorm) && !affectedSet.contains(newNorm)) {
        if (error) *error = i18n::tr("目标分组“%1”已存在，请更换名称或先整理冲突分组。").arg(newNorm);
        return false;
    }
    for (const QString& f : std::as_const(affected)) {
        const QString remapped = remapSubtreePath(f, oldNorm, newNorm);
        if (existingSet.contains(remapped) && !affectedSet.contains(remapped)) {
            if (error) *error = i18n::tr("目标分组“%1”已存在，请更换名称或先整理冲突分组。").arg(remapped);
            return false;
        }
    }

    settingsstore::BatchWriteScope batch;
    QHash<QString, FolderRuleConfig> movedRules;
    for (const QString& f : affected) {
        const FolderRuleConfig cfg = readOwnFolderRules(f);
        if (!cfg.isEmpty()) {
            movedRules.insert(remapSubtreePath(f, oldNorm, newNorm), cfg);
        }
        clearOwnFolderRules(f);
    }
    for (auto it = movedRules.cbegin(); it != movedRules.cend(); ++it) {
        writeOwnFolderRules(it.key(), it.value());
    }

    QStringList updatedExplicit;
    for (const QString& f : readExplicitFolders()) {
        updatedExplicit.append(remapSubtreePath(f, oldNorm, newNorm));
    }
    updatedExplicit.append(newNorm);
    writeExplicitFolders(updatedExplicit);

    for (const QString& sp : sessionPaths) {
        const QString cur = settingsstore::readSavedSessionFolder(sp);
        if (isSameOrDescendant(cur, oldNorm)) {
            settingsstore::writeSavedSessionFolder(sp, remapSubtreePath(cur, oldNorm, newNorm));
        }
    }
    return true;
}

bool deleteFolder(const QString& rawFolderPath,
                  const QStringList& sessionPaths,
                  bool moveSessionsToParent,
                  QString* error)
{
    const QString norm = settingsstore::normalizeSessionFolderPath(rawFolderPath);
    if (norm.isEmpty()) {
        if (error) *error = i18n::tr("不能删除“默认”根分组。");
        return false;
    }

    settingsstore::BatchWriteScope batch;
    const QString fallbackFolder = moveSessionsToParent ? parentFolderPath(norm) : QString();
    for (const QString& f : allFolders(sessionPaths)) {
        if (isSameOrDescendant(f, norm)) {
            clearOwnFolderRules(f);
        }
    }
    QStringList remainingExplicit;
    for (const QString& f : readExplicitFolders()) {
        if (!isSameOrDescendant(f, norm)) {
            remainingExplicit.append(f);
        }
    }
    writeExplicitFolders(remainingExplicit);

    for (const QString& sp : sessionPaths) {
        const QString cur = settingsstore::readSavedSessionFolder(sp);
        if (isSameOrDescendant(cur, norm)) {
            settingsstore::writeSavedSessionFolder(sp, fallbackFolder);
        }
    }
    return true;
}

FolderRuleConfig readOwnFolderRules(const QString& folderPath)
{
    const QString key = folderRulesKey(folderPath);
    if (key.isEmpty()) {
        return {};
    }
    const QByteArray raw = settingsstore::readCachedValue(key).toByteArray();
    if (raw.isEmpty()) {
        return {};
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return {};
    }
    return FolderRuleConfig::fromJson(doc.object());
}

void writeOwnFolderRules(const QString& folderPath, const FolderRuleConfig& config)
{
    const QString key = folderRulesKey(folderPath);
    if (key.isEmpty()) {
        return;
    }
    if (config.isEmpty()) {
        settingsstore::removeCachedKey(key, true);
        return;
    }
    const QByteArray raw = QJsonDocument(config.toJson()).toJson(QJsonDocument::Compact);
    settingsstore::writeCachedValue(key, raw, true);
}

void clearOwnFolderRules(const QString& folderPath)
{
    const QString key = folderRulesKey(folderPath);
    if (!key.isEmpty()) {
        settingsstore::removeCachedKey(key, true);
    }
}

FolderRuleConfig effectiveFolderConfig(const QString& folderPath,
                                       QStringList* contributingFoldersOut)
{
    if (contributingFoldersOut) contributingFoldersOut->clear();
    FolderRuleConfig effective;
    for (const QString& anc : ancestorChain(folderPath)) {
        const FolderRuleConfig own = readOwnFolderRules(anc);
        if (!own.isEmpty()) {
            mergeConfigInto(&effective, own);
            if (contributingFoldersOut) {
                contributingFoldersOut->append(anc);
            }
        }
    }
    return effective;
}

QJsonObject effectiveWorkflowRules(const QString& folderPath,
                                   const QString& workflowId,
                                   QStringList* contributingFoldersOut)
{
    QStringList rawContributors;
    const FolderRuleConfig cfg = effectiveFolderConfig(folderPath, &rawContributors);
    QJsonObject rules;

    const bool isFolderWf = (workflowId == QLatin1String(workflowid::kFolder)
                             || workflowId == QLatin1String(workflowid::kFolderSync));
    const bool isFolderMergeWf = (workflowId == QLatin1String(workflowid::kFolderMerge));
    const bool isTextWf = (workflowId == QLatin1String(workflowid::kText));
    const bool isTableWf = (workflowId == QLatin1String(workflowid::kTable));

    if (isFolderWf) {
        if (cfg.includePatterns.has_value()) {
            rules.insert(QStringLiteral("folderIncludePatterns"), *cfg.includePatterns);
        }
        if (cfg.excludePatterns.has_value()) {
            rules.insert(QStringLiteral("folderExcludePatterns"), *cfg.excludePatterns);
        }
        if (cfg.includeHidden.has_value()) {
            rules.insert(QStringLiteral("folderIncludeHidden"), *cfg.includeHidden);
        }
        if (cfg.exactContent.has_value()) {
            rules.insert(QStringLiteral("folderExactContent"), *cfg.exactContent);
        }
        if (cfg.ignoreWhitespace.has_value()) {
            rules.insert(QStringLiteral("folderCompareRules"), true);
            rules.insert(QStringLiteral("folderRulesIgnoreWs"), *cfg.ignoreWhitespace);
        }
        if (cfg.ignoreCase.has_value()) {
            rules.insert(QStringLiteral("folderCompareRules"), true);
            rules.insert(QStringLiteral("folderRulesIgnoreCase"), *cfg.ignoreCase);
        }
        if (cfg.ignoreComments.has_value()) {
            rules.insert(QStringLiteral("folderCompareRules"), true);
            rules.insert(QStringLiteral("folderRulesIgnoreComments"), *cfg.ignoreComments);
        }
        if (cfg.ignoreRegex.has_value()) {
            rules.insert(QStringLiteral("folderCompareRules"), true);
            rules.insert(QStringLiteral("folderRulesIgnoreRegex"), *cfg.ignoreRegex);
        }
    } else if (isFolderMergeWf) {
        if (cfg.includePatterns.has_value()) {
            rules.insert(QStringLiteral("folderMergeIncludePatterns"), *cfg.includePatterns);
        }
        if (cfg.excludePatterns.has_value()) {
            rules.insert(QStringLiteral("folderMergeExcludePatterns"), *cfg.excludePatterns);
        }
        if (cfg.includeHidden.has_value()) {
            rules.insert(QStringLiteral("folderMergeIncludeHidden"), *cfg.includeHidden);
        }
    } else if (isTextWf) {
        if (cfg.ignoreWhitespace.has_value()) {
            rules.insert(QStringLiteral("textIgnoreWhitespace"), *cfg.ignoreWhitespace);
        }
        if (cfg.ignoreCase.has_value()) {
            rules.insert(QStringLiteral("textIgnoreCase"), *cfg.ignoreCase);
        }
        if (cfg.ignoreComments.has_value()) {
            rules.insert(QStringLiteral("textIgnoreComments"), *cfg.ignoreComments);
        }
        if (cfg.ignoreRegex.has_value()) {
            rules.insert(QStringLiteral("textIgnoreRegex"), *cfg.ignoreRegex);
        }
    } else if (isTableWf) {
        if (cfg.ignoreWhitespace.has_value()) {
            rules.insert(QStringLiteral("tableIgnoreWhitespace"), *cfg.ignoreWhitespace);
        }
        if (cfg.ignoreCase.has_value()) {
            rules.insert(QStringLiteral("tableIgnoreCase"), *cfg.ignoreCase);
        }
        if (cfg.numericTolerance.has_value()) {
            rules.insert(QStringLiteral("tableNumericTolerance"), *cfg.numericTolerance);
        }
    }

    const QJsonObject wfSpecific = stripTransientKeys(cfg.workflowOverrides.value(workflowId));
    for (auto it = wfSpecific.constBegin(); it != wfSpecific.constEnd(); ++it) {
        rules.insert(it.key(), it.value());
    }

    if (contributingFoldersOut) {
        *contributingFoldersOut = rules.isEmpty() ? QStringList{} : rawContributors;
    }
    return rules;
}

QJsonObject applyInheritedRules(const QString& workflowId,
                                const QJsonObject& sessionState,
                                const QString& folderPath,
                                bool inheritFolderRules,
                                const QStringList& overriddenRuleKeys,
                                int* appliedCountOut)
{
    if (appliedCountOut) *appliedCountOut = 0;
    if (!inheritFolderRules || folderPath.isEmpty()) {
        return sessionState;
    }
    const QJsonObject inherited = effectiveWorkflowRules(folderPath, workflowId);
    if (inherited.isEmpty()) {
        return sessionState;
    }
    const QSet<QString> overridden(overriddenRuleKeys.cbegin(), overriddenRuleKeys.cend());
    QJsonObject resolved = sessionState;
    int applied = 0;
    for (auto it = inherited.constBegin(); it != inherited.constEnd(); ++it) {
        if (isTransientRuleKey(it.key()) || overridden.contains(it.key())) {
            continue;
        }
        resolved.insert(it.key(), it.value());
        ++applied;
    }
    if (appliedCountOut) *appliedCountOut = applied;
    return resolved;
}

QStringList computeOverriddenRuleKeys(const QString& workflowId,
                                      const QJsonObject& sessionState,
                                      const QString& folderPath)
{
    if (folderPath.isEmpty()) {
        return {};
    }
    const QJsonObject inherited = effectiveWorkflowRules(folderPath, workflowId);
    if (inherited.isEmpty()) {
        return {};
    }
    QStringList overridden;
    for (auto it = inherited.constBegin(); it != inherited.constEnd(); ++it) {
        if (isTransientRuleKey(it.key())) continue;
        if (sessionState.contains(it.key()) && sessionState.value(it.key()) != it.value()) {
            overridden.append(it.key());
        }
    }
    std::sort(overridden.begin(), overridden.end());
    return overridden;
}

} // namespace sessionfoldertree
