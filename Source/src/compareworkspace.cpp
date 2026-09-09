#include "compareworkspace.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

#include <cmath>

namespace {

const char kWorkspaceFormat[] = "BinaryFileComparerWorkspace";
const int kWorkspaceVersion = 3;
const int kSessionWorkspaceVersion = 2;
const int kLegacyWorkspaceVersion = 1;
const qint64 kMaximumWorkspaceBytes = 2 * 1024 * 1024;
const int kMaximumWorkspaceSessions = 64;
const int kMaximumStateFields = 64;
const int kMaximumStateStringLength = 32768;
const int kMaximumStateArrayItems = 4096;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

bool readInteger(const QJsonObject& object,
                 const QString& key,
                 int minimum,
                 int maximum,
                 int* value,
                 QString* error)
{
    const QJsonValue jsonValue = object.value(key);
    if (!jsonValue.isDouble()) {
        if (error) {
            *error = text("工作区窗口字段无效：") + key;
        }
        return false;
    }
    const double number = jsonValue.toDouble();
    if (!std::isfinite(number) || std::floor(number) != number
        || number < minimum || number > maximum) {
        if (error) {
            *error = text("工作区窗口字段超出有效范围：") + key;
        }
        return false;
    }
    *value = static_cast<int>(number);
    return true;
}

bool validStateValue(const QJsonValue& value)
{
    if (value.isBool()) {
        return true;
    }
    if (value.isString()) {
        return value.toString().size() <= kMaximumStateStringLength;
    }
    if (value.isDouble()) {
        const double number = value.toDouble();
        return std::isfinite(number) && number >= -1000000000000.0
            && number <= 1000000000000.0;
    }
    if (!value.isArray()) {
        return false;
    }

    const QJsonArray array = value.toArray();
    if (array.size() > kMaximumStateArrayItems) {
        return false;
    }
    for (const QJsonValue& item : array) {
        if (item.isString()) {
            if (item.toString().size() > 64) {
                return false;
            }
            continue;
        }
        if (!item.isObject()) {
            return false;
        }
        const QJsonObject object = item.toObject();
        if (object.isEmpty() || object.size() > 16) {
            return false;
        }
        for (auto field = object.constBegin(); field != object.constEnd(); ++field) {
            const QJsonValue fieldValue = field.value();
            if (field.key().isEmpty() || field.key().size() > 64
                || (fieldValue.isString() && fieldValue.toString().size() > 64)
                || (fieldValue.isDouble()
                    && (!std::isfinite(fieldValue.toDouble())
                        || fieldValue.toDouble() < -1000000000000.0
                        || fieldValue.toDouble() > 1000000000000.0))
                || (!fieldValue.isString() && !fieldValue.isDouble()
                    && !fieldValue.isBool())) {
                return false;
            }
        }
    }
    return true;
}

bool validState(const QJsonObject& state, QString* error)
{
    if (state.size() > kMaximumStateFields) {
        if (error) {
            *error = text("工作区页面状态字段过多。");
        }
        return false;
    }
    for (auto it = state.constBegin(); it != state.constEnd(); ++it) {
        if (it.key().isEmpty() || it.key().size() > 64 || !validStateValue(it.value())) {
            if (error) {
                *error = text("工作区页面状态字段无效：") + it.key();
            }
            return false;
        }
    }
    return true;
}

bool validSessionId(const QString& sessionId)
{
    if (sessionId.isEmpty() || sessionId.size() > 64
        || sessionId == QLatin1String("workbench")) {
        return false;
    }
    for (const QChar character : sessionId) {
        if (!character.isLetterOrNumber()
            && character != QLatin1Char('-')
            && character != QLatin1Char('_')) {
            return false;
        }
    }
    return true;
}

} // namespace

namespace bincompare {

CompareWorkspace::CompareWorkspace()
    : windowX(0),
      windowY(0),
      windowWidth(1360),
      windowHeight(860),
      maximized(false),
      activeSessionId(QStringLiteral("workbench"))
{
}

bool isSupportedWorkspaceWorkflow(const QString& workflowId)
{
    static const QSet<QString> workflowIds = {
        QStringLiteral("binary"),
        QStringLiteral("folder"),
        QStringLiteral("text"),
        QStringLiteral("merge"),
        QStringLiteral("foldermerge"),
        QStringLiteral("image"),
        QStringLiteral("archive"),
        QStringLiteral("table"),
        QStringLiteral("executable"),
        QStringLiteral("media"),
        QStringLiteral("registry")
    };
    return workflowIds.contains(workflowId);
}

bool validateWorkspaceEntry(const WorkspaceEntry& entry, QString* error)
{
    if (!validSessionId(entry.sessionId)) {
        if (error) {
            *error = text("工作区会话标识无效：") + entry.sessionId;
        }
        return false;
    }
    if (!isSupportedWorkspaceWorkflow(entry.workflowId)) {
        if (error) {
            *error = text("工作区包含不支持的工作流：") + entry.workflowId;
        }
        return false;
    }
    if (entry.title.trimmed().isEmpty() || entry.title.size() > 128) {
        if (error) {
            *error = text("工作区页面标题无效：") + entry.workflowId;
        }
        return false;
    }
    return validState(entry.state, error);
}

bool validateCompareWorkspace(const CompareWorkspace& workspace, QString* error)
{
    if (workspace.windowX < -100000 || workspace.windowX > 100000
        || workspace.windowY < -100000 || workspace.windowY > 100000
        || workspace.windowWidth < 760 || workspace.windowWidth > 16384
        || workspace.windowHeight < 520 || workspace.windowHeight > 16384) {
        if (error) {
            *error = text("工作区窗口位置或尺寸超出有效范围。");
        }
        return false;
    }
    if (workspace.entries.size() > kMaximumWorkspaceSessions) {
        if (error) {
            *error = text("工作区会话数量超过 64 个安全上限。");
        }
        return false;
    }

    QSet<QString> sessionIds;
    for (const WorkspaceEntry& entry : workspace.entries) {
        if (!validateWorkspaceEntry(entry, error)) {
            return false;
        }
        if (sessionIds.contains(entry.sessionId)) {
            if (error) {
                *error = text("工作区包含重复会话标识：") + entry.sessionId;
            }
            return false;
        }
        sessionIds.insert(entry.sessionId);
    }

    if (workspace.activeSessionId != QLatin1String("workbench")
        && !sessionIds.contains(workspace.activeSessionId)) {
        if (error) {
            *error = text("工作区活动会话不存在：") + workspace.activeSessionId;
        }
        return false;
    }
    return true;
}

bool saveCompareWorkspace(const QString& path,
                          const CompareWorkspace& workspace,
                          QString* error)
{
    if (!validateCompareWorkspace(workspace, error)) {
        return false;
    }

    QJsonObject window;
    window.insert(QStringLiteral("x"), workspace.windowX);
    window.insert(QStringLiteral("y"), workspace.windowY);
    window.insert(QStringLiteral("width"), workspace.windowWidth);
    window.insert(QStringLiteral("height"), workspace.windowHeight);
    window.insert(QStringLiteral("maximized"), workspace.maximized);

    QJsonArray entries;
    for (const WorkspaceEntry& entry : workspace.entries) {
        QJsonObject jsonEntry;
        jsonEntry.insert(QStringLiteral("sessionId"), entry.sessionId);
        jsonEntry.insert(QStringLiteral("workflowId"), entry.workflowId);
        jsonEntry.insert(QStringLiteral("title"), entry.title);
        jsonEntry.insert(QStringLiteral("state"), entry.state);
        jsonEntry.insert(QStringLiteral("locked"), entry.locked);
        entries.append(jsonEntry);
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kWorkspaceFormat));
    root.insert(QStringLiteral("version"), kWorkspaceVersion);
    root.insert(QStringLiteral("window"), window);
    root.insert(QStringLiteral("activeSessionId"), workspace.activeSessionId);
    root.insert(QStringLiteral("workflows"), entries);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = text("无法写入工作区文件：") + file.errorString();
        }
        return false;
    }
    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) {
        if (error) {
            *error = text("无法原子保存工作区文件：") + file.errorString();
        }
        return false;
    }
    return true;
}

bool loadCompareWorkspace(const QString& path,
                          CompareWorkspace* workspace,
                          QString* error)
{
    if (!workspace) {
        if (error) {
            *error = text("工作区输出参数无效。");
        }
        return false;
    }

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0
        || info.size() > kMaximumWorkspaceBytes) {
        if (error) {
            *error = text("工作区文件不存在或超过 2 MiB 安全上限。");
        }
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = text("无法读取工作区文件：") + file.errorString();
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = text("工作区文件不是有效 JSON：") + parseError.errorString();
        }
        return false;
    }

    const QJsonObject root = document.object();
    const int version = root.value(QStringLiteral("version")).toInt(-1);
    if (root.value(QStringLiteral("format")).toString()
            != QString::fromLatin1(kWorkspaceFormat)
        || (version != kWorkspaceVersion
            && version != kSessionWorkspaceVersion
            && version != kLegacyWorkspaceVersion)) {
        if (error) {
            *error = text("不支持的工作区格式或版本。");
        }
        return false;
    }
    const QString activeKey = version == kLegacyWorkspaceVersion
        ? QStringLiteral("activeWorkflowId")
        : QStringLiteral("activeSessionId");
    if (!root.value(QStringLiteral("window")).isObject()
        || !root.value(activeKey).isString()
        || !root.value(QStringLiteral("workflows")).isArray()) {
        if (error) {
            *error = text("工作区根字段缺失或类型无效。");
        }
        return false;
    }

    CompareWorkspace loaded;
    const QJsonObject window = root.value(QStringLiteral("window")).toObject();
    if (!readInteger(window, QStringLiteral("x"), -100000, 100000,
                     &loaded.windowX, error)
        || !readInteger(window, QStringLiteral("y"), -100000, 100000,
                        &loaded.windowY, error)
        || !readInteger(window, QStringLiteral("width"), 760, 16384,
                        &loaded.windowWidth, error)
        || !readInteger(window, QStringLiteral("height"), 520, 16384,
                        &loaded.windowHeight, error)
        || !window.value(QStringLiteral("maximized")).isBool()) {
        if (error) *error = text("工作区窗口字段无效或超出有效范围。");
        return false;
    }
    loaded.maximized = window.value(QStringLiteral("maximized")).toBool();
    const QString serializedActiveId = root.value(activeKey).toString();

    const QJsonArray entries = root.value(QStringLiteral("workflows")).toArray();
    for (const QJsonValue& value : entries) {
        if (!value.isObject()) {
            if (error) {
                *error = text("工作区页面条目不是对象。");
            }
            return false;
        }
        const QJsonObject jsonEntry = value.toObject();
        if ((version >= kSessionWorkspaceVersion
             && !jsonEntry.value(QStringLiteral("sessionId")).isString())
            || !jsonEntry.value(QStringLiteral("workflowId")).isString()
            || !jsonEntry.value(QStringLiteral("title")).isString()
            || !jsonEntry.value(QStringLiteral("state")).isObject()
            || (version == kWorkspaceVersion
                && !jsonEntry.value(QStringLiteral("locked")).isBool())) {
            if (error) {
                *error = text("工作区页面条目字段缺失或类型无效。");
            }
            return false;
        }
        WorkspaceEntry entry;
        entry.sessionId = version == kLegacyWorkspaceVersion
            ? QStringLiteral("v1-")
                + jsonEntry.value(QStringLiteral("workflowId")).toString()
            : jsonEntry.value(QStringLiteral("sessionId")).toString();
        entry.workflowId = jsonEntry.value(QStringLiteral("workflowId")).toString();
        entry.title = jsonEntry.value(QStringLiteral("title")).toString();
        entry.state = jsonEntry.value(QStringLiteral("state")).toObject();
        entry.locked = version == kWorkspaceVersion
            ? jsonEntry.value(QStringLiteral("locked")).toBool()
            : false;
        loaded.entries.append(entry);
    }

    loaded.activeSessionId = QStringLiteral("workbench");
    if (serializedActiveId != QLatin1String("workbench")) {
        if (version == kLegacyWorkspaceVersion) {
            loaded.activeSessionId.clear();
            for (const WorkspaceEntry& entry : loaded.entries) {
                if (entry.workflowId == serializedActiveId) {
                    loaded.activeSessionId = entry.sessionId;
                    break;
                }
            }
            if (loaded.activeSessionId.isEmpty()) {
                if (error) {
                    *error = text("旧版工作区活动工作流不存在：")
                        + serializedActiveId;
                }
                return false;
            }
        } else {
            loaded.activeSessionId = serializedActiveId;
        }
    }

    if (!validateCompareWorkspace(loaded, error)) {
        return false;
    }
    *workspace = loaded;
    return true;
}

} // namespace bincompare
