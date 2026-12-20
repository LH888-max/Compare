#include "workflowfactory.h"
#include "foldercomparedialog.h"
#include "foldermergedialog.h"

namespace workflowfactory {

namespace {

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
                               "folderExpandArchives", "folderSyncBackup"}) {
        if (!checkOptionalBool(state, optKey, "工作区文件夹隐藏/空目录选项参数无效。",
                               &expectedKeys, error)) {
            return false;
        }
    }
    if (!checkOptionalString(state, "folderQuickFilter", 1024,
                             "工作区文件夹快速过滤参数无效。", &expectedKeys, error)
        || !checkOptionalBool(state, "folderRulesStructured",
                              "工作区文件夹结构化规则参数无效。", &expectedKeys, error)
        || !checkOptionalString(state, "folderRulesIgnoreRegex", 4096,
                                "工作区文件夹不重要文本正则参数无效。", &expectedKeys, error)
        || !checkOptionalInt(state, "folderSyncOperation", 0, 16,
                             "工作区文件夹同步模式参数无效。", &expectedKeys, error)) {
        return false;
    }
    if (const QJsonValue ao = state.value(QStringLiteral("folderAlignmentOverrides")); !ao.isUndefined()) {
        if (!ao.isArray() || ao.toArray().size() > 256) {
            if (error) *error = QString::fromUtf8("工作区文件夹对齐覆盖规则参数无效。");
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
                             "工作区三方合并包含规则参数无效。", &expectedKeys, error)
        || !checkOptionalString(state, "folderMergeExcludePatterns", 4096,
                                "工作区三方合并排除规则参数无效。", &expectedKeys, error)
        || !checkOptionalBool(state, "folderMergeIncludeHidden",
                              "工作区三方合并隐藏文件参数无效。", &expectedKeys, error)) {
        return false;
    }
    return validateExactKeys(state, expectedKeys, QStringLiteral("foldermerge"), error);
}

QWidget* makeFolderComparePage(bool syncFocused,
                               QWidget* parent,
                               const workflowux::AppMenus& menus,
                               const HostBridge& bridge)
{
    auto* page = new FolderCompareDialog(parent, menus);
    if (syncFocused) {
        page->setSyncFocusedMode(true);
    }
    if (bridge.receiver) {
        if (bridge.onOpenFilesRequested) {
            QObject::connect(
                page, &FolderCompareDialog::openFilesRequested, bridge.receiver,
                [page, cb = bridge.onOpenFilesRequested](const QString& l, const QString& r) {
                    cb(page, l, r);
                });
        }
        if (bridge.onOpenAsTextRequested) {
            QObject::connect(
                page, &FolderCompareDialog::openAsTextRequested, bridge.receiver,
                [page, cb = bridge.onOpenAsTextRequested](const QString& l, const QString& r) {
                    cb(page, l, r);
                });
        }
        if (bridge.onFolderResultsReset) {
            QObject::connect(
                page, &FolderCompareDialog::resultsReset, bridge.receiver,
                [page, cb = bridge.onFolderResultsReset]() { cb(page); });
        }
    }
    return page;
}

} // namespace

QVector<WorkflowDescriptor> folderWorkflowDescriptors()
{
    WorkflowDescriptor folder;
    folder.id = QStringLiteral("folder");
    folder.title = QString::fromUtf8("文件夹比较");
    folder.primaryFocusObjectName = QStringLiteral("folderLeftPath");
    folder.leftPathKey = QStringLiteral("folderLeftPath");
    folder.rightPathKey = QStringLiteral("folderRightPath");
    folder.createPage = [](const QString&, const QString&,
                           QWidget* parent, const workflowux::AppMenus& menus,
                           const HostBridge& bridge) -> QWidget* {
        return makeFolderComparePage(false, parent, menus, bridge);
    };
    folder.validateState = [](const QJsonObject& state, QString* error) {
        return validateFolderState(QStringLiteral("folder"), state, error);
    };

    WorkflowDescriptor sync = folder;
    sync.id = QStringLiteral("foldersync");
    sync.title = QString::fromUtf8("文件夹同步");
    sync.createPage = [](const QString&, const QString&,
                         QWidget* parent, const workflowux::AppMenus& menus,
                         const HostBridge& bridge) -> QWidget* {
        return makeFolderComparePage(true, parent, menus, bridge);
    };
    sync.validateState = [](const QJsonObject& state, QString* error) {
        return validateFolderState(QStringLiteral("foldersync"), state, error);
    };

    WorkflowDescriptor merge;
    merge.id = QStringLiteral("foldermerge");
    merge.title = QString::fromUtf8("三方文件夹合并");
    merge.primaryFocusObjectName = QStringLiteral("folderMergeLeftPath");
    merge.leftPathKey = QStringLiteral("folderMergeLeftPath");
    merge.rightPathKey = QStringLiteral("folderMergeRightPath");
    merge.createPage = [](const QString& initLeft, const QString& initRight,
                          QWidget* parent, const workflowux::AppMenus& menus,
                          const HostBridge& bridge) -> QWidget* {
        auto* page = new FolderMergeDialog(QString(), initLeft, initRight, parent, menus);
        if (bridge.receiver && bridge.onOpenThreeWayMergeRequested) {
            QObject::connect(
                page, &FolderMergeDialog::openTextMergeRequested, bridge.receiver,
                [page, cb = bridge.onOpenThreeWayMergeRequested](
                    const QString& basePath, const QString& leftPath,
                    const QString& rightPath, const QString& outputPath,
                    const QString& relPath) {
                    cb(page, basePath, leftPath, rightPath, outputPath, relPath);
                });
        }
        if (bridge.receiver && bridge.onOpenFilesRequested) {
            QObject::connect(
                page, &FolderMergeDialog::openFilesRequested, bridge.receiver,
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
