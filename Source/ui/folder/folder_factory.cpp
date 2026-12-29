#include "workflowfactory.h"
#include "foldercomparepage.h"
#include "foldermergepage.h"
#include "i18n.h"

#include <cmath>

namespace workflowfactory {

namespace {

bool checkOptionalNonNegInt64(const QJsonObject& state,
                              const char* key,
                              double maxValue,
                              const char* errorUtf8,
                              QSet<QString>* expectedKeys,
                              QString* error)
{
    const QString k = QString::fromLatin1(key);
    const QJsonValue val = state.value(k);
    if (val.isUndefined()) return true;
    const double d = val.toDouble(-1.0);
    if (!val.isDouble() || !std::isfinite(d) || std::floor(d) != d
        || d < 0.0 || d > maxValue) {
        if (error) *error = i18n::tr(errorUtf8);
        return false;
    }
    if (expectedKeys) expectedKeys->insert(k);
    return true;
}

bool validateFolderState(const QString& workflowId, const QJsonObject& state, QString* error)
{
    static const QVector<StateFieldSpec> kFields = {
        {"folderLeftPath", StateFieldType::String},
        {"folderRightPath", StateFieldType::String},
        {"folderIncludePatterns", StateFieldType::String},
        {"folderExcludePatterns", StateFieldType::String},
        {"folderExactContent", StateFieldType::Bool},
        {"folderCompareModifiedTime", StateFieldType::Bool},
        {"folderModifiedTimeTolerance", StateFieldType::Int, 0, 315360000}
    };
    QSet<QString> expectedKeys;
    if (!validateFields(state, kFields, &expectedKeys, error)) {
        return false;
    }
    for (const char* optKey : {"folderIncludeHidden", "folderCompareEmptyDirs",
                               "folderIgnoreDstHour", "folderCompareRules",
                               "folderRulesIgnoreWs", "folderRulesIgnoreCase",
                               "folderRulesIgnoreEol", "folderRulesIgnoreComments",
                               "folderExpandArchives", "folderSyncBackup",
                               "folderCompareAttributes", "folderCompareSymlinks",
                               "folderCompareFileVersions", "folderIgnoreStructure"}) {
        if (!checkOptionalBool(state, optKey, i18n::trNoop("工作区文件夹隐藏/空目录选项参数无效。"),
                               &expectedKeys, error)) {
            return false;
        }
    }
    if (!checkOptionalString(state, "folderQuickFilter", 1024,
                             i18n::trNoop("工作区文件夹快速过滤参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "folderRulesStructured",
                              i18n::trNoop("工作区文件夹结构化规则参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "folderRulesIgnoreRegex", 4096,
                                i18n::trNoop("工作区文件夹不重要文本正则参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "folderSyncOperation", 0, 16,
                             i18n::trNoop("工作区文件夹同步模式参数无效。"), &expectedKeys, error)
        || !checkOptionalNonNegInt64(state, "folderMinFileSizeBytes", 9007199254740991.0,
                                     i18n::trNoop("工作区文件夹最小文件大小过滤参数无效。"), &expectedKeys, error)
        || !checkOptionalNonNegInt64(state, "folderMaxFileSizeBytes", 9007199254740991.0,
                                     i18n::trNoop("工作区文件夹最大文件大小过滤参数无效。"), &expectedKeys, error)
        || !checkOptionalNonNegInt64(state, "folderMinModifiedMs", 253402300799999.0,
                                     i18n::trNoop("工作区文件夹起始修改时间过滤参数无效。"), &expectedKeys, error)
        || !checkOptionalNonNegInt64(state, "folderMaxModifiedMs", 253402300799999.0,
                                     i18n::trNoop("工作区文件夹截止修改时间过滤参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "folderAttrIncludeMask", 0, 65535,
                             i18n::trNoop("工作区文件夹包含属性过滤参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "folderAttrExcludeMask", 0, 65535,
                             i18n::trNoop("工作区文件夹排除属性过滤参数无效。"), &expectedKeys, error)) {
        return false;
    }
    if (const QJsonValue ao = state.value(QStringLiteral("folderAlignmentOverrides")); !ao.isUndefined()) {
        if (!ao.isArray() || ao.toArray().size() > 256) {
            if (error) *error = i18n::tr("工作区文件夹对齐覆盖规则参数无效。");
            return false;
        }
        expectedKeys.insert(QStringLiteral("folderAlignmentOverrides"));
    }
    return validateExactKeys(state, expectedKeys, workflowId, error);
}

bool validateFolderMergeState(const QJsonObject& state, QString* error)
{
    static const QVector<StateFieldSpec> kFields = {
        {"folderMergeLeftPath", StateFieldType::String},
        {"folderMergeBasePath", StateFieldType::String},
        {"folderMergeRightPath", StateFieldType::String},
        {"folderMergeOutputPath", StateFieldType::String}
    };
    QSet<QString> expectedKeys;
    if (!validateFields(state, kFields, &expectedKeys, error)) {
        return false;
    }
    if (!checkOptionalString(state, "folderMergeIncludePatterns", 4096,
                             i18n::trNoop("工作区三方合并包含规则参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "folderMergeExcludePatterns", 4096,
                                i18n::trNoop("工作区三方合并排除规则参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "folderMergeIncludeHidden",
                              i18n::trNoop("工作区三方合并隐藏文件参数无效。"), &expectedKeys, error)) {
        return false;
    }
    return validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kFolderMerge), error);
}

QWidget* makeFolderComparePage(bool syncFocused,
                               QWidget* parent,
                               const workflowux::AppMenus& menus,
                               const HostBridge& bridge)
{
    auto* page = new FolderComparePage(parent, menus);
    if (syncFocused) {
        page->setSyncFocusedMode(true);
    }
    if (bridge.receiver) {
        if (bridge.onOpenFilesRequested) {
            QObject::connect(
                page, &FolderComparePage::openFilesRequested, bridge.receiver,
                [page, cb = bridge.onOpenFilesRequested](const QString& l, const QString& r) {
                    cb(page, l, r);
                });
        }
        if (bridge.onOpenAsTextRequested) {
            QObject::connect(
                page, &FolderComparePage::openAsTextRequested, bridge.receiver,
                [page, cb = bridge.onOpenAsTextRequested](const QString& l, const QString& r) {
                    cb(page, l, r);
                });
        }
        if (bridge.onOpenAsTextAtLineRequested) {
            QObject::connect(
                page, &FolderComparePage::openAsTextAtLineRequested, bridge.receiver,
                [page, cb = bridge.onOpenAsTextAtLineRequested](
                    const QString& l, const QString& r, bool rightSide, quint64 line1Based) {
                    cb(page, l, r, rightSide, line1Based);
                });
        }
        if (bridge.onFolderResultsReset) {
            QObject::connect(
                page, &FolderComparePage::resultsReset, bridge.receiver,
                [page, cb = bridge.onFolderResultsReset]() { cb(page); });
        }
    }
    return page;
}

} // namespace

QVector<WorkflowDescriptor> folderWorkflowDescriptors()
{
    WorkflowDescriptor folder;
    folder.id = workflowid::id(workflowid::kFolder);
    folder.title = i18n::tr("文件夹比较");
    folder.primaryFocusObjectName = QStringLiteral("folderLeftPath");
    folder.leftPathKey = QStringLiteral("folderLeftPath");
    folder.rightPathKey = QStringLiteral("folderRightPath");
    folder.createPage = [](const QString&, const QString&,
                           QWidget* parent, const workflowux::AppMenus& menus,
                           const HostBridge& bridge) -> QWidget* {
        return makeFolderComparePage(false, parent, menus, bridge);
    };
    folder.validateState = [](const QJsonObject& state, QString* error) {
        return validateFolderState(workflowid::id(workflowid::kFolder), state, error);
    };

    WorkflowDescriptor sync = folder;
    sync.id = workflowid::id(workflowid::kFolderSync);
    sync.title = i18n::tr("文件夹同步");
    sync.createPage = [](const QString&, const QString&,
                         QWidget* parent, const workflowux::AppMenus& menus,
                         const HostBridge& bridge) -> QWidget* {
        return makeFolderComparePage(true, parent, menus, bridge);
    };
    sync.validateState = [](const QJsonObject& state, QString* error) {
        return validateFolderState(workflowid::id(workflowid::kFolderSync), state, error);
    };

    WorkflowDescriptor merge;
    merge.id = workflowid::id(workflowid::kFolderMerge);
    merge.title = i18n::tr("三方文件夹合并");
    merge.primaryFocusObjectName = QStringLiteral("folderMergeLeftPath");
    merge.leftPathKey = QStringLiteral("folderMergeLeftPath");
    merge.rightPathKey = QStringLiteral("folderMergeRightPath");
    merge.createPage = [](const QString& initLeft, const QString& initRight,
                          QWidget* parent, const workflowux::AppMenus& menus,
                          const HostBridge& bridge) -> QWidget* {
        auto* page = new FolderMergePage(QString(), initLeft, initRight, parent, menus);
        if (bridge.receiver && bridge.onOpenThreeWayMergeRequested) {
            QObject::connect(
                page, &FolderMergePage::openTextMergeRequested, bridge.receiver,
                [page, cb = bridge.onOpenThreeWayMergeRequested](
                    const QString& basePath, const QString& leftPath,
                    const QString& rightPath, const QString& outputPath,
                    const QString& relPath) {
                    cb(page, basePath, leftPath, rightPath, outputPath, relPath);
                });
        }
        if (bridge.receiver && bridge.onOpenFilesRequested) {
            QObject::connect(
                page, &FolderMergePage::openFilesRequested, bridge.receiver,
                [page, cb = bridge.onOpenFilesRequested](
                    const QString& leftPath, const QString& rightPath) {
                    cb(page, leftPath, rightPath);
                });
        }
        return page;
    };
    merge.validateState = &validateFolderMergeState;

    return {folder, sync, merge};
}

} // namespace workflowfactory
