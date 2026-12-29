#include "textstructuredbridge.h"
#include "structuredtreepanel.h"

#include "atomicdocumentwriter.h"
#include "structuredsemantic.h"
#include "textcodec.h"
#include "i18n.h"

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QToolButton>

namespace {


void syncCheckState(QToolButton* btn, QAction* act, bool checked)
{
    if (btn && btn->isChecked() != checked) {
        QSignalBlocker b(btn);
        btn->setChecked(checked);
    }
    if (act && act->isChecked() != checked) {
        QSignalBlocker b(act);
        act->setChecked(checked);
    }
}

} // namespace

void TextStructuredBridge::setPanel(StructuredTreePanel* panel, QStackedWidget* viewStack)
{
    panel_ = panel;
    viewStack_ = viewStack;
}

bool TextStructuredBridge::hasDirtySide() const
{
    return panel_ && (panel_->hasDirtySide(false) || panel_->hasDirtySide(true));
}

bool TextStructuredBridge::hasDirtySide(bool rightSide) const
{
    return panel_ && panel_->hasDirtySide(rightSide);
}

void TextStructuredBridge::applyThemePalette()
{
    if (panel_) panel_->applyThemePalette();
}

void TextStructuredBridge::clear()
{
    if (panel_) panel_->clear();
}

void TextStructuredBridge::stepDiff(int delta)
{
    if (panel_) panel_->stepDiff(delta);
}

void TextStructuredBridge::preprocessPair(const QString& leftPath,
                                          const QString& rightPath,
                                          textcompare::StructuredFormat requestedFormat,
                                          QString* leftTextInOut,
                                          QString* rightTextInOut)
{
    activeFormat_ = textcompare::StructuredFormat::None;
    normalizedLeft_.clear();
    normalizedRight_.clear();
    if (requestedFormat == textcompare::StructuredFormat::None) return;

    textcompare::StructuredFormat effFormat = requestedFormat;
    if (effFormat == textcompare::StructuredFormat::Auto) {
        effFormat = textcompare::detectStructuredFormat(leftPath);
        if (effFormat == textcompare::StructuredFormat::None) {
            effFormat = textcompare::detectStructuredFormat(rightPath);
        }
    }
    if (effFormat == textcompare::StructuredFormat::None) return;

    bool anyFormatted = false;
    QString formatted;
    if (leftTextInOut && textcompare::preprocessStructuredText(*leftTextInOut, effFormat, &formatted)) {
        *leftTextInOut = formatted;
        normalizedLeft_ = formatted;
        anyFormatted = true;
    }
    if (rightTextInOut && textcompare::preprocessStructuredText(*rightTextInOut, effFormat, &formatted)) {
        *rightTextInOut = formatted;
        normalizedRight_ = formatted;
        anyFormatted = true;
    }
    if (anyFormatted) activeFormat_ = effFormat;
}

void TextStructuredBridge::applyPreprocessed(textcompare::StructuredFormat activeFormat,
                                             const QString& normalizedLeft,
                                             const QString& normalizedRight)
{
    activeFormat_ = activeFormat;
    normalizedLeft_ = normalizedLeft;
    normalizedRight_ = normalizedRight;
}

void TextStructuredBridge::updateUi(QLabel* badgeLabel,
                                    QPushButton* exportBtn,
                                    QAction* exportAct,
                                    bool comparisonRunning) const
{
    const bool active = activeFormat_ != textcompare::StructuredFormat::None && hasNormalizedTexts();
    if (badgeLabel) {
        if (active) {
            QString fmtName;
            switch (activeFormat_) {
            case textcompare::StructuredFormat::Json: fmtName = QStringLiteral("JSON"); break;
            case textcompare::StructuredFormat::Yaml: fmtName = QStringLiteral("YAML"); break;
            case textcompare::StructuredFormat::Toml: fmtName = QStringLiteral("TOML"); break;
            case textcompare::StructuredFormat::Xml:  fmtName = QStringLiteral("XML"); break;
            case textcompare::StructuredFormat::Ini:  fmtName = QStringLiteral("INI"); break;
            default: fmtName = textcompare::structuredFormatLabel(activeFormat_); break;
            }
            badgeLabel->setText(i18n::tr("结构化：%1").arg(fmtName));
            badgeLabel->setToolTip(
                i18n::tr("当前已按 %1 整理键序与缩进后对比，可通过“导出整理后文件”保存结果或切换“树形”视图").arg(fmtName));
            badgeLabel->show();
        } else {
            badgeLabel->hide();
            badgeLabel->clear();
        }
    }
    const bool canExport = !comparisonRunning && active;
    if (exportBtn) exportBtn->setEnabled(canExport);
    if (exportAct) exportAct->setEnabled(canExport);
}

bool TextStructuredBridge::reloadTree(QWidget* owner,
                                      const QString& leftRaw,
                                      const QString& rightRaw,
                                      textcompare::StructuredFormat reqFmt,
                                      const QString& leftPath,
                                      const QString& rightPath,
                                      QString* statusOut)
{
    Q_UNUSED(owner);
    if (!panel_) return false;
    const bool ok = panel_->loadTexts(leftRaw, rightRaw, reqFmt, leftPath, rightPath);
    if (ok && statusOut) {
        *statusOut = i18n::tr("已进入原生树形语义对比视图（%1 处语义差异）。")
                         .arg(panel_->totalLeafDiffs());
    }
    return ok;
}

bool TextStructuredBridge::saveTreeSide(QWidget* owner,
                                        bool rightSide,
                                        textedit::TextDocumentSnapshot* snapshot,
                                        QString* inputPathInOut,
                                        QString* comparedPathInOut,
                                        QString* statusOut)
{
    if (!panel_ || !panel_->isLoaded() || !snapshot) return false;
    const QString sideName = rightSide ? i18n::tr("右侧") : i18n::tr("左侧");
    QString serialized;
    QString err;
    bool usedFallback = false;
    if (!panel_->patchedText(rightSide, &serialized, &usedFallback, &err)) {
        if (statusOut) *statusOut = sideName + i18n::tr("保存准备失败：") + err;
        QMessageBox::critical(owner, i18n::tr("保存失败"), err);
        return false;
    }

    const bool isMultiDocYaml = (panel_->activeFormat() == textcompare::StructuredFormat::Yaml
                                 && panel_->yamlDocCount() > 1);
    if (!isMultiDocYaml) {
        semantic::Document verifyDoc;
        if (!semantic::parseDocument(serialized, panel_->activeFormat(), &verifyDoc)) {
            const QString msg = i18n::tr("合并后的 %1 内容语法校验未通过，已取消写盘：%2")
                                    .arg(sideName, verifyDoc.error);
            if (statusOut) *statusOut = msg;
            QMessageBox::critical(owner, i18n::tr("保存失败"), msg);
            return false;
        }
    } else {
        QVector<semantic::YamlDocSlice> verifySlices;
        if (!semantic::splitYamlDocuments(serialized, &verifySlices) || verifySlices.isEmpty()) {
            const QString msg = i18n::tr("合并后的 %1 多文档 YAML 校验未通过，已取消写盘。").arg(sideName);
            if (statusOut) *statusOut = msg;
            QMessageBox::critical(owner, i18n::tr("保存失败"), msg);
            return false;
        }
        for (const semantic::YamlDocSlice& slice : verifySlices) {
            if (slice.rawText.trimmed().isEmpty()) continue;
            semantic::Document verifyDoc;
            if (!semantic::parseDocument(slice.rawText, textcompare::StructuredFormat::Yaml, &verifyDoc)) {
                const QString msg = i18n::tr("合并后的 %1 多文档 YAML（第 %2 份）语法校验未通过，已取消写盘：%3")
                                        .arg(sideName).arg(slice.index + 1).arg(verifyDoc.error);
                if (statusOut) *statusOut = msg;
                QMessageBox::critical(owner, i18n::tr("保存失败"), msg);
                return false;
            }
        }
    }

    if (snapshot->path.isEmpty()) {
        const QString targetPath = QFileDialog::getSaveFileName(
            owner, i18n::tr("保存") + sideName + i18n::tr("结构化文件"),
            inputPathInOut ? *inputPathInOut : QString(),
            i18n::tr("结构化文件 (*.json *.jsonc *.yaml *.yml *.toml *.xml *.ini);;所有文件 (*.*)"));
        if (targetPath.isEmpty()) return false;
        if (!textedit::saveTextDocumentAs(targetPath, snapshot, serialized, &err)) {
            if (statusOut) *statusOut = sideName + i18n::tr("保存失败：") + err;
            QMessageBox::critical(owner, i18n::tr("保存失败"), err);
            return false;
        }
        if (inputPathInOut) *inputPathInOut = targetPath;
        if (comparedPathInOut) *comparedPathInOut = targetPath;
    } else if (!textedit::saveTextDocument(snapshot, serialized, &err)) {
        if (statusOut) *statusOut = sideName + i18n::tr("保存失败：") + err;
        QMessageBox::critical(owner, i18n::tr("保存失败"), err);
        return false;
    }

    snapshot->text = serialized;
    saved_ = true;
    panel_->markSideSaved(rightSide);
    if (statusOut) {
        *statusOut = usedFallback
            ? sideName + i18n::tr("结构化文件已保留原编码安全保存（部分结构变更已自动整理格式）。")
            : sideName + i18n::tr("结构化文件已保留原编码、注释与格式安全保存。");
    }
    return true;
}

bool TextStructuredBridge::exportNormalizedFiles(const QString& leftOutPath,
                                                 const QString& rightOutPath,
                                                 QString* error) const
{
    if (activeFormat_ == textcompare::StructuredFormat::None || !hasNormalizedTexts()) {
        if (error) *error = i18n::tr("当前未启用结构化格式整理，没有可导出的结果。");
        return false;
    }
    if (!leftOutPath.trimmed().isEmpty() && !normalizedLeft_.isEmpty()) {
        if (!atomicwriter::writeTextWithEncoding(
                leftOutPath, normalizedLeft_, textcodec::Encoding::Utf8, false, QByteArray("\n"), error)) {
            return false;
        }
    }
    if (!rightOutPath.trimmed().isEmpty() && !normalizedRight_.isEmpty()) {
        if (!atomicwriter::writeTextWithEncoding(
                rightOutPath, normalizedRight_, textcodec::Encoding::Utf8, false, QByteArray("\n"), error)) {
            return false;
        }
    }
    return true;
}

void TextStructuredBridge::promptExportNormalized(QWidget* owner,
                                                  const QString& comparedLeftPath,
                                                  QString* statusOut) const
{
    if (activeFormat_ == textcompare::StructuredFormat::None || !hasNormalizedTexts()) {
        QMessageBox::information(owner, i18n::tr("导出整理后文件"),
                                 i18n::tr("当前未处于 JSON / YAML / TOML / XML / INI 结构化对比状态。"));
        return;
    }
    const QString dir = QFileDialog::getExistingDirectory(
        owner, i18n::tr("选择导出目录"), QFileInfo(comparedLeftPath).absolutePath());
    if (dir.isEmpty()) return;
    const QFileInfo li(comparedLeftPath);
    const QString ext = li.suffix().isEmpty() ? QStringLiteral("txt") : li.suffix();
    const QString leftBase = li.completeBaseName().isEmpty() ? QStringLiteral("left") : li.completeBaseName();
    const QString rightBase = QStringLiteral("right");
    const QString leftOut = QDir(dir).filePath(leftBase + QStringLiteral(".normalized.") + ext);
    const QString rightOut = QDir(dir).filePath(rightBase + QStringLiteral(".normalized.") + ext);
    QString err;
    if (!exportNormalizedFiles(leftOut, rightOut, &err)) {
        QMessageBox::critical(owner, i18n::tr("导出整理后文件失败"), err);
        return;
    }
    if (statusOut) *statusOut = i18n::tr("已导出整理后文件到：%1").arg(QDir::toNativeSeparators(dir));
}

bool TextStructuredBridge::beginExitTreeMode(QWidget* owner,
                                             QToolButton* toggleBtn,
                                             QAction* toggleAct,
                                             const std::function<bool(bool)>& saveSideFn,
                                             const std::function<void()>& onDirtyChanged)
{
    if (!hasDirtySide()) return true;
    const auto choice = QMessageBox::question(
        owner, i18n::tr("未保存的语义合并"),
        i18n::tr("树形语义视图中存在未保存的节点合并修改，切回纯文本视图前是否保存？"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (choice == QMessageBox::Cancel) {
        syncCheckState(toggleBtn, toggleAct, true);
        return false;
    }
    if (choice == QMessageBox::Save) {
        bool ok = true;
        if (hasDirtySide(false) && saveSideFn) ok = saveSideFn(false) && ok;
        if (hasDirtySide(true) && saveSideFn) ok = saveSideFn(true) && ok;
        if (!ok) {
            syncCheckState(toggleBtn, toggleAct, true);
            return false;
        }
    } else if (choice == QMessageBox::Discard) {
        clear();
        if (onDirtyChanged) onDirtyChanged();
    }
    return true;
}

bool TextStructuredBridge::setTreeMode(bool enabled,
                                       QToolButton* toggleBtn,
                                       QAction* toggleAct,
                                       bool* outShouldRecompare)
{
    if (!viewStack_ || !panel_) return false;
    if (treeMode_ == enabled) {
        syncCheckState(toggleBtn, toggleAct, enabled);
        return false;
    }
    const bool hadSaved = !enabled && treeMode_ && saved_;
    treeMode_ = enabled;
    if (enabled) saved_ = false;
    syncCheckState(toggleBtn, toggleAct, enabled);
    viewStack_->setCurrentIndex(enabled ? 1 : 0);
    if (enabled) panel_->applyThemePalette();
    if (outShouldRecompare) *outShouldRecompare = hadSaved;
    return true;
}
