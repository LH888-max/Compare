#include "comparesession.h"

#include "compareworkspace.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace {

const char kSessionFormat[] = "BinaryFileComparerSession";
const int kSessionVersion = 1;
const qint64 kMaximumSessionBytes = 1024 * 1024;
const char kWorkflowSessionFormat[] = "CompareWorkflowSession";
const int kWorkflowSessionVersion = 1;
const qint64 kMaximumWorkflowSessionBytes = 2 * 1024 * 1024;

bool readUInt64(const QJsonObject& object,
                const QString& key,
                quint64* value,
                QString* error)
{
    const QJsonValue jsonValue = object.value(key);
    bool ok = false;
    const QString raw = jsonValue.isString() ? jsonValue.toString() : QString();
    const quint64 parsed = raw.toULongLong(&ok, 10);
    if (!ok || raw.startsWith(QLatin1Char('-'))) {
        if (error) {
            *error = QString::fromUtf8("会话字段无效：") + key;
        }
        return false;
    }
    *value = parsed;
    return true;
}

} // namespace

namespace bincompare {

CompareSession::CompareSession()
    : startOffsetA(0),
      startOffsetB(0),
      compareLength(0),
      lineBytes(16),
      blockSizeMb(64),
      maxDifferences(2000),
      showAllDifferences(false),
      stopAtMaxDifferences(false)
{
}

bool saveCompareSession(const QString& path,
                        const CompareSession& session,
                        QString* error)
{
    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kSessionFormat));
    root.insert(QStringLiteral("version"), kSessionVersion);
    root.insert(QStringLiteral("leftPath"), session.leftPath);
    root.insert(QStringLiteral("rightPath"), session.rightPath);
    root.insert(QStringLiteral("startOffsetA"), QString::number(session.startOffsetA));
    root.insert(QStringLiteral("startOffsetB"), QString::number(session.startOffsetB));
    root.insert(QStringLiteral("compareLength"), QString::number(session.compareLength));
    root.insert(QStringLiteral("lineBytes"), session.lineBytes);
    root.insert(QStringLiteral("blockSizeMb"), session.blockSizeMb);
    root.insert(QStringLiteral("maxDifferences"), QString::number(session.maxDifferences));
    root.insert(QStringLiteral("showAllDifferences"), session.showAllDifferences);
    root.insert(QStringLiteral("stopAtMaxDifferences"), session.stopAtMaxDifferences);

    QJsonArray bookmarks;
    for (int i = 0; i < session.bookmarks.size(); ++i) {
        bookmarks.append(QString::number(session.bookmarks.at(i)));
    }
    root.insert(QStringLiteral("bookmarks"), bookmarks);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QString::fromUtf8("无法写入会话文件：") + file.errorString();
        }
        return false;
    }
    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) {
        if (error) {
            *error = QString::fromUtf8("无法保存会话文件：") + file.errorString();
        }
        return false;
    }
    return true;
}

bool loadCompareSession(const QString& path,
                        CompareSession* session,
                        QString* error)
{
    if (!session) {
        if (error) {
            *error = QString::fromUtf8("会话输出参数无效。");
        }
        return false;
    }

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0
        || info.size() > kMaximumSessionBytes) {
        if (error) {
            *error = QString::fromUtf8("会话文件不存在或超过 1 MiB 安全上限。");
        }
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QString::fromUtf8("无法读取会话文件：") + file.errorString();
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = QString::fromUtf8("会话文件不是有效的 JSON：") + parseError.errorString();
        }
        return false;
    }

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("format")).toString() != QString::fromLatin1(kSessionFormat)
        || root.value(QStringLiteral("version")).toInt(-1) != kSessionVersion) {
        if (error) {
            *error = QString::fromUtf8("不支持的会话格式或版本。");
        }
        return false;
    }

    CompareSession loaded;
    loaded.leftPath = root.value(QStringLiteral("leftPath")).toString();
    loaded.rightPath = root.value(QStringLiteral("rightPath")).toString();
    if (!readUInt64(root, QStringLiteral("startOffsetA"), &loaded.startOffsetA, error)
        || !readUInt64(root, QStringLiteral("startOffsetB"), &loaded.startOffsetB, error)
        || !readUInt64(root, QStringLiteral("compareLength"), &loaded.compareLength, error)
        || !readUInt64(root, QStringLiteral("maxDifferences"), &loaded.maxDifferences, error)) {
        return false;
    }

    loaded.lineBytes = root.value(QStringLiteral("lineBytes")).toInt(0);
    loaded.blockSizeMb = root.value(QStringLiteral("blockSizeMb")).toInt(0);
    if (loaded.lineBytes < 1 || loaded.lineBytes > 256
        || loaded.blockSizeMb < 1 || loaded.blockSizeMb > 1024
        || loaded.maxDifferences == 0
        || !root.value(QStringLiteral("showAllDifferences")).isBool()
        || !root.value(QStringLiteral("stopAtMaxDifferences")).isBool()) {
        if (error) {
            *error = QString::fromUtf8("会话中的比较参数超出有效范围。");
        }
        return false;
    }
    loaded.showAllDifferences = root.value(QStringLiteral("showAllDifferences")).toBool();
    loaded.stopAtMaxDifferences = root.value(QStringLiteral("stopAtMaxDifferences")).toBool();

    const QJsonValue bookmarkValue = root.value(QStringLiteral("bookmarks"));
    if (!bookmarkValue.isArray()) {
        if (error) {
            *error = QString::fromUtf8("会话中的书签列表无效。");
        }
        return false;
    }
    const QJsonArray bookmarkArray = bookmarkValue.toArray();
    for (int i = 0; i < bookmarkArray.size(); ++i) {
        bool ok = false;
        const QString raw = bookmarkArray.at(i).isString()
            ? bookmarkArray.at(i).toString()
            : QString();
        const quint64 bookmark = raw.toULongLong(&ok, 10);
        if (!ok || raw.startsWith(QLatin1Char('-'))) {
            if (error) {
                *error = QString::fromUtf8("会话中包含无效书签。");
            }
            return false;
        }
        loaded.bookmarks.append(bookmark);
    }
    std::sort(loaded.bookmarks.begin(), loaded.bookmarks.end());
    loaded.bookmarks.erase(std::unique(loaded.bookmarks.begin(), loaded.bookmarks.end()),
                           loaded.bookmarks.end());

    *session = loaded;
    return true;
}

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

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QString::fromUtf8("无法写入工作流会话文件：")
                + file.errorString();
        }
        return false;
    }
    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) {
        if (error) {
            *error = QString::fromUtf8("无法原子保存工作流会话文件：")
                + file.errorString();
        }
        return false;
    }
    return true;
}

bool loadWorkflowSession(const QString& path,
                         WorkflowSession* session,
                         QString* error)
{
    if (!session) {
        if (error) {
            *error = QString::fromUtf8("工作流会话输出参数无效。");
        }
        return false;
    }

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0
        || info.size() > kMaximumWorkflowSessionBytes) {
        if (error) {
            *error = QString::fromUtf8("工作流会话文件不存在或超过 2 MiB 安全上限。");
        }
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QString::fromUtf8("无法读取工作流会话文件：")
                + file.errorString();
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = QString::fromUtf8("工作流会话文件不是有效 JSON：")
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
            *error = QString::fromUtf8("不支持的工作流会话格式或版本。");
        }
        return false;
    }
    if (!root.value(QStringLiteral("sessionId")).isString()
        || !root.value(QStringLiteral("workflowId")).isString()
        || !root.value(QStringLiteral("title")).isString()
        || !root.value(QStringLiteral("state")).isObject()
        || !root.value(QStringLiteral("locked")).isBool()) {
        if (error) {
            *error = QString::fromUtf8("工作流会话字段缺失或类型无效。");
        }
        return false;
    }

    WorkflowSession loaded;
    loaded.sessionId = root.value(QStringLiteral("sessionId")).toString();
    loaded.workflowId = root.value(QStringLiteral("workflowId")).toString();
    loaded.title = root.value(QStringLiteral("title")).toString();
    loaded.state = root.value(QStringLiteral("state")).toObject();
    loaded.locked = root.value(QStringLiteral("locked")).toBool();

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
