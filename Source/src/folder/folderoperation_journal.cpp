#include "folderoperation.h"
#include "atomicdocumentwriter.h"
#include "i18n.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

constexpr qint64 kMaximumJournalBytes = 32ll * 1024ll * 1024ll;
constexpr int kMaximumJournalOperations = 100000;


QString typeKey(folderoperation::OperationType type)
{
    switch (type) {
    case folderoperation::CopyFile: return QStringLiteral("copy");
    case folderoperation::MoveFile: return QStringLiteral("move");
    case folderoperation::DeleteFile: return QStringLiteral("delete");
    case folderoperation::RenameFile: return QStringLiteral("rename");
    case folderoperation::CreateDirectory: return QStringLiteral("mkdir");
    case folderoperation::DeleteDirectory: return QStringLiteral("rmdir");
    }
    return QString();
}

bool parseType(const QString& value, folderoperation::OperationType* type)
{
    if (value == QStringLiteral("copy")) *type = folderoperation::CopyFile;
    else if (value == QStringLiteral("move")) *type = folderoperation::MoveFile;
    else if (value == QStringLiteral("delete")) *type = folderoperation::DeleteFile;
    else if (value == QStringLiteral("rename")) *type = folderoperation::RenameFile;
    else if (value == QStringLiteral("mkdir")) *type = folderoperation::CreateDirectory;
    else if (value == QStringLiteral("rmdir")) *type = folderoperation::DeleteDirectory;
    else return false;
    return true;
}

QString stateKey(folderoperation::OperationState state)
{
    switch (state) {
    case folderoperation::Pending: return QStringLiteral("pending");
    case folderoperation::Completed: return QStringLiteral("completed");
    case folderoperation::Failed: return QStringLiteral("failed");
    case folderoperation::Skipped: return QStringLiteral("skipped");
    }
    return QString();
}

bool parseState(const QString& value, folderoperation::OperationState* state)
{
    if (value == QStringLiteral("pending")) *state = folderoperation::Pending;
    else if (value == QStringLiteral("completed")) *state = folderoperation::Completed;
    else if (value == QStringLiteral("failed")) *state = folderoperation::Failed;
    else if (value == QStringLiteral("skipped")) *state = folderoperation::Skipped;
    else return false;
    return true;
}

} // namespace

namespace folderoperation {

bool savePlan(const QString& path, const Plan& plan, QString* error)
{
    if (plan.operations.size() > kMaximumJournalOperations) {
        if (error) *error = i18n::tr("文件操作恢复记录条目超过 100000 项安全上限：") + path;
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error) *error = i18n::tr("无法创建恢复记录目录：") + QFileInfo(path).absolutePath();
        return false;
    }
    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), plan.formatVersion);
    root.insert(QStringLiteral("leftRoot"), plan.leftRoot);
    root.insert(QStringLiteral("rightRoot"), plan.rightRoot);
    if (plan.backupBeforeOverwrite) {
        root.insert(QStringLiteral("backupBeforeOverwrite"), true);
        if (!plan.backupRootDir.isEmpty()) {
            root.insert(QStringLiteral("backupRootDir"), plan.backupRootDir);
        }
        if (!plan.backupStamp.isEmpty()) {
            root.insert(QStringLiteral("backupStamp"), plan.backupStamp);
        }
    }
    root.insert(QStringLiteral("updatedAt"),
                QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    QJsonArray operations;
    for (const Operation& operation : plan.operations) {
        QJsonObject item;
        item.insert(QStringLiteral("type"), typeKey(operation.type));
        item.insert(QStringLiteral("state"), stateKey(operation.state));
        item.insert(QStringLiteral("sourcePath"), operation.sourcePath);
        item.insert(QStringLiteral("destinationPath"), operation.destinationPath);
        item.insert(QStringLiteral("relativePath"), operation.relativePath);
        item.insert(QStringLiteral("expectedSize"), QString::number(operation.expectedSize));
        item.insert(QStringLiteral("expectedModifiedMs"),
                    QString::number(operation.expectedModifiedMs));
        item.insert(QStringLiteral("targetSize"), QString::number(operation.targetSize));
        item.insert(QStringLiteral("targetModifiedMs"), QString::number(operation.targetModifiedMs));
        item.insert(QStringLiteral("targetId"), operation.targetId);
        if (!operation.stagedSourcePath.isEmpty()) {
            item.insert(QStringLiteral("stagedSourcePath"), operation.stagedSourcePath);
        }
        item.insert(QStringLiteral("error"), operation.error);
        operations.append(item);
    }
    root.insert(QStringLiteral("operations"), operations);

    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (data.size() > kMaximumJournalBytes) {
        if (error) *error = i18n::tr("文件操作恢复记录超过 32 MiB 安全上限：") + path;
        return false;
    }
    QString writeErr;
    if (!atomicwriter::writeBytes(path, data, &writeErr)) {
        if (error) *error = i18n::tr("无法保存文件操作恢复记录：") + path;
        return false;
    }
    return true;
}

bool loadPlan(const QString& path, Plan* plan, QString* error)
{
    if (!plan) {
        if (error) *error = i18n::tr("文件操作恢复目标为空。");
        return false;
    }
    const QFileInfo fileInfo(path);
    if (!fileInfo.exists() || fileInfo.size() < 0
        || fileInfo.size() > kMaximumJournalBytes) {
        if (error) *error = i18n::tr("文件操作恢复记录不存在或超过 32 MiB 安全上限：") + path;
        return false;
    }
    QByteArray raw;
    QString readErr;
    if (!atomicwriter::readBoundedFile(path, kMaximumJournalBytes, &raw, &readErr)) {
        if (error) *error = readErr.isEmpty() ? (i18n::tr("无法读取文件操作恢复记录：") + path) : readErr;
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) *error = i18n::tr("文件操作恢复记录格式无效：") + parseError.errorString();
        return false;
    }
    const QJsonObject root = document.object();
    const int version = root.value(QStringLiteral("formatVersion")).toInt();
    if (version != 2
        || !root.value(QStringLiteral("operations")).isArray()) {
        if (error) *error = i18n::tr("不支持此文件操作恢复记录版本。");
        return false;
    }
    Plan loaded;
    loaded.formatVersion = version;
    loaded.leftRoot = root.value(QStringLiteral("leftRoot")).toString();
    loaded.rightRoot = root.value(QStringLiteral("rightRoot")).toString();
    loaded.backupBeforeOverwrite = root.value(QStringLiteral("backupBeforeOverwrite")).toBool(false);
    loaded.backupRootDir = root.value(QStringLiteral("backupRootDir")).toString();
    loaded.backupStamp = root.value(QStringLiteral("backupStamp")).toString();
    const QJsonArray operations = root.value(QStringLiteral("operations")).toArray();
    if (operations.size() > kMaximumJournalOperations) {
        if (error) *error = i18n::tr("文件操作恢复记录条目超过 100000 项安全上限：") + path;
        return false;
    }
    for (const QJsonValue& value : operations) {
        const QJsonObject item = value.toObject();
        Operation operation;
        if (!parseType(item.value(QStringLiteral("type")).toString(), &operation.type)
            || !parseState(item.value(QStringLiteral("state")).toString(),
                           &operation.state)) {
            if (error) *error = i18n::tr("文件操作恢复记录包含未知动作或状态。");
            return false;
        }
        operation.sourcePath = item.value(QStringLiteral("sourcePath")).toString();
        operation.destinationPath = item.value(QStringLiteral("destinationPath")).toString();
        operation.relativePath = item.value(QStringLiteral("relativePath")).toString();
        bool sizeOk = false;
        bool modifiedOk = false;
        operation.expectedSize = item.value(QStringLiteral("expectedSize"))
            .toString().toLongLong(&sizeOk);
        operation.expectedModifiedMs = item.value(QStringLiteral("expectedModifiedMs"))
            .toString().toLongLong(&modifiedOk);
        bool targetOk = false;
        bool timeOk = false;
        operation.targetSize = item.value(QStringLiteral("targetSize")).toString().toLongLong(&targetOk);
        operation.targetModifiedMs = item.value(QStringLiteral("targetModifiedMs")).toString().toLongLong(&timeOk);
        operation.targetId = item.value(QStringLiteral("targetId")).toString();
        operation.stagedSourcePath = item.value(QStringLiteral("stagedSourcePath")).toString();
        if (!targetOk || !timeOk || operation.targetSize < -2) {
            if (error) *error = i18n::tr("恢复记录中的目标状态无效，请重新预览。");
            return false;
        }
        operation.error = item.value(QStringLiteral("error")).toString();
        if (!sizeOk || !modifiedOk || operation.sourcePath.isEmpty()
            || operation.relativePath.isEmpty()) {
            if (error) *error = i18n::tr("文件操作恢复记录缺少必要字段。");
            return false;
        }
        loaded.operations.append(operation);
    }
    if (loaded.operations.isEmpty()) {
        if (error) *error = i18n::tr("文件操作恢复记录没有待处理项。");
        return false;
    }
    *plan = loaded;
    return true;
}

bool discardPlan(const QString& path, QString* error)
{
    if (!QFileInfo::exists(path) || QFile::remove(path)) {
        return true;
    }
    if (error) *error = i18n::tr("无法删除文件操作恢复记录：") + path;
    return false;
}

} // namespace folderoperation
