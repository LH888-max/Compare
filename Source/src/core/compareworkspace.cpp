#include "compareworkspace.h"
#include "workflowid.h"
#include "atomicdocumentwriter.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include <cmath>

namespace {

const char kWorkspaceFormat[] = "BinaryFileComparerWorkspace";
const int kWorkspaceVersion = 3;
const qint64 kMaximumWorkspaceBytes = 2 * 1024 * 1024;
const int kMaximumWorkspaceSessions = 64;
const int kMaximumStateFields = 64;
const int kStateStringMax = 32768;
const int kStateItemsMax = 4096;
const double kMaxStateNumericAbs = 9007199254740991.0; // IEEE-754 max safe integer (supports epoch ms & >1 TiB sizes)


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
            *error = i18n::tr("工作区窗口字段无效：") + key;
        }
        return false;
    }
    const double number = jsonValue.toDouble();
    if (!std::isfinite(number) || std::floor(number) != number
        || number < minimum || number > maximum) {
        if (error) {
            *error = i18n::tr("工作区窗口字段超出有效范围：") + key;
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
        return value.toString().size() <= kStateStringMax;
    }
    if (value.isDouble()) {
        const double number = value.toDouble();
        return std::isfinite(number) && number >= -kMaxStateNumericAbs
            && number <= kMaxStateNumericAbs;
    }
    if (!value.isArray()) {
        return false;
    }

    const QJsonArray array = value.toArray();
    if (array.size() > kStateItemsMax) {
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
                        || fieldValue.toDouble() < -kMaxStateNumericAbs
                        || fieldValue.toDouble() > kMaxStateNumericAbs))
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
            *error = i18n::tr("工作区页面状态字段过多。");
        }
        return false;
    }
    for (auto it = state.constBegin(); it != state.constEnd(); ++it) {
        if (it.key().isEmpty() || it.key().size() > 64 || !validStateValue(it.value())) {
            if (error) {
                *error = i18n::tr("工作区页面状态字段无效：") + it.key();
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

bool supportsWorkspace(const QString& workflowId)
{
    static const QSet<QString> workflowIds = {
        workflowid::id(workflowid::kBinary),
        workflowid::id(workflowid::kFolder),
        workflowid::id(workflowid::kFolderSync),
        workflowid::id(workflowid::kText),
        workflowid::id(workflowid::kTextMerge),
        workflowid::id(workflowid::kFolderMerge),
        workflowid::id(workflowid::kImage),
        workflowid::id(workflowid::kArchive),
        workflowid::id(workflowid::kTable),
        workflowid::id(workflowid::kExecutable),
        workflowid::id(workflowid::kMedia),
        workflowid::id(workflowid::kRegistry)
    };
    return workflowIds.contains(workflowId);
}

bool validateWorkspaceEntry(const WorkspaceEntry& entry, QString* error)
{
    if (!validSessionId(entry.sessionId)) {
        if (error) {
            *error = i18n::tr("工作区会话标识无效：") + entry.sessionId;
        }
        return false;
    }
    if (!supportsWorkspace(entry.workflowId)) {
        if (error) {
            *error = i18n::tr("工作区包含不支持的工作流：") + entry.workflowId;
        }
        return false;
    }
    if (entry.title.trimmed().isEmpty() || entry.title.size() > 128) {
        if (error) {
            *error = i18n::tr("工作区页面标题无效：") + entry.workflowId;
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
            *error = i18n::tr("工作区窗口位置或尺寸超出有效范围。");
        }
        return false;
    }
    if (workspace.entries.size() > kMaximumWorkspaceSessions) {
        if (error) {
            *error = i18n::tr("工作区会话数量超过 64 个安全上限。");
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
                *error = i18n::tr("工作区包含重复会话标识：") + entry.sessionId;
            }
            return false;
        }
        sessionIds.insert(entry.sessionId);
    }

    if (workspace.activeSessionId != QLatin1String("workbench")
        && !sessionIds.contains(workspace.activeSessionId)) {
        if (error) {
            *error = i18n::tr("工作区活动会话不存在：") + workspace.activeSessionId;
        }
        return false;
    }
    return true;
}

bool serializeCompareWorkspace(const CompareWorkspace& workspace,
                               QByteArray* jsonOut,
                               QString* error)
{
    if (!jsonOut) {
        if (error) {
            *error = i18n::tr("工作区输出缓冲区无效。");
        }
        return false;
    }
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

    *jsonOut = QJsonDocument(root).toJson(QJsonDocument::Indented);
    return true;
}

bool deserializeCompareWorkspace(const QByteArray& raw,
                                 CompareWorkspace* workspace,
                                 QString* error)
{
    if (!workspace) {
        if (error) {
            *error = i18n::tr("工作区输出参数无效。");
        }
        return false;
    }
    if (raw.isEmpty() || raw.size() > kMaximumWorkspaceBytes) {
        if (error) {
            *error = i18n::tr("工作区内容为空或超过 2 MiB 安全上限。");
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = i18n::tr("工作区文件不是有效 JSON：") + parseError.errorString();
        }
        return false;
    }

    const QJsonObject root = document.object();
    const int version = root.value(QStringLiteral("version")).toInt(-1);
    if (root.value(QStringLiteral("format")).toString()
            != QString::fromLatin1(kWorkspaceFormat)
        || version != kWorkspaceVersion) {
        if (error) {
            *error = i18n::tr("不支持的工作区格式或版本。");
        }
        return false;
    }
    if (!root.value(QStringLiteral("window")).isObject()
        || !root.value(QStringLiteral("activeSessionId")).isString()
        || !root.value(QStringLiteral("workflows")).isArray()) {
        if (error) {
            *error = i18n::tr("工作区根字段缺失或类型无效。");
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
        if (error) *error = i18n::tr("工作区窗口字段无效或超出有效范围。");
        return false;
    }
    loaded.maximized = window.value(QStringLiteral("maximized")).toBool();
    loaded.activeSessionId = root.value(QStringLiteral("activeSessionId")).toString();

    const QJsonArray entries = root.value(QStringLiteral("workflows")).toArray();
    for (const QJsonValue& value : entries) {
        if (!value.isObject()) {
            if (error) {
                *error = i18n::tr("工作区页面条目不是对象。");
            }
            return false;
        }
        const QJsonObject jsonEntry = value.toObject();
        if (!jsonEntry.value(QStringLiteral("sessionId")).isString()
            || !jsonEntry.value(QStringLiteral("workflowId")).isString()
            || !jsonEntry.value(QStringLiteral("title")).isString()
            || !jsonEntry.value(QStringLiteral("state")).isObject()
            || !jsonEntry.value(QStringLiteral("locked")).isBool()) {
            if (error) {
                *error = i18n::tr("工作区页面条目字段缺失或类型无效。");
            }
            return false;
        }
        WorkspaceEntry entry;
        entry.sessionId = jsonEntry.value(QStringLiteral("sessionId")).toString();
        entry.workflowId = jsonEntry.value(QStringLiteral("workflowId")).toString();
        entry.title = jsonEntry.value(QStringLiteral("title")).toString();
        entry.state = jsonEntry.value(QStringLiteral("state")).toObject();
        entry.locked = jsonEntry.value(QStringLiteral("locked")).toBool();
        loaded.entries.append(entry);
    }

    if (!validateCompareWorkspace(loaded, error)) {
        return false;
    }
    *workspace = loaded;
    return true;
}

bool saveCompareWorkspace(const QString& path,
                          const CompareWorkspace& workspace,
                          QString* error)
{
    QByteArray data;
    if (!serializeCompareWorkspace(workspace, &data, error)) {
        return false;
    }
    return atomicwriter::writeBytes(path, data, error);
}

bool loadCompareWorkspace(const QString& path,
                          CompareWorkspace* workspace,
                          QString* error)
{
    if (!workspace) {
        if (error) {
            *error = i18n::tr("工作区输出参数无效。");
        }
        return false;
    }

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() < 0
        || info.size() > kMaximumWorkspaceBytes) {
        if (error) {
            *error = i18n::tr("工作区文件不存在或超过 2 MiB 安全上限。");
        }
        return false;
    }

    QByteArray raw;
    QString readErr;
    if (!atomicwriter::readBoundedFile(path, kMaximumWorkspaceBytes, &raw, &readErr)) {
        if (error) {
            *error = i18n::tr("无法读取工作区文件：") + readErr;
        }
        return false;
    }

    return deserializeCompareWorkspace(raw, workspace, error);
}

} // namespace bincompare
