#include "workflowfactory.h"
#include "binarycomparepage.h"

#include <QJsonArray>

namespace workflowfactory {

namespace {

bool validateBinaryState(const QJsonObject& state, QString* error)
{
    static const QVector<StateFieldSpec> kFields = {
        {"binaryLeftPath", StateFieldType::String},
        {"binaryRightPath", StateFieldType::String},
        {"binaryStartOffsetA", StateFieldType::String},
        {"binaryStartOffsetB", StateFieldType::String},
        {"binaryCompareLength", StateFieldType::String},
        {"binaryLineBytes", StateFieldType::String},
        {"binaryBlockSizeMb", StateFieldType::String},
        {"maxDifferences", StateFieldType::String},
        {"showAllDifferences", StateFieldType::Bool},
        {"stopAtMaxDifferences", StateFieldType::Bool}
    };
    QSet<QString> expectedKeys;
    if (!validateFields(state, kFields, &expectedKeys, error)) {
        return false;
    }
    expectedKeys.insert(QStringLiteral("binaryBookmarks"));

    quint64 value = 0;
    if (!readUnsigned64Field(state, QStringLiteral("binaryStartOffsetA"), &value)
        || !readUnsigned64Field(state, QStringLiteral("binaryStartOffsetB"), &value)
        || !readUnsigned64Field(state, QStringLiteral("binaryCompareLength"), &value)) {
        if (error) *error = QString::fromUtf8("工作区二进制范围参数无效。");
        return false;
    }
    quint64 lineBytes = 0;
    quint64 blockSizeMb = 0;
    quint64 maxDifferences = 0;
    if (!readUnsigned64Field(state, QStringLiteral("binaryLineBytes"), &lineBytes)
        || lineBytes < 1 || lineBytes > 256
        || !readUnsigned64Field(state, QStringLiteral("binaryBlockSizeMb"), &blockSizeMb)
        || blockSizeMb < 1 || blockSizeMb > 1024
        || !readUnsigned64Field(state, QStringLiteral("maxDifferences"), &maxDifferences)
        || maxDifferences == 0) {
        if (error) *error = QString::fromUtf8("工作区二进制显示参数超出有效范围。");
        return false;
    }
    const QJsonValue bookmarkValue = state.value(QStringLiteral("binaryBookmarks"));
    if (!bookmarkValue.isArray()) {
        if (error) *error = QString::fromUtf8("工作区二进制书签列表无效。");
        return false;
    }
    for (const QJsonValue& bookmark : bookmarkValue.toArray()) {
        bool ok = false;
        const QString raw = bookmark.isString() ? bookmark.toString() : QString();
        raw.toULongLong(&ok, 10);
        if (!ok || raw.startsWith(QLatin1Char('-'))) {
            if (error) *error = QString::fromUtf8("工作区二进制书签值无效。");
            return false;
        }
    }
    return validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kBinary), error);
}

} // namespace

QVector<WorkflowDescriptor> binaryWorkflowDescriptors()
{
    WorkflowDescriptor binary;
    binary.id = workflowid::id(workflowid::kBinary);
    binary.title = QString::fromUtf8("二进制比较");
    binary.primaryFocusObjectName = QStringLiteral("binaryLeftPath");
    binary.leftPathKey = QStringLiteral("binaryLeftPath");
    binary.rightPathKey = QStringLiteral("binaryRightPath");
    binary.createPage = [](const QString&, const QString&,
                           QWidget* parent, const workflowux::AppMenus& menus,
                           const HostBridge& bridge) -> QWidget* {
        auto* page = new BinaryComparePage(parent, menus);
        if (bridge.receiver && bridge.onAutoSessionRequested) {
            QObject::connect(page, &BinaryComparePage::autoSessionRequested,
                             bridge.receiver, [cb = bridge.onAutoSessionRequested]() { cb(); });
        }
        return page;
    };
    binary.validateState = &validateBinaryState;
    return {binary};
}

} // namespace workflowfactory
