#include "comparewindow_internal.h"

#include "sessiondefaults.h"

using namespace comparewindow_detail;

void CompareWindow::initSessionDefaultActions(QMenu* sessionMenu)
{
    saveSessionDefaultAction_ = new QAction(text("将当前规则设为新建默认值"), this);
    saveSessionDefaultAction_->setObjectName(QStringLiteral("saveSessionDefaultAction"));
    saveSessionDefaultAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    const QString saveTip = text("把当前工作流页面的对比规则保存为新建会话默认模板（不包含具体文件路径）。");
    saveSessionDefaultAction_->setToolTip(saveTip);
    saveSessionDefaultAction_->setStatusTip(saveTip);
    saveSessionDefaultAction_->setWhatsThis(saveTip);
    saveSessionDefaultAction_->setEnabled(false);

    resetSessionDefaultAction_ = new QAction(text("恢复当前类型新建默认值"), this);
    resetSessionDefaultAction_->setObjectName(QStringLiteral("resetSessionDefaultAction"));
    resetSessionDefaultAction_->setIcon(apptheme::icon(apptheme::IconId::Reset));
    const QString resetTip = text("清除当前工作流类型的自定义默认模板，恢复内置出厂规则。");
    resetSessionDefaultAction_->setToolTip(resetTip);
    resetSessionDefaultAction_->setStatusTip(resetTip);
    resetSessionDefaultAction_->setWhatsThis(resetTip);
    resetSessionDefaultAction_->setEnabled(false);

    connect(saveSessionDefaultAction_, &QAction::triggered, this, [this]() {
        saveActiveSessionAsDefault();
    });
    connect(resetSessionDefaultAction_, &QAction::triggered, this, [this]() {
        resetActiveSessionDefault();
    });

    if (sessionMenu) {
        sessionMenu->addAction(saveSessionDefaultAction_);
        sessionMenu->addAction(resetSessionDefaultAction_);
    }
}

void CompareWindow::updateSessionDefaultActions()
{
    const int idx = activeSessionIndex();
    const bool onWorkflow = idx >= 0 && workflowStack_
        && workflowStack_->currentWidget() != workbenchPage_;
    const QString wfId = onWorkflow ? sessions_.at(idx).workflowId : QString();
    const bool supported = onWorkflow && sessiondefaults::supportedWorkflowIds().contains(wfId);
    if (saveSessionDefaultAction_) {
        saveSessionDefaultAction_->setEnabled(supported && !taskRunning(sessions_.at(idx)));
    }
    if (resetSessionDefaultAction_) {
        resetSessionDefaultAction_->setEnabled(supported && sessiondefaults::hasDefaultState(wfId));
    }
}

bool CompareWindow::saveActiveSessionAsDefault()
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        showStatus(text("请先打开一个比较会话页面，再将其规则设为新建默认值。"), 6000);
        return false;
    }
    const OpenSession& session = sessions_.at(idx);
    if (taskRunning(session)) {
        showStatus(text("当前比较任务正在运行，请稍后再保存默认模板。"), 6000);
        return false;
    }
    const QJsonObject state = workflowState(session.workflowId, session.page);
    if (!sessiondefaults::saveDefaultState(session.workflowId, state)) {
        showStatus(text("当前工作流暂不支持保存自定义默认模板。"), 6000);
        return false;
    }
    updateSessionDefaultActions();
    showStatus(text("已将当前「%1」规则保存为新建默认模板（%2 项规则）。")
                   .arg(sessiondefaults::workflowDisplayName(session.workflowId))
                   .arg(sessiondefaults::customizedFieldCount(session.workflowId)),
               8000);
    return true;
}

bool CompareWindow::resetActiveSessionDefault()
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return false;
    }
    const QString wfId = sessions_.at(idx).workflowId;
    if (!sessiondefaults::supportedWorkflowIds().contains(wfId)) {
        return false;
    }
    sessiondefaults::clearDefaultState(wfId);
    updateSessionDefaultActions();
    showStatus(text("已恢复「%1」的新建默认规则为出厂设置。")
                   .arg(sessiondefaults::workflowDisplayName(wfId)),
               8000);
    return true;
}

namespace comparewindow_detail {

bool validateTextManualAlignments(const QJsonObject& state,
                                  QSet<QString>* expectedKeys,
                                  QString* error)
{
    const QJsonValue alignVal = state.value(QStringLiteral("textManualAlignments"));
    if (alignVal.isUndefined()) {
        return true;
    }
    if (expectedKeys) {
        expectedKeys->insert(QStringLiteral("textManualAlignments"));
    }
    if (!alignVal.isArray() || alignVal.toArray().size() > 512) {
        if (error) *error = text("工作区文本手工对齐列表无效。");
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
            if (error) *error = text("工作区文本手工对齐项无效。");
            return false;
        }
        const QJsonObject obj = item.toObject();
        const QStringList keyList = obj.keys();
        const QSet<QString> keys(keyList.cbegin(), keyList.cend());
        if (keys != kFields) {
            if (error) *error = text("工作区文本手工对齐字段无效。");
            return false;
        }
        const QString kind = obj.value(QStringLiteral("kind")).toString();
        if (kind != QLatin1String("align")
            && kind != QLatin1String("isolate-left")
            && kind != QLatin1String("isolate-right")) {
            if (error) *error = text("工作区文本手工对齐类型无效。");
            return false;
        }
        for (const char* lineKey : {"firstLineA", "lastLineA", "firstLineB", "lastLineB"}) {
            const QJsonValue lv = obj.value(QString::fromLatin1(lineKey));
            bool ok = false;
            const QString raw = lv.isString() ? lv.toString() : QString();
            raw.toULongLong(&ok, 10);
            if (!ok || raw.startsWith(QLatin1Char('-'))) {
                if (error) *error = text("工作区文本手工对齐行号无效。");
                return false;
            }
        }
    }
    return true;
}

bool validateFolderV63State(const QJsonObject& state,
                            QSet<QString>* expectedKeys,
                            QString* error)
{
    const QJsonValue structuredVal = state.value(QStringLiteral("folderRulesStructured"));
    if (!structuredVal.isUndefined()) {
        if (!structuredVal.isBool()) {
            if (error) *error = text("工作区文件夹结构化规则参数无效。");
            return false;
        }
        if (expectedKeys) expectedKeys->insert(QStringLiteral("folderRulesStructured"));
    }
    const QJsonValue regexVal = state.value(QStringLiteral("folderRulesIgnoreRegex"));
    if (!regexVal.isUndefined()) {
        if (!regexVal.isString() || regexVal.toString().size() > 4096) {
            if (error) *error = text("工作区文件夹不重要文本正则参数无效。");
            return false;
        }
        if (expectedKeys) expectedKeys->insert(QStringLiteral("folderRulesIgnoreRegex"));
    }
    return true;
}

} // namespace comparewindow_detail
