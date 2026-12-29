#include "workflowfactory.h"
#include "imagecomparepage.h"
#include "i18n.h"

namespace workflowfactory {

namespace {

bool validateImageState(const QJsonObject& state, QString* error)
{
    static const QVector<StateFieldSpec> kFields = {
        {"imageLeftPath", StateFieldType::String},
        {"imageRightPath", StateFieldType::String},
        {"imageTolerance", StateFieldType::Int, 0, 255},
        {"imageCompareAlpha", StateFieldType::Bool}
    };
    QSet<QString> expectedKeys;
    if (!validateFields(state, kFields, &expectedKeys, error)) {
        return false;
    }
    if (!checkOptionalBool(state, "imageIgnoreColorEnabled",
                           i18n::trNoop("工作区图像忽略色开关参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "imageFitToWindow",
                              i18n::trNoop("工作区图像适应窗口参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "imageLeftFlipH",
                              i18n::trNoop("工作区图像单侧翻转参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "imageLeftFlipV",
                              i18n::trNoop("工作区图像单侧翻转参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "imageRightFlipH",
                              i18n::trNoop("工作区图像单侧翻转参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "imageRightFlipV",
                              i18n::trNoop("工作区图像单侧翻转参数无效。"), &expectedKeys, error)
        || !checkOptionalBool(state, "imagePerceptualTolerance",
                              i18n::trNoop("工作区图像感知容差开关参数无效。"), &expectedKeys, error)
        || !checkOptionalString(state, "imageIgnoreColor", 0,
                                i18n::trNoop("工作区图像忽略色值参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "imageIgnoreTolerance", 0, 255,
                             i18n::trNoop("工作区图像忽略色容差参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "imageOffsetX", -4096, 4096,
                             i18n::trNoop("工作区图像偏移参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "imageOffsetY", -4096, 4096,
                             i18n::trNoop("工作区图像偏移参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "imageDiffMode", 0, 8,
                             i18n::trNoop("工作区图像模式参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "imageChannel", 0, 8,
                             i18n::trNoop("工作区图像模式参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "imageZoomPercent", 25, 800,
                             i18n::trNoop("工作区图像缩放参数无效。"), &expectedKeys, error)
        || !checkOptionalInt(state, "imageFlickerIntervalMs", 150, 2000,
                             i18n::trNoop("工作区图像闪烁间隔参数无效。"), &expectedKeys, error)) {
        return false;
    }
    for (const char* rotKey : {"imageLeftRotation", "imageRightRotation"}) {
        const QString key = QString::fromLatin1(rotKey);
        if (const QJsonValue val = state.value(key); !val.isUndefined()) {
            const int v = val.toInt(-1);
            if (!val.isDouble() || val.toDouble() != v
                || (v != 0 && v != 90 && v != 180 && v != 270)) {
                if (error) *error = i18n::tr("工作区图像单侧旋转参数无效。");
                return false;
            }
            expectedKeys.insert(key);
        }
    }
    return validateExactKeys(state, expectedKeys, workflowid::id(workflowid::kImage), error);
}

} // namespace

QVector<WorkflowDescriptor> imageWorkflowDescriptors()
{
    WorkflowDescriptor image;
    image.id = workflowid::id(workflowid::kImage);
    image.title = i18n::tr("图像比较");
    image.primaryFocusObjectName = QStringLiteral("imageLeftPath");
    image.leftPathKey = QStringLiteral("imageLeftPath");
    image.rightPathKey = QStringLiteral("imageRightPath");
    image.createPage = [](const QString& initLeft, const QString& initRight,
                          QWidget* parent, const workflowux::AppMenus& menus,
                          const HostBridge&) -> QWidget* {
        return new ImageComparePage(initLeft, initRight, parent, menus);
    };
    image.validateState = &validateImageState;
    return {image};
}

} // namespace workflowfactory
