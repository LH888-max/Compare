#include "comparesession.h"
#include "atomicdocumentwriter.h"

#include "compareworkspace.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace {

const char kWorkflowSessionFormat[] = "CompareWorkflowSession";
const int kWorkflowSessionVersion = 1;
const qint64 kWorkflowBytes = 2 * 1024 * 1024;

} // namespace

namespace bincompare {

bool saveWorkflowSession(const QString& path,
                         const WorkflowSession& session,
                         QString* error)
{
    WorkspaceEntry entry;
    entry.sessionId = session.sessionId;
    entry.workflowId = session.workflowId;
    entry.title = session.title;
    entry.state = session.state;
    entry.locked = session.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"),
                QString::fromLatin1(kWorkflowSessionFormat));
    root.insert(QStringLiteral("version"), kWorkflowSessionVersion);
    root.insert(QStringLiteral("sessionId"), session.sessionId);
    root.insert(QStringLiteral("workflowId"), session.workflowId);
    root.insert(QStringLiteral("title"), session.title);
    root.insert(QStringLiteral("state"), session.state);
    root.insert(QStringLiteral("locked"), session.locked);
    if (!session.inheritFolderRules) {
        root.insert(QStringLiteral("inheritFolderRules"), false);
    }
    if (!session.overriddenRuleKeys.isEmpty()) {
        QJsonArray arr;
        QSet<QString> seen;
        for (const QString& key : session.overriddenRuleKeys) {
            const QString trimmed = key.trimmed();
            if (!trimmed.isEmpty() && !seen.contains(trimmed)) {
                seen.insert(trimmed);
                arr.append(trimmed);
            }
        }
        if (!arr.isEmpty()) {
            root.insert(QStringLiteral("overriddenRuleKeys"), arr);
        }
    }

    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    return atomicwriter::writeBytes(path, data, error);
}

bool loadWorkflowSession(const QString& path,
                         WorkflowSession* session,
                         QString* error)
{
    if (!session) {
        if (error) {
            *error = i18n::tr("工作流会话输出参数无效。");
        }
        return false;
    }

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0
        || info.size() > kWorkflowBytes) {
        if (error) {
            *error = i18n::tr("工作流会话文件不存在或超过 2 MiB 安全上限。");
        }
        return false;
    }

    QByteArray raw;
    QString readErr;
    if (!atomicwriter::readBoundedFile(path, kWorkflowBytes, &raw, &readErr)) {
        if (error) {
            *error = i18n::tr("无法读取工作流会话文件：") + readErr;
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = i18n::tr("工作流会话文件不是有效 JSON：")
                + parseError.errorString();
        }
        return false;
    }

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("format")).toString()
            != QString::fromLatin1(kWorkflowSessionFormat)
        || root.value(QStringLiteral("version")).toInt(-1)
            != kWorkflowSessionVersion) {
        if (error) {
            *error = i18n::tr("不支持的工作流会话格式或版本。");
        }
        return false;
    }
    if (!root.value(QStringLiteral("sessionId")).isString()
        || !root.value(QStringLiteral("workflowId")).isString()
        || !root.value(QStringLiteral("title")).isString()
        || !root.value(QStringLiteral("state")).isObject()
        || !root.value(QStringLiteral("locked")).isBool()) {
        if (error) {
            *error = i18n::tr("工作流会话字段缺失或类型无效。");
        }
        return false;
    }

    WorkflowSession loaded;
    loaded.sessionId = root.value(QStringLiteral("sessionId")).toString();
    loaded.workflowId = root.value(QStringLiteral("workflowId")).toString();
    loaded.title = root.value(QStringLiteral("title")).toString();
    loaded.state = root.value(QStringLiteral("state")).toObject();
    loaded.locked = root.value(QStringLiteral("locked")).toBool();
    if (root.contains(QStringLiteral("inheritFolderRules"))) {
        const QJsonValue v = root.value(QStringLiteral("inheritFolderRules"));
        if (!v.isBool()) {
            if (error) {
                *error = i18n::tr("工作流会话规则继承标记无效。");
            }
            return false;
        }
        loaded.inheritFolderRules = v.toBool(true);
    }
    if (root.contains(QStringLiteral("overriddenRuleKeys"))) {
        const QJsonValue v = root.value(QStringLiteral("overriddenRuleKeys"));
        if (!v.isArray()) {
            if (error) {
                *error = i18n::tr("工作流会话覆盖规则键列表无效。");
            }
            return false;
        }
        QSet<QString> seen;
        for (const QJsonValue& item : v.toArray()) {
            if (!item.isString()) {
                if (error) {
                    *error = i18n::tr("工作流会话覆盖规则键格式无效。");
                }
                return false;
            }
            const QString key = item.toString().trimmed();
            if (!key.isEmpty() && !seen.contains(key)) {
                seen.insert(key);
                loaded.overriddenRuleKeys.append(key);
            }
        }
    }

    WorkspaceEntry entry;
    entry.sessionId = loaded.sessionId;
    entry.workflowId = loaded.workflowId;
    entry.title = loaded.title;
    entry.state = loaded.state;
    entry.locked = loaded.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }
    *session = loaded;
    return true;
}

} // namespace bincompare
