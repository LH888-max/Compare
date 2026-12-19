#include "textcomparedialog.h"
#include "textcomparedialog_internal.h"
#include "textaligncontroller.h"
#include "textpatch.h"
#include "textpatchdialog.h"
#include "textrulepresets.h"
#include "textrulepresetsdialog.h"

#include <QAction>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>

#include <algorithm>

using namespace textcomparedialog_detail;

void TextCompareDialog::setupV63Actions(QMenu* fileMenu,
                                        QMenu* editMenu,
                                        QMenu* searchMenu,
                                        QHBoxLayout* advancedRow3)
{
    if (fileMenu) {
        fileMenu->addSeparator();
        exportPatchAction_ = fileMenu->addAction(text("导出差异补丁 (.patch)..."));
        exportPatchAction_->setObjectName(QStringLiteral("textExportPatchAction"));
        exportPatchAction_->setToolTip(text("将当前左右文本差异生成标准统一差异补丁文件"));
        connect(exportPatchAction_, &QAction::triggered,
                this, &TextCompareDialog::openExportPatchDialog);

        applyPatchAction_ = fileMenu->addAction(text("应用差异补丁 (.patch)..."));
        applyPatchAction_->setObjectName(QStringLiteral("textApplyPatchAction"));
        applyPatchAction_->setToolTip(text("载入或粘贴 .patch 补丁，预览区段匹配状态并安全写入文件"));
        connect(applyPatchAction_, &QAction::triggered,
                this, &TextCompareDialog::openApplyPatchDialog);
    }

    if (editMenu) {
        editMenu->addSeparator();
        rulePresetsAction_ = editMenu->addAction(text("不重要文本规则预设..."));
        rulePresetsAction_->setObjectName(QStringLiteral("textRulePresetsAction"));
        rulePresetsAction_->setToolTip(text("从常用工程正则预设中快速勾选不重要文本忽略规则"));
        connect(rulePresetsAction_, &QAction::triggered,
                this, &TextCompareDialog::openRulePresetsDialog);
    }

    if (advancedRow3) {
        rulePresetsButton_ = new QPushButton(text("预设..."), this);
        rulePresetsButton_->setObjectName(QStringLiteral("textRulePresetsButton"));
        rulePresetsButton_->setProperty("compactAction", true);
        rulePresetsButton_->setToolTip(text("打开不重要文本规则预设管理器"));
        connect(rulePresetsButton_, &QPushButton::clicked,
                this, &TextCompareDialog::openRulePresetsDialog);
        const int regexIdx = advancedRow3->indexOf(ignoreRegexEdit_);
        if (regexIdx >= 0) {
            advancedRow3->insertWidget(regexIdx + 1, rulePresetsButton_);
        } else {
            advancedRow3->addWidget(rulePresetsButton_);
        }
    }

    if (searchMenu) {
        nextBookmarkAction_ = searchMenu->addAction(text("下一个书签"));
        nextBookmarkAction_->setObjectName(QStringLiteral("textNextBookmarkAction"));
        nextBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("F2")));
        nextBookmarkAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        nextBookmarkAction_->setToolTip(text("按行号顺序跳转到下一个已设文本书签"));
        nextBookmarkAction_->setEnabled(false);
        connect(nextBookmarkAction_, &QAction::triggered, this, [this]() {
            stepBookmark(1);
        });

        prevBookmarkAction_ = searchMenu->addAction(text("上一个书签"));
        prevBookmarkAction_->setObjectName(QStringLiteral("textPrevBookmarkAction"));
        prevBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Shift+F2")));
        prevBookmarkAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        prevBookmarkAction_->setToolTip(text("按行号顺序跳转到上一个已设文本书签"));
        prevBookmarkAction_->setEnabled(false);
        connect(prevBookmarkAction_, &QAction::triggered, this, [this]() {
            stepBookmark(-1);
        });
    }
}

bool TextCompareDialog::currentTextPairForPatch(QString* leftTextOut,
                                                QString* rightTextOut,
                                                QString* error) const
{
    if (!leftTextOut || !rightTextOut) return false;
    if (inlineEditing_ && alignController_) {
        *leftTextOut = alignController_->realText(false);
        *rightTextOut = alignController_->realText(true);
        return true;
    }
    const QString leftPath = inputPath(false);
    const QString rightPath = inputPath(true);
    if (!leftPath.isEmpty() || !rightPath.isEmpty()) {
        textedit::TextDocumentSnapshot lSnap;
        textedit::TextDocumentSnapshot rSnap;
        QString ioErr;
        if (!leftPath.isEmpty()) {
            if (!textedit::loadTextDocument(leftPath, 32ull * 1024ull * 1024ull, &lSnap, &ioErr)) {
                if (error) *error = text("无法读取左侧文件：") + ioErr;
                return false;
            }
        }
        if (!rightPath.isEmpty()) {
            if (!textedit::loadTextDocument(rightPath, 32ull * 1024ull * 1024ull, &rSnap, &ioErr)) {
                if (error) *error = text("无法读取右侧文件：") + ioErr;
                return false;
            }
        }
        *leftTextOut = lSnap.text;
        *rightTextOut = rSnap.text;
        return true;
    }
    *leftTextOut = leftPreview_->toPlainText();
    *rightTextOut = rightPreview_->toPlainText();
    return true;
}

bool TextCompareDialog::exportUnifiedPatchTo(const QString& patchPath,
                                             int contextLines,
                                             QString* error) const
{
    QString leftText;
    QString rightText;
    if (!currentTextPairForPatch(&leftText, &rightText, error)) {
        return false;
    }
    textpatch::PatchOptions opts;
    opts.contextLines = contextLines;
    const QString lp = inputPath(false);
    const QString rp = inputPath(true);
    opts.leftLabel = lp.isEmpty()
        ? QStringLiteral("a/left.txt")
        : (QStringLiteral("a/") + QFileInfo(lp).fileName());
    opts.rightLabel = rp.isEmpty()
        ? QStringLiteral("b/right.txt")
        : (QStringLiteral("b/") + QFileInfo(rp).fileName());
    const QString patch = textpatch::buildUnifiedPatchFromText(leftText, rightText, opts);
    if (patch.isEmpty()) {
        if (error) *error = text("左右文本完全一致，没有可导出的差异补丁。");
        return false;
    }
    return textpatch::saveUnifiedPatch(patchPath, patch, error);
}

bool TextCompareDialog::applyUnifiedPatchFromText(const QString& patchText,
                                                  bool targetRightSide,
                                                  bool reverse,
                                                  QString* error)
{
    if (isComparisonRunning()) {
        if (error) *error = text("当前正在比较中，请等待比较完成后再应用补丁。");
        return false;
    }
    const textpatch::ParsedPatch parsed = textpatch::parseUnifiedPatch(patchText);
    if (!parsed.ok || parsed.files.isEmpty()) {
        if (error) *error = parsed.error;
        return false;
    }
    const QString targetPath = inputPath(targetRightSide);
    if (targetPath.isEmpty()) {
        if (error) *error = text("目标侧尚未指定文件路径。");
        return false;
    }
    const textpatch::PatchApplyResult res = textpatch::applyPatchToFile(
        targetPath, parsed.files.first(), reverse, false);
    if (!res.ok) {
        if (error) *error = res.error;
        return false;
    }
    statusLabel_->setText(
        text("已应用补丁到%1（%2 个区段）。")
            .arg(targetRightSide ? text("右侧文件") : text("左侧文件"))
            .arg(res.appliedHunks));
    if (canRecompare()) {
        recompare();
    }
    return true;
}

void TextCompareDialog::openExportPatchDialog()
{
    if (isComparisonRunning()) {
        statusLabel_->setText(text("请等待当前比较完成后再导出补丁。"));
        return;
    }
    QString leftText;
    QString rightText;
    QString err;
    if (!currentTextPairForPatch(&leftText, &rightText, &err)) {
        QMessageBox::warning(this, text("导出补丁失败"), err);
        return;
    }
    TextPatchDialog dlg(TextPatchDialog::Mode::ExportPatch,
                        inputPath(false), inputPath(true),
                        leftText, rightText, this);
    dlg.exec();
}

void TextCompareDialog::openApplyPatchDialog()
{
    if (isComparisonRunning()) {
        statusLabel_->setText(text("请等待当前比较完成后再应用补丁。"));
        return;
    }
    if (hasUnsavedChanges()) {
        QMessageBox::information(this, text("应用差异补丁"),
                                 text("当前存在未保存的编辑内容，请先保存后再应用补丁。"));
        return;
    }
    TextPatchDialog dlg(TextPatchDialog::Mode::ApplyPatch,
                        inputPath(false), inputPath(true),
                        QString(), QString(), this);
    if (dlg.exec() == QDialog::Accepted && dlg.patchApplied()) {
        statusLabel_->setText(text("补丁已安全写入：%1").arg(dlg.appliedTargetPath()));
        if (canRecompare()) {
            recompare();
        }
    }
}

void TextCompareDialog::openRulePresetsDialog()
{
    if (isComparisonRunning()) {
        return;
    }
    TextRulePresetsDialog dlg(ignoreRegexEdit_->text(), this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const QString updated = dlg.resultPatternString();
    if (updated != ignoreRegexEdit_->text()) {
        ignoreRegexEdit_->setText(updated);
        emit sessionStateChanged();
        if (inlineEditing_) {
            recompareInlineText();
        } else if (canRecompare()) {
            recompare();
        }
    }
}

void TextCompareDialog::stepBookmark(int delta)
{
    if (isComparisonRunning() || textBookmarks_.isEmpty()) {
        statusLabel_->setText(text("当前没有已设置的文本书签。"));
        return;
    }
    struct Entry {
        quint64 line;
        int number;
    };
    QVector<Entry> ordered;
    ordered.reserve(textBookmarks_.size());
    for (auto it = textBookmarks_.cbegin(); it != textBookmarks_.cend(); ++it) {
        ordered.append({it.value(), it.key()});
    }
    std::sort(ordered.begin(), ordered.end(), [](const Entry& a, const Entry& b) {
        if (a.line != b.line) return a.line < b.line;
        return a.number < b.number;
    });

    const quint64 curLine = currentBookmarkLine();
    int targetIdx = -1;
    if (delta >= 0) {
        for (int i = 0; i < ordered.size(); ++i) {
            if (ordered.at(i).line > curLine) {
                targetIdx = i;
                break;
            }
        }
        if (targetIdx < 0) targetIdx = 0;
    } else {
        for (int i = ordered.size() - 1; i >= 0; --i) {
            if (ordered.at(i).line < curLine) {
                targetIdx = i;
                break;
            }
        }
        if (targetIdx < 0) targetIdx = ordered.size() - 1;
    }
    goToBookmark(ordered.at(targetIdx).number);
}

QVector<TextManualAlignment> TextCompareDialog::manualAlignments() const
{
    return manualAlignments_;
}

void TextCompareDialog::setManualAlignments(const QVector<TextManualAlignment>& alignments)
{
    manualAlignments_ = alignments;
    manualAlignmentUndo_.clear();
    manualAlignmentRedo_.clear();
    manualAlignmentPending_ = false;
    preserveManualAlignmentsOnNextCompare_ = !manualAlignments_.isEmpty();
    if (previewDocumentsLoaded_) {
        buildAlignPreview();
        applyDifferenceHighlights(currentDifference_, false);
    }
    syncAlign();
    emit sessionStateChanged();
}

void TextCompareDialog::saveManualAlignmentsToJson(QJsonObject* state) const
{
    if (!state || manualAlignments_.isEmpty()) return;
    QJsonArray arr;
    for (const TextManualAlignment& a : manualAlignments_) {
        QJsonObject obj;
        const QString kindStr = a.kind == TextManualAlignment::IsolateLeftLines
            ? QStringLiteral("isolate-left")
            : (a.kind == TextManualAlignment::IsolateRightLines
                   ? QStringLiteral("isolate-right")
                   : QStringLiteral("align"));
        obj.insert(QStringLiteral("kind"), kindStr);
        obj.insert(QStringLiteral("firstLineA"), QString::number(a.firstLineA));
        obj.insert(QStringLiteral("lastLineA"), QString::number(a.lastLineA));
        obj.insert(QStringLiteral("firstLineB"), QString::number(a.firstLineB));
        obj.insert(QStringLiteral("lastLineB"), QString::number(a.lastLineB));
        arr.append(obj);
    }
    state->insert(QStringLiteral("textManualAlignments"), arr);
}

void TextCompareDialog::restoreManualAlignmentsFromJson(const QJsonObject& state)
{
    const QJsonArray arr = state.value(QStringLiteral("textManualAlignments")).toArray();
    QVector<TextManualAlignment> restored;
    restored.reserve(arr.size());
    for (const QJsonValue& item : arr) {
        if (!item.isObject()) continue;
        const QJsonObject obj = item.toObject();
        const QString kindStr = obj.value(QStringLiteral("kind")).toString();
        TextManualAlignment a;
        if (kindStr == QLatin1String("align")) {
            a.kind = TextManualAlignment::AlignLines;
        } else if (kindStr == QLatin1String("isolate-left")) {
            a.kind = TextManualAlignment::IsolateLeftLines;
        } else if (kindStr == QLatin1String("isolate-right")) {
            a.kind = TextManualAlignment::IsolateRightLines;
        } else {
            continue;
        }
        bool ok1 = false, ok2 = false, ok3 = false, ok4 = false;
        a.firstLineA = obj.value(QStringLiteral("firstLineA")).toString().toULongLong(&ok1);
        a.lastLineA = obj.value(QStringLiteral("lastLineA")).toString().toULongLong(&ok2);
        a.firstLineB = obj.value(QStringLiteral("firstLineB")).toString().toULongLong(&ok3);
        a.lastLineB = obj.value(QStringLiteral("lastLineB")).toString().toULongLong(&ok4);
        if (ok1 && ok2 && ok3 && ok4) {
            restored.append(a);
        }
    }
    if (!restored.isEmpty()) {
        setManualAlignments(restored);
    }
}

void TextCompareDialog::maybeClearAlignForCompare()
{
    if (!preserveManualAlignmentsOnNextCompare_) {
        clearAlign();
    }
    preserveManualAlignmentsOnNextCompare_ = false;
}

void TextCompareDialog::setupEncodingControls(QMenu* fileMenu,
                                              workflowux::ShellStatus* statusBar)
{
    encodingButton_ = new QToolButton(this);
    encodingButton_->setObjectName(QStringLiteral("textEncodingButton"));
    encodingButton_->setText(text("切换编码"));
    encodingButton_->setAutoRaise(true);
    encodingButton_->setPopupMode(QToolButton::InstantPopup);
    encodingButton_->setProperty("compactAction", true);
    encodingButton_->setToolTip(text("手动指定左侧或右侧文件的解码编码（如 GB18030 / Windows-1252 / UTF-8）"));
    encodingButton_->setAccessibleName(text("切换文本编码"));

    auto* menu = new QMenu(encodingButton_);
    menu->setObjectName(QStringLiteral("textEncodingMenu"));
    struct EncChoice { const char* label; const char* key; const char* tag; };
    static const EncChoice kChoices[] = {
        {"自动检测", "", "Auto"},
        {"UTF-8", "utf-8", "Utf8"},
        {"UTF-8 (BOM)", "utf-8-bom", "Utf8Bom"},
        {"GB18030 / GBK", "gb18030", "Gb18030"},
        {"Windows-1252 (Latin-1)", "windows-1252", "Win1252"},
        {"UTF-16 LE", "utf-16le", "Utf16Le"},
        {"UTF-16 BE", "utf-16be", "Utf16Be"},
    };
    const auto addSideMenu = [&](const char* title, int mask, const char* prefix) {
        QMenu* sub = menu->addMenu(text(title));
        auto* grp = new QActionGroup(sub);
        grp->setExclusive(true);
        for (const EncChoice& c : kChoices) {
            QAction* act = sub->addAction(text(c.label));
            act->setObjectName(QStringLiteral("textEncoding%1%2")
                                   .arg(QString::fromLatin1(prefix), QString::fromLatin1(c.tag)));
            act->setCheckable(true);
            act->setData(QString::fromLatin1(c.key));
            grp->addAction(act);
            connect(act, &QAction::triggered, this, [this, mask, key = QString::fromLatin1(c.key)]() {
                setEncodingOverride(mask, key);
            });
        }
        connect(sub, &QMenu::aboutToShow, this, [this, sub, mask]() {
            const QString cur = (mask == 2) ? rightEncodingOverride_ : leftEncodingOverride_;
            for (QAction* act : sub->actions()) {
                act->setChecked(act->data().toString() == cur);
            }
        });
    };
    addSideMenu("左侧编码", 1, "Left");
    addSideMenu("右侧编码", 2, "Right");
    menu->addSeparator();
    for (const EncChoice& c : {kChoices[0], kChoices[1], kChoices[3], kChoices[4]}) {
        QAction* act = menu->addAction(text("双侧：%1").arg(text(c.label)));
        act->setObjectName(QStringLiteral("textEncodingBoth%1").arg(QString::fromLatin1(c.tag)));
        connect(act, &QAction::triggered, this, [this, key = QString::fromLatin1(c.key)]() {
            setEncodingOverride(3, key);
        });
    }
    encodingButton_->setMenu(menu);
    if (statusBar) statusBar->addIndicator(encodingButton_);
    if (fileMenu) {
        QAction* encMenuAct = fileMenu->addMenu(menu);
        encMenuAct->setText(text("重新解码（切换编码）"));
    }
}

void TextCompareDialog::refreshEncodingLabels()
{
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftMetadataLabel_) {
        leftMetadataLabel_->setText(fileMetadataText(leftPath, leftEncodingOverride_));
    }
    if (rightMetadataLabel_) {
        rightMetadataLabel_->setText(fileMetadataText(rightPath, rightEncodingOverride_));
    }
    if (encodingLabel_) {
        encodingLabel_->setText(encodingCapsuleText(
            leftPath, rightPath, leftEncodingOverride_, rightEncodingOverride_));
    }
}

void TextCompareDialog::setEncodingOverride(int sideMask, const QString& encodingKey)
{
    if (isComparisonRunning()) return;
    if (hasInlineChanges() && !confirmDiscardInlineEdits(text("切换文本编码"))) {
        return;
    }
    if (sideMask & 1) leftEncodingOverride_ = encodingKey;
    if (sideMask & 2) rightEncodingOverride_ = encodingKey;
    refreshEncodingLabels();
    emit sessionStateChanged();
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        if (inlineEditing_) leaveInline();
        startCompare();
    } else if (!inputPath(false).isEmpty()) {
        previewSingleSide(false, inputPath(false));
    } else if (!inputPath(true).isEmpty()) {
        previewSingleSide(true, inputPath(true));
    }
}

void TextCompareDialog::syncV63RunningState(bool running)
{
    const bool idle = !running;
    if (exportPatchAction_) exportPatchAction_->setEnabled(idle);
    if (applyPatchAction_) applyPatchAction_->setEnabled(idle);
    if (rulePresetsAction_) rulePresetsAction_->setEnabled(idle);
    if (rulePresetsButton_) rulePresetsButton_->setEnabled(idle);
    if (encodingButton_) encodingButton_->setEnabled(idle);
}
