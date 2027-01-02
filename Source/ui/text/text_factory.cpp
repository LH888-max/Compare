#include "workflowfactory.h"
#include "textcomparepage.h"
#include "textmergepage.h"
#include "i18n.h"

#include <QJsonArray>

namespace workflowfactory {

namespace {

bool parseTextInputOrigin(const QJsonValue& value)
{
    if (!value.isString()) {
        return false;
    }
    const QString raw = value.toString();
    return raw == QLatin1String("unknown")
        || raw == QLatin1String("direct-page")
        || raw == QLatin1String("file-drop");
}

bool validateTextManualAlignments(const QJsonObject& state,
                                  QSet<QString>* expectedKeys,
                                  QString* error)
{
    const QJsonValue alignVal = state.value(QStringLiteral("textManualAlignments"));
    if (alignVal.isUndefined()) {
        return true;
    }
    expectedKeys->insert(QStringLiteral("textManualAlignments"));
    if (!alignVal.isArray() || alignVal.toArray().size() > 512) {
        if (error) *error = i18n::tr("工作区文本手工对齐列表无效。");
        return false;
    }
    static const QSet<QString> kFields{
        QStringLiteral("kind"),
        QStringLiteral("firstLineA"),
        QStringLiteral("lastLineA"),
        QStringLiteral("firstLineB"),
        QStringLiteral("lastLineB")
    };
    for (const QJsonValue& item : alignVal.toArray()) {
        if (!item.isObject()) {
            if (error) *error = i18n::tr("工作区文本手工对齐项无效。");
            return false;
        }
        const QJsonObject obj = item.toObject();
        const QStringList keyList = obj.keys();
        const QSet<QString> keys(keyList.cbegin(), keyList.cend());
        if (keys != kFields) {
            if (error) *error = i18n::tr("工作区文本手工对齐字段无效。");
            return false;
        }
        const QString kind = obj.value(QStringLiteral("kind")).toString();
        if (kind != QLatin1String("align")
            && kind != QLatin1String("isolate-left")
            && kind != QLatin1String("isolate-right")) {
            if (error) *error = i18n::tr("工作区文本手工对齐类型无效。");
            return false;
        }
        for (const char* lineKey : {"firstLineA", "lastLineA", "firstLineB", "lastLineB"}) {
            const QJsonValue lv = obj.value(QString::fromLatin1(lineKey));
            bool ok = false;
            const QString raw = lv.isString() ? lv.toString() : QString();
            raw.toULongLong(&ok, 10);
            if (!ok || raw.startsWith(QLatin1Char('-'))) {
                if (error) *error = i18n::tr("工作区文本手工对齐行号无效。");
                return false;
            }
        }
    }
    return true;
}

bool validateTextState(const QJsonObject& state, QString* error)
{
    static const QVector<StateFieldSpec> kFields = {
        {"textLeftPath", StateFieldType::String},
        {"textRightPath", StateFieldType::String},
        {"textIgnoreWhitespace", StateFieldType::Bool},
        {"textIgnoreCase", StateFieldType::Bool},
        {"textMaxDifferences", StateFieldType::Int, 1, 1000000},
        {"textStopAtMaxDifferences", StateFieldType::Bool}
    };
    QSet<QString> expectedKeys;
    if (!validateFields(state, kFields, &expectedKeys, error)) {
        return false;
    }

    const auto validateInputOrigin = [&](const QString& key, const char* sideName) {
        const QJsonValue value = state.value(key);
        if (value.isUndefined()) {
            return true;
        }
        expectedKeys.insert(key);
        if (!parseTextInputOrigin(value)) {
            if (error) {
                *error = i18n::tr("工作区文本")
                    + i18n::tr(sideName)
                    + i18n::tr("输入来源无效。");
            }
            return false;
        }
        return true;
    };
    if (!validateInputOrigin(QStringLiteral("textLeftInputOrigin"), i18n::trNoop("左侧"))
        || !validateInputOrigin(QStringLiteral("textRightInputOrigin"), i18n::trNoop("右侧"))) {
        return false;
    }
    for (const char* optBoolKey : {"textIgnoreLeadWs", "textIgnoreInnerWs",
                                   "textIgnoreTrailWs", "textCompareEol",
                                   "textIgnoreComments", "textIgnoreStrings",
                                   "textIgnoreNumbers", "textIgnoreIdentifiers",
                                   "textIgnorePreprocessor", "textOrphansImportant",
                                   "textHideMinor"}) {
        const QString key = QString::fromLatin1(optBoolKey);
        const QJsonValue val = state.value(key);
        if (!val.isUndefined()) {
            if (!val.isBool()) {
                if (error) *error = i18n::tr("工作区文本规则开关参数无效：") + key;
                return false;
            }
            expectedKeys.insert(key);
        }
    }
    if (!checkOptionalString(state, "textIgnoreRegex", 4096,
                             i18n::trNoop("工作区文本不重要正则参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "textReplacementRules", 4096,
                                i18n::trNoop("工作区文本等价替换规则参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "textDetectMovedBlocks",
                              i18n::trNoop("工作区文本移动块检测参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "textSkewTolerance", 1, 100000,
                             i18n::trNoop("工作区文本对齐范围参数超出有效范围。"), &expectedKeys, error)
        || !checkOptionalBool(state, "textUseCloseness",
                              i18n::trNoop("工作区文本接近匹配参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "textNeverAlignDiffs",
                              i18n::trNoop("工作区文本绝不对齐差异行参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "textLeftEncoding", 32,
                                i18n::trNoop("工作区文本左侧编码参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "textRightEncoding", 32,
                                i18n::trNoop("工作区文本右侧编码参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "textShowFileInfo",
                              i18n::trNoop("工作区文本文件信息栏参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "textShowMinimap",
                              i18n::trNoop("工作区文本代码缩略图参数无效。"), &expectedKeys, error)) {
        return false;
    }
    if (const QJsonValue alignModeValue = state.value(QStringLiteral("textAlignMode"));
        !alignModeValue.isUndefined()) {
        bool alignOk = false;
        if (!alignModeValue.isString()
            || (textcompare::parseAlignMode(alignModeValue.toString(), &alignOk), !alignOk)) {
            if (error) *error = i18n::tr("工作区文本对齐算法无效。");
            return false;
        }
        expectedKeys.insert(QStringLiteral("textAlignMode"));
    }
    if (const QJsonValue structuredValue = state.value(QStringLiteral("textStructuredFormat"));
        !structuredValue.isUndefined()) {
        bool structuredOk = false;
        if (!structuredValue.isString()
            || (textcompare::parseStructuredFormat(structuredValue.toString(), &structuredOk),
                !structuredOk)) {
            if (error) *error = i18n::tr("工作区文本结构化预处理模式无效。");
            return false;
        }
        expectedKeys.insert(QStringLiteral("textStructuredFormat"));
    }
    const QJsonValue bookmarkValue = state.value(QStringLiteral("textBookmarks"));
    if (!bookmarkValue.isUndefined()) {
        expectedKeys.insert(QStringLiteral("textBookmarks"));
        if (!bookmarkValue.isArray() || bookmarkValue.toArray().size() > 10) {
            if (error) *error = i18n::tr("工作区文本书签列表无效。");
            return false;
        }
        QSet<int> numbers;
        QSet<quint64> lines;
        for (const QJsonValue& bookmark : bookmarkValue.toArray()) {
            if (!bookmark.isObject()) {
                if (error) *error = i18n::tr("工作区文本书签项无效。");
                return false;
            }
            const QJsonObject obj = bookmark.toObject();
            const QStringList keyList = obj.keys();
            const QSet<QString> keys(keyList.cbegin(), keyList.cend());
            if (keys != QSet<QString>{QStringLiteral("number"), QStringLiteral("line")}) {
                if (error) *error = i18n::tr("工作区文本书签字段无效。");
                return false;
            }
            const QJsonValue numberValue = obj.value(QStringLiteral("number"));
            const int number = numberValue.toInt(-1);
            bool lineOk = false;
            const QString rawLine = obj.value(QStringLiteral("line")).isString()
                ? obj.value(QStringLiteral("line")).toString() : QString();
            const quint64 line = rawLine.toULongLong(&lineOk, 10);
            if (!numberValue.isDouble() || number < 0 || number > 9
                || numberValue.toDouble() != number || !lineOk || line == 0
                || rawLine.startsWith(QLatin1Char('-'))
                || numbers.contains(number) || lines.contains(line)) {
                if (error) *error = i18n::tr("工作区文本书签编号或行号无效。");
                return false;
            }
            numbers.insert(number);
            lines.insert(line);
        }
    }
    if (!validateTextManualAlignments(state, &expectedKeys, error)) {
        return false;
    }
    return validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kText), error);
}

bool validateTextMergeState(const QJsonObject& state, QString* error)
{
    static const QVector<StateFieldSpec> kFields = {
        {"basePathEdit", StateFieldType::String},
        {"leftPathEdit", StateFieldType::String},
        {"rightPathEdit", StateFieldType::String},
        {"mergeIgnoreWhitespace", StateFieldType::Bool},
        {"mergeIgnoreCase", StateFieldType::Bool}
    };
    QSet<QString> expectedKeys;
    return validateFields(state, kFields, &expectedKeys, error)
        && checkOptionalBool(state, "mergeIgnoreComments",
                             i18n::trNoop("工作区三方合并注释规则参数无效。"), &expectedKeys, error)
        && checkOptionalBool(state, "mergeShowMinimap",
                             i18n::trNoop("工作区三方合并代码缩略图参数无效。"), &expectedKeys, error)
        && checkOptionalString(state, "mergeIgnoreRegex", 4096,
                               i18n::trNoop("工作区三方合并不重要文本规则无效。"), &expectedKeys, error)
        && checkOptionalString(state, "mergeReplacementRules", 4096,
                               i18n::trNoop("工作区三方合并等价替换规则无效。"), &expectedKeys, error)
        && validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kTextMerge), error);
}

} // namespace

QVector<WorkflowDescriptor> textWorkflowDescriptors()
{
    WorkflowDescriptor textDesc;
    textDesc.id = workflowid::id(workflowid::kText);
    textDesc.title = i18n::tr("文本比较");
    textDesc.primaryFocusObjectName = QStringLiteral("textLeftPath");
    textDesc.leftPathKey = QStringLiteral("textLeftPath");
    textDesc.rightPathKey = QStringLiteral("textRightPath");
    textDesc.createPage = [](const QString& initLeft, const QString& initRight,
                             QWidget* parent, const workflowux::AppMenus& menus,
                             const HostBridge& bridge) -> QWidget* {
        auto* page = new TextComparePage(initLeft, initRight, parent, menus);
        if (bridge.receiver) {
            if (bridge.onOpenOffsetsRequested) {
                QObject::connect(
                    page, &TextComparePage::openOffsetsRequested, bridge.receiver,
                    [cb = bridge.onOpenOffsetsRequested](
                        const QString& l, const QString& r, quint64 offA, quint64 offB) {
                        cb(l, r, offA, offB);
                    });
            }
            if (bridge.onOpenTwoWayMergeRequested) {
                QObject::connect(
                    page, &TextComparePage::openTextMergeRequested, bridge.receiver,
                    [cb = bridge.onOpenTwoWayMergeRequested](const QString& l, const QString& r) {
                        cb(l, r);
                    });
            }
            if (bridge.onOpenDraftTextRequested) {
                QObject::connect(
                    page, &TextComparePage::openDraftCompareRequested, bridge.receiver,
                    [cb = bridge.onOpenDraftTextRequested](
                        const QString& l, const QString& r, const QString& title) {
                        cb(l, r, title);
                    });
            }
        }
        return page;
    };
    textDesc.validateState = &validateTextState;

    WorkflowDescriptor mergeDesc;
    mergeDesc.id = workflowid::id(workflowid::kTextMerge);
    mergeDesc.title = i18n::tr("三方文本合并");
    mergeDesc.primaryFocusObjectName = QStringLiteral("leftPathEdit");
    mergeDesc.leftPathKey = QStringLiteral("leftPathEdit");
    mergeDesc.rightPathKey = QStringLiteral("rightPathEdit");
    mergeDesc.createPage = [](const QString& initLeft, const QString& initRight,
                              QWidget* parent, const workflowux::AppMenus& menus,
                              const HostBridge&) -> QWidget* {
        return new TextMergePage(QString(), initLeft, initRight, parent, menus);
    };
    mergeDesc.validateState = &validateTextMergeState;

    return {textDesc, mergeDesc};
}

} // namespace workflowfactory
