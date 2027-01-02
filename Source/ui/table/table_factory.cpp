#include "workflowfactory.h"
#include "tablecomparepage.h"
#include "i18n.h"

namespace workflowfactory {

namespace {

bool validateTableState(const QJsonObject& state, QString* error)
{
    static const QVector<StateFieldSpec> kFields = {
        {"tableLeftPath", StateFieldType::String},
        {"tableRightPath", StateFieldType::String},
        {"tableDelimiter", StateFieldType::Int, 0, 4},
        {"tableHasHeader", StateFieldType::Bool},
        {"tableAlignColumns", StateFieldType::Bool},
        {"tableKeyColumn", StateFieldType::Int, -1, 4096},
        {"tableAdditionalKeyColumns", StateFieldType::String},
        {"tableIgnoreWhitespace", StateFieldType::Bool},
        {"tableIgnoreCase", StateFieldType::Bool},
        {"tableIgnoredColumns", StateFieldType::String},
        {"tableNumericTolerance", StateFieldType::Double, 0, 1.0e12},
        {"tableDateTimeTolerance", StateFieldType::Int, 0, 315360000},
        {"tableExternalSort", StateFieldType::Bool},
        {"tableSortMemoryMb", StateFieldType::Int, 1, 512},
        {"tableSortTemporaryDirectory", StateFieldType::String},
        {"tableLookahead", StateFieldType::Int, 1, 1024},
        {"tableRecordSizeMb", StateFieldType::Int, 1, 64},
        {"tableMaxDifferences", StateFieldType::Int, 1, 1000000},
        {"tableStopAtMaxDifferences", StateFieldType::Bool}
    };
    QSet<QString> expectedKeys;
    if (!validateFields(state, kFields, &expectedKeys, error)) {
        return false;
    }
    if (!checkOptionalString(state, "tableLeftSheet", 512,
                             i18n::trNoop("工作区表格工作表参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "tableRightSheet", 512,
                                i18n::trNoop("工作区表格工作表参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "tableColumnMapping", 4096,
                                i18n::trNoop("工作区表格列映射或列规则参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "tableColumnRules", 4096,
                                i18n::trNoop("工作区表格列映射或列规则参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "tableFixedWidths", 1024,
                                i18n::trNoop("工作区表格固定宽度列参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "tableUnimportantColumns", 4096,
                                i18n::trNoop("工作区表格不重要列参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "tableIgnoreMinorDifferences",
                              i18n::trNoop("工作区表格隐藏次要差异参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "tableAlignUnsortedRows",
                              i18n::trNoop("工作区表格无键乱序对齐参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "tableMergeMode", 0, 1,
                             i18n::trNoop("工作区表格合并或公式模式参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "tableFormulaMode", 0, 1,
                             i18n::trNoop("工作区表格合并或公式模式参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "tableHiddenColumns", 4096,
                                i18n::trNoop("工作区表格隐藏列参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "tableColumnOrder", 4096,
                                i18n::trNoop("工作区表格列顺序参数无效。"), &expectedKeys, error)) {
        return false;
    }
    if (const QJsonValue rt = state.value(QStringLiteral("tableNumericRelativeTolerance")); !rt.isUndefined()) {
        const double val = rt.toDouble(-1.0);
        if (!rt.isDouble() || val < 0.0 || val > 1.0e6) {
            if (error) *error = i18n::tr("工作区表格相对浮点容差参数无效。");
            return false;
        }
        expectedKeys.insert(QStringLiteral("tableNumericRelativeTolerance"));
    }
    if (const QJsonValue vm = state.value(QStringLiteral("tableViewMode")); !vm.isUndefined()) {
        const QString s = vm.toString();
        if (!vm.isString() || (s != QLatin1String("grid") && s != QLatin1String("summary"))) {
            if (error) *error = i18n::tr("工作区表格视图模式参数无效。");
            return false;
        }
        expectedKeys.insert(QStringLiteral("tableViewMode"));
    }
    return validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kTable), error);
}

} // namespace

QVector<WorkflowDescriptor> tableWorkflowDescriptors()
{
    WorkflowDescriptor table;
    table.id = workflowid::id(workflowid::kTable);
    table.title = i18n::tr("表格比较");
    table.primaryFocusObjectName = QStringLiteral("tableLeftPath");
    table.leftPathKey = QStringLiteral("tableLeftPath");
    table.rightPathKey = QStringLiteral("tableRightPath");
    table.createPage = [](const QString& initLeft, const QString& initRight,
                          QWidget* parent, const workflowux::AppMenus& menus,
                          const HostBridge&) -> QWidget* {
        return new TableComparePage(initLeft, initRight, parent, menus);
    };
    table.validateState = &validateTableState;
    return {table};
}

} // namespace workflowfactory
