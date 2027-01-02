#include "binarywidgets.h"
#include "binarysessionstate.h"
#include "apptheme_tokens.h"
#include "binarycomparerunner.h"
#include "binarysession.h"
#include "diffoverviewwidget.h"
#include "emptystateoverlay.h"
#include "formatutils.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "hexviewwidget_internal.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessionrulesdialog.h"
#include "toggleswitch.h"
#include "workflowux.h"
#include "i18n.h"

#include <QAction>
#include <QCheckBox>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

#include <limits>


namespace binarywidgets {

void updateParameterSummary(const Controls& c, bool autoLineBytes, int effectiveLineBytes)
{
    if (!c.parameterSummary) return;
    const QString range = c.compareLengthEdit->text().trimmed() == QLatin1String("0")
        ? i18n::tr("全文件")
        : i18n::tr("长度 %1 字节").arg(c.compareLengthEdit->text().trimmed());
    const QString lineLabel = autoLineBytes
        ? i18n::tr("%1 字节/行（自动）").arg(effectiveLineBytes)
        : i18n::tr("%1 字节/行").arg(c.lineBytesEdit->text().trimmed());
    const QString asciiLabel = (c.showAsciiCheck && c.showAsciiCheck->isChecked())
        ? i18n::tr("显示 ASCII")
        : i18n::tr("仅十六进制");
    const QString summary = i18n::tr("%1 · %2 · %3").arg(range, lineLabel, asciiLabel);
    c.parameterSummary->setText(summary);
    c.parameterSummary->setToolTip(summary);
}

void updateBinaryInfo(const Controls& c, int effectiveLineBytes)
{
    Q_UNUSED(effectiveLineBytes);
    const auto describeFile = [](const QString& path, bool* hasContent) {
        const QString trimmed = path.trimmed();
        if (trimmed.isEmpty()) {
            if (hasContent) *hasContent = false;
            return QString();
        }
        if (hasContent) *hasContent = true;
        const QFileInfo info(trimmed);
        if (!info.exists() || !info.isFile()) return i18n::tr("文件不存在");
        return info.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
            + QStringLiteral("   ") + formatutils::formatBytes(static_cast<quint64>(info.size()), formatutils::ByteUnitStyle::Short)
            + i18n::tr("（") + QLocale().toString(info.size()) + i18n::tr(" B）");
    };
    const auto describeTooltip = [](const QString& path, const QString& summary) {
        const QFileInfo info(path.trimmed());
        if (!info.exists() || !info.isFile()) return summary;
        return summary + i18n::tr("（精确 %1 字节）").arg(QLocale().toString(info.size()));
    };
    bool hasLeft = false;
    bool hasRight = false;
    const QString leftDesc = describeFile(c.leftFileEdit->text(), &hasLeft);
    const QString rightDesc = describeFile(c.rightFileEdit->text(), &hasRight);
    c.leftPaneInfoLabel->setText(leftDesc);
    c.rightPaneInfoLabel->setText(rightDesc);
    c.leftPaneInfoLabel->setToolTip(describeTooltip(c.leftFileEdit->text(), leftDesc));
    c.rightPaneInfoLabel->setToolTip(describeTooltip(c.rightFileEdit->text(), rightDesc));
    c.leftPaneInfoLabel->setVisible(hasLeft);
    c.rightPaneInfoLabel->setVisible(hasRight);
}

void applyThemeAndFont(Controls* c, int hexFontSizeOverride)
{
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QPalette overviewPalette = c->diffOverview->palette();
    overviewPalette.setColor(QPalette::Base, tk.surface);
    overviewPalette.setColor(QPalette::AlternateBase, tk.elevated);
    overviewPalette.setColor(QPalette::Mid, tk.border);
    overviewPalette.setColor(QPalette::Highlight, tk.accent);
    c->diffOverview->setPalette(overviewPalette);
    const QColor diffSwatch = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    const QColor diffMarker = dark ? diffSwatch.lighter(155) : diffSwatch.darker(145);
    const QColor currentMarker = tk.accent;
    c->diffOverview->update();

    if (c->legendEqualLabel) {
        c->legendEqualLabel->setText(QStringLiteral("<span style='color:%1;'>■</span> ").arg(tk.textSecondary.name()) + i18n::tr("相同"));
    }
    if (c->legendDiffLabel) {
        c->legendDiffLabel->setText(QStringLiteral("<span style='color:%1;'>■</span> ").arg(diffMarker.name()) + i18n::tr("差异"));
    }
    if (c->legendCurrentLabel) {
        c->legendCurrentLabel->setText(QStringLiteral("<span style='color:%1;'>■</span> ").arg(currentMarker.name()) + i18n::tr("当前差异"));
    }
    if (c->legendBookmarkLabel) {
        const QColor bmColor = apptheme::bookmarkColor(apptheme::isDark());
        c->legendBookmarkLabel->setText(QStringLiteral("<span style='color:%1;'>◆</span> ").arg(bmColor.name()) + i18n::tr("书签"));
    }
    const QFont f = hexFontSizeOverride >= 8 ? apptheme::monoFont(hexFontSizeOverride) : apptheme::monoFont();
    c->leftHexEdit->setFont(f);
    c->rightHexEdit->setFont(f);
    c->leftHexEdit->viewport()->update();
    c->rightHexEdit->viewport()->update();
    c->inspectorBar->applyPreferences();
    if (c->leftReadOnlyButton) {
        workflowux::updateReadOnlyLockButton(c->leftReadOnlyButton, i18n::tr("左侧文件"), c->leftReadOnlyButton->isChecked());
    }
    if (c->rightReadOnlyButton) {
        workflowux::updateReadOnlyLockButton(c->rightReadOnlyButton, i18n::tr("右侧文件"), c->rightReadOnlyButton->isChecked());
    }
}

int recommendedLineBytes(HexViewWidget* leftHex, bool showAscii)
{
    if (!leftHex || !leftHex->viewport()) return 16;
    const int vpWidth = leftHex->viewport()->width();
    if (vpWidth <= 0) return 16;
    const int charW = hexview_detail::hexCellStep(leftHex->font());
    const int bytePitch = hexview_detail::hexBytePitch(charW);
    const int baseFixed = 6 + hexview_detail::hexBookmarkMargin(charW)
        + 8 * charW + hexview_detail::hexAddressGap(charW) + 18;
    for (int candidate : {32, 24, 16}) {
        const int groupGap = hexview_detail::hexGroupGap(candidate, charW);
        const int asciiPart = showAscii ? (hexview_detail::asciiSeparatorGap(charW) + candidate * charW) : 0;
        if (vpWidth >= baseFixed + candidate * bytePitch + groupGap + asciiPart) {
            return candidate;
        }
    }
    return 16;
}

bool parseU64(const QLineEdit* edit, const QString& name, quint64* value, QString* error)
{
    QString raw = edit->text().trimmed();
    int base = 10;
    if (raw.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        raw.remove(0, 2);
        base = 16;
    }
    bool ok = false;
    *value = raw.toULongLong(&ok, base);
    if (!ok) {
        if (error) *error = name + i18n::tr("必须是非负十进制数或 0x 十六进制数。");
        return false;
    }
    return true;
}

quint64 parseOffsetOrZero(const QString& rawInput)
{
    QString raw = rawInput.trimmed();
    int base = 10;
    if (raw.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        raw.remove(0, 2);
        base = 16;
    }
    bool ok = false;
    const quint64 v = raw.toULongLong(&ok, base);
    return ok ? v : 0;
}

bool buildCompareOptions(const Controls& c, bincompare::CompareOptions* options, QString* error)
{
    quint64 value = 0;
    if (!parseU64(c.leftStartEdit, i18n::tr("A 起始位置"), &value, error)) return false;
    options->startOffsetA = value;
    if (!parseU64(c.rightStartEdit, i18n::tr("B 起始位置"), &value, error)) return false;
    options->startOffsetB = value;
    if (!parseU64(c.compareLengthEdit, i18n::tr("比对长度"), &value, error)) return false;
    options->compareLength = value;
    if (!parseU64(c.lineBytesEdit, i18n::tr("每行字节数"), &value, error)) return false;
    if (value == 0 || value > 256) {
        if (error) *error = i18n::tr("每行字节数必须在 1 到 256 之间。");
        return false;
    }
    // Engine I/O block size and difference buffer cap are auto-managed by backend (BC5 zero-config).
    options->bufferSize = static_cast<std::size_t>(64ull * 1024ull * 1024ull);
    options->progressIntervalBytes = static_cast<std::uint64_t>(options->bufferSize);
    options->maxDifferences = 2000u;
    options->stopAfterMaxDifferences = false;
    options->sampleBytes = 64;
    options->buildFullOverview = true;
    return true;
}

void updateProgressLabels(const Controls& c,
                          binaryreport::Status status,
                          const bincompare::CompareOptions& lastOptions,
                          quint64 lastSizeA,
                          quint64 lastSizeB,
                          bool lastMaxDiffReached,
                          qint64 elapsedMs,
                          quint64 totalBytes,
                          quint64 bytesCompared,
                          quint64 differencesFound)
{
    if (totalBytes > 0) {
        const quint64 value = qMin<quint64>(status == binaryreport::Running ? 999 : 1000,
                                            bytesCompared * 1000 / totalBytes);
        c.progressBar->setValue(static_cast<int>(value));
        c.comparedLabel->setText(formatutils::formatBytes(bytesCompared, formatutils::ByteUnitStyle::Short)
                                 + i18n::tr(" / ") + formatutils::formatBytes(totalBytes, formatutils::ByteUnitStyle::Short));
        c.comparedLabel->setToolTip(i18n::tr("已比对 %1 / %2 字节")
                                        .arg(QLocale().toString(bytesCompared),
                                             QLocale().toString(totalBytes)));
    } else {
        c.progressBar->setValue(0);
        c.comparedLabel->setText(formatutils::formatBytes(bytesCompared, formatutils::ByteUnitStyle::Short));
        c.comparedLabel->setToolTip(i18n::tr("已比对 %1 字节").arg(QLocale().toString(bytesCompared)));
    }
    if (status == binaryreport::CompletedEqual || status == binaryreport::CompletedDifferent) {
        c.progressBar->setValue(c.progressBar->maximum());
    }
    const double seconds = qMax(0.001, static_cast<double>(elapsedMs) / 1000.0);
    const double mbPerSecond = (bytesCompared / 1024.0 / 1024.0) / seconds;
    c.speedLabel->setText(QString::number(mbPerSecond, 'f', 2) + i18n::tr(" MB/s"));
    c.diffCountLabel->setText(lastMaxDiffReached && !lastOptions.stopAfterMaxDifferences
                                  ? (QString::number(differencesFound) + QLatin1Char('+'))
                                  : QString::number(differencesFound));
    c.diffCountLabel->setToolTip(
        lastMaxDiffReached && !lastOptions.stopAfterMaxDifferences
            ? i18n::tr("已保留前 %1 处详细差异；左侧概览条已展示全文件 0%–100% 差异分布").arg(differencesFound)
            : i18n::tr("共 %1 处差异段").arg(differencesFound));
    c.elapsedLabel->setText(QString::number(seconds, 'f', 1) + i18n::tr(" s"));
    QString lengthDiffText;
    if (lastOptions.compareLength == 0 && status == binaryreport::Running) {
        const quint64 remainA = lastOptions.startOffsetA <= lastSizeA ? lastSizeA - lastOptions.startOffsetA : 0;
        const quint64 remainB = lastOptions.startOffsetB <= lastSizeB ? lastSizeB - lastOptions.startOffsetB : 0;
        const quint64 shorter = qMin(remainA, remainB);
        const quint64 longer = qMax(remainA, remainB);
        if (longer > shorter) {
            lengthDiffText = i18n::tr("，长度差异 ") + formatutils::formatBytes(longer - shorter, formatutils::ByteUnitStyle::Short)
                + i18n::tr(" 将在完成时标记");
        }
    }
    const int percent = c.progressBar->maximum() > 0 ? c.progressBar->value() * 100 / c.progressBar->maximum() : 0;
    QString fmt;
    switch (status) {
    case binaryreport::Running: fmt = i18n::tr("比较中 %p%"); break;
    case binaryreport::CompletedEqual:
    case binaryreport::CompletedDifferent: fmt = i18n::tr("已完成 %p%"); break;
    case binaryreport::StoppedAtLimit: fmt = i18n::tr("已提前停止 %p%"); break;
    case binaryreport::Canceled: fmt = i18n::tr("已取消 %p%"); break;
    case binaryreport::Failed: fmt = i18n::tr("比较失败 %p%"); break;
    }
    c.progressBar->setFormat(fmt);
    c.progressBar->setToolTip(totalBytes > 0
        ? i18n::tr("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5%6")
              .arg(percent).arg(c.comparedLabel->text(), c.speedLabel->text(),
                                c.diffCountLabel->text(), c.elapsedLabel->text(), lengthDiffText)
        : i18n::tr("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5")
              .arg(percent).arg(formatutils::formatBytes(bytesCompared, formatutils::ByteUnitStyle::Short), c.speedLabel->text(),
                                c.diffCountLabel->text(), c.elapsedLabel->text()));
}

void applyRunningState(Controls* c,
                       const BinaryCompareRunner* runner,
                       bool running,
                       bool hasUnsavedEdits)
{
    const bool leftLocked = c->leftReadOnlyButton && c->leftReadOnlyButton->isChecked();
    const bool rightLocked = c->rightReadOnlyButton && c->rightReadOnlyButton->isChecked();
    c->leftHexEdit->setEditingEnabled(!running && !leftLocked);
    c->rightHexEdit->setEditingEnabled(!running && !rightLocked);
    for (QWidget* w : {static_cast<QWidget*>(c->leftFileEdit), static_cast<QWidget*>(c->rightFileEdit),
                       static_cast<QWidget*>(c->leftFileButton), static_cast<QWidget*>(c->rightFileButton),
                       static_cast<QWidget*>(c->leftReadOnlyButton), static_cast<QWidget*>(c->rightReadOnlyButton),
                       static_cast<QWidget*>(c->leftStartEdit), static_cast<QWidget*>(c->rightStartEdit),
                       static_cast<QWidget*>(c->compareLengthEdit), static_cast<QWidget*>(c->lineBytesEdit),
                       static_cast<QWidget*>(c->showAsciiCheck)}) {
        if (w) w->setEnabled(!running);
    }
    c->differencesOnlyAction->setEnabled(!running && !runner->differences().isEmpty());
    c->saveLeftEditsAction->setEnabled(!running && !leftLocked && c->leftHexEdit->hasEdits());
    c->saveRightEditsAction->setEnabled(!running && !rightLocked && c->rightHexEdit->hasEdits());
    const bool hasLoaded = !runner->lastLeftPath().isEmpty()
        || c->leftHexEdit->hasLoadedFile() || c->rightHexEdit->hasLoadedFile();
    if (c->emptyOverlay) {
        c->emptyOverlay->setVisible(!running && !hasLoaded);
    }
    c->insertByteAction->setEnabled(!running && hasLoaded && (!leftLocked || !rightLocked));
    c->deleteByteAction->setEnabled(!running && hasLoaded && (!leftLocked || !rightLocked));
    c->undoEditAction->setEnabled(!running && (c->leftHexEdit->canUndoEdit() || c->rightHexEdit->canUndoEdit()));
    c->redoEditAction->setEnabled(!running && (c->leftHexEdit->canRedoEdit() || c->rightHexEdit->canRedoEdit()));
    const bool canCopy = !running && c->leftHexEdit->hasLoadedFile() && c->rightHexEdit->hasLoadedFile();
    c->copyLeftToRightAction->setEnabled(canCopy && !rightLocked);
    c->copyRightToLeftAction->setEnabled(canCopy && !leftLocked);
    c->startAction->setEnabled(!running);
    workflowux::bindReloadCancelSlot(c->reloadButton, c->cancelButton, running);
    workflowux::ShellStatus::setMetricVisible(c->speedLabel, running);
    workflowux::ShellStatus::setMetricVisible(c->elapsedLabel, running);
    workflowux::ShellStatus::setMetricVisible(c->comparedLabel, running || hasLoaded);
    workflowux::ShellStatus::setMetricVisible(c->diffCountLabel, running || hasLoaded);
    c->cancelAction->setEnabled(running);
    c->swapAction->setEnabled(!running);
    c->jumpAction->setEnabled(!running && !runner->lastLeftPath().isEmpty());
    const bool hasCurrentResult = !runner->binaryResultStale() && runner->lastReportStatus() != binaryreport::Running;
    c->viewReportAction->setEnabled(!running && hasCurrentResult && !runner->lastLeftPath().isEmpty());
    c->exportAction->setEnabled(!running && hasCurrentResult && !runner->lastLeftPath().isEmpty());
    const bool canSearchSavedFiles = !running && !runner->binaryResultStale()
        && !hasUnsavedEdits && !runner->lastLeftPath().isEmpty();
    const bool hasHit = runner->hasSearchResult() && !runner->searchPattern().isEmpty();
    c->findAction->setEnabled(!running && hasLoaded);
    c->findNextAction->setEnabled(!running && hasHit);
    c->findPreviousAction->setEnabled(!running && hasHit);
    c->replaceAction->setEnabled(!running && hasLoaded);
    c->replaceAllAction->setEnabled(canSearchSavedFiles && hasHit);
    c->searchBar->setBusy(running);
    c->searchBar->setReplaceActionsEnabled(hasHit, running);
    c->toggleBookmarkAction->setEnabled(!running && runner->hasCurrentLogicalOffset());
    c->previousBookmarkAction->setEnabled(!running && !runner->bookmarks().isEmpty());
    c->nextBookmarkAction->setEnabled(!running && !runner->bookmarks().isEmpty());
    c->clearBookmarksAction->setEnabled(!running && !runner->bookmarks().isEmpty());
    const bool hasBoth = !c->leftFileEdit->text().trimmed().isEmpty() && !c->rightFileEdit->text().trimmed().isEmpty();
    const bool hasAny = !c->leftFileEdit->text().trimmed().isEmpty() || !c->rightFileEdit->text().trimmed().isEmpty();
    if (c->exportPatchAction) c->exportPatchAction->setEnabled(!running && hasBoth && !hasUnsavedEdits);
    if (c->applyPatchAction) c->applyPatchAction->setEnabled(!running && hasAny && !hasUnsavedEdits);
    if (c->navBackAction) c->navBackAction->setEnabled(!running && runner->canNavigateBack());
    if (c->navForwardAction) c->navForwardAction->setEnabled(!running && runner->canNavigateForward());
}


QJsonObject buildSessionState(const Controls& c, const BinaryCompareRunner* runner)
{
    BinarySessionState s;
    s.leftPath = c.leftFileEdit->text();
    s.rightPath = c.rightFileEdit->text();
    s.startOffsetA = c.leftStartEdit->text();
    s.startOffsetB = c.rightStartEdit->text();
    s.compareLength = c.compareLengthEdit->text();
    s.lineBytes = c.lineBytesEdit->text();
    s.blockSizeMb = QStringLiteral("64");
    s.maxDifferences = QStringLiteral("2000");
    s.showAllDifferences = false;
    s.stopAtMaxDifferences = false;
    s.bookmarks = runner->bookmarks();
    return s.toJson();
}

void restoreSessionState(Controls* c,
                         BinaryCompareRunner* runner,
                         const QJsonObject& state,
                         bool* autoLineBytes)
{
    const BinarySessionState s = BinarySessionState::fromJson(state);
    c->leftFileEdit->setText(s.leftPath);
    c->rightFileEdit->setText(s.rightPath);
    if (s.hasStartOffsetA) c->leftStartEdit->setText(s.startOffsetA);
    if (s.hasStartOffsetB) c->rightStartEdit->setText(s.startOffsetB);
    if (s.hasCompareLength) c->compareLengthEdit->setText(s.compareLength);
    if (s.hasLineBytes) {
        c->lineBytesEdit->setText(s.lineBytes);
        bool ok = false;
        const int parsed = s.lineBytes.trimmed().toInt(&ok);
        if (autoLineBytes) *autoLineBytes = (!ok || parsed == 16);
    }
    runner->setBookmarks(s.bookmarks);
    runner->setRestoreBookmarks(!s.bookmarks.isEmpty());
}

} // namespace binarywidgets
