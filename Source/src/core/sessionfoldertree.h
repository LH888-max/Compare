#ifndef SESSIONFOLDERTREE_H
#define SESSIONFOLDERTREE_H

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace sessionfoldertree {

struct FolderRuleConfig {
    std::optional<QString> includePatterns;
    std::optional<QString> excludePatterns;
    std::optional<bool> includeHidden;
    std::optional<bool> exactContent;
    std::optional<bool> ignoreWhitespace;
    std::optional<bool> ignoreCase;
    std::optional<bool> ignoreComments;
    std::optional<QString> ignoreRegex;
    std::optional<double> numericTolerance;
    QHash<QString, QJsonObject> workflowOverrides;

    bool isEmpty() const;
    int ruleCount() const;
    QJsonObject toJson() const;
    static FolderRuleConfig fromJson(const QJsonObject& obj);
};

bool isTransientRuleKey(const QString& key);
QJsonObject stripTransientKeys(const QJsonObject& state);

QStringList ancestorChain(const QString& folderPath);
QString parentFolderPath(const QString& folderPath);
bool isSameOrDescendant(const QString& candidatePath, const QString& folderPath);

QStringList readExplicitFolders();
void writeExplicitFolders(const QStringList& folders);
QStringList allFolders(const QStringList& sessionPaths);

bool createFolder(const QString& rawPath, QString* error = nullptr);
bool renameOrMoveFolder(const QString& rawOldPath,
                        const QString& rawNewPath,
                        const QStringList& sessionPaths,
                        QString* error = nullptr);
bool deleteFolder(const QString& rawFolderPath,
                  const QStringList& sessionPaths,
                  bool moveSessionsToParent = true,
                  QString* error = nullptr);

FolderRuleConfig readOwnFolderRules(const QString& folderPath);
void writeOwnFolderRules(const QString& folderPath, const FolderRuleConfig& config);
void clearOwnFolderRules(const QString& folderPath);

FolderRuleConfig effectiveFolderConfig(const QString& folderPath,
                                       QStringList* contributingFoldersOut = nullptr);
QJsonObject effectiveWorkflowRules(const QString& folderPath,
                                   const QString& workflowId,
                                   QStringList* contributingFoldersOut = nullptr);

QJsonObject applyInheritedRules(const QString& workflowId,
                                const QJsonObject& sessionState,
                                const QString& folderPath,
                                bool inheritFolderRules,
                                const QStringList& overriddenRuleKeys = {},
                                int* appliedCountOut = nullptr);

QStringList computeOverriddenRuleKeys(const QString& workflowId,
                                      const QJsonObject& sessionState,
                                      const QString& folderPath);

} // namespace sessionfoldertree

#endif // SESSIONFOLDERTREE_H
