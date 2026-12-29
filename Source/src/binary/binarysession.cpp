#include "binarysession.h"
#include "i18n.h"


namespace bincompare {

BinaryDropDecision decideBinaryDrop(const BinaryDropRequest& request)
{
    BinaryDropDecision decision;
    if (request.running) {
        decision.error = i18n::tr("请等待当前二进制比较任务结束。");
        return decision;
    }
    if (request.paths.isEmpty()) {
        decision.error = i18n::tr("拖放内容中没有本地文件。");
        return decision;
    }
    if (request.paths.size() > 2) {
        decision.error = i18n::tr("一次拖放最多只能比较两个本地文件。");
        return decision;
    }
    if (request.paths.size() == 2) {
        decision.accepted = true;
        decision.compareImmediately = true;
        return decision;
    }

    decision.accepted = true;
    if (request.side == BinaryInputSide::Left) {
        decision.replacementConfirmationRequired = request.leftOccupied;
    } else if (request.side == BinaryInputSide::Right) {
        decision.replacementConfirmationRequired = request.rightOccupied;
    }
    return decision;
}

} // namespace bincompare
