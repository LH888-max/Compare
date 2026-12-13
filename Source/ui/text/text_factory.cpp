#include "workflowfactory.h"
#include "textcomparedialog.h"
#include "textmergedialog.h"

namespace workflowfactory {

QWidget* createTextPage(const QString& workflowId,
                        const QString& initLeft,
                        const QString& initRight,
                        QWidget* parent,
                        const workflowux::AppMenus& menus,
                        const HostBridge& bridge)
{
    if (workflowId == QLatin1String("merge")) {
        return new TextMergeDialog(QString(), initLeft, initRight, parent, menus);
    }

    auto* page = new TextCompareDialog(initLeft, initRight, parent, menus);
    if (bridge.receiver) {
        if (bridge.onOpenOffsetsRequested) {
            QObject::connect(
                page, &TextCompareDialog::openOffsetsRequested, bridge.receiver,
                [cb = bridge.onOpenOffsetsRequested](
                    const QString& l, const QString& r, quint64 offA, quint64 offB) {
                    cb(l, r, offA, offB);
                });
        }
        if (bridge.onOpenTwoWayMergeRequested) {
            QObject::connect(
                page, &TextCompareDialog::openTextMergeRequested, bridge.receiver,
                [cb = bridge.onOpenTwoWayMergeRequested](const QString& l, const QString& r) {
                    cb(l, r);
                });
        }
    }
    return page;
}

} // namespace workflowfactory
