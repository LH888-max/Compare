#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binarysession.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "filecomparer.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "responsivecommandbar.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include "settingsstore.h"
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace {

inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

} // namespace

void BinaryComparePage::openPair(const QString& leftPath,
                                 const QString& rightPath,
                                 bool autoCompare)
{
    if (busy()) return;
    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(QStringLiteral("0"));
    rightStartEdit_->setText(QStringLiteral("0"));
    compareLengthEdit_->setText(QStringLiteral("0"));
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    refreshBinary(autoCompare);
}

void BinaryComparePage::previewSingleSide(bool rightSide, const QString& path)
{
    if (busy()) return;
    leftFileEdit_->setText(rightSide ? QString() : path);
    rightFileEdit_->setText(rightSide ? path : QString());
    leftStartEdit_->setText(QStringLiteral("0"));
    rightStartEdit_->setText(QStringLiteral("0"));
    compareLengthEdit_->setText(QStringLiteral("0"));
    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    if (rightSide) {
        leftHexEdit_->clearView();
        rightHexEdit_->setFiles(path, QString(), 0, 0, 0);
    } else {
        leftHexEdit_->setFiles(path, QString(), 0, 0, 0);
        rightHexEdit_->clearView();
    }
    setRunning(false);
}

void BinaryComparePage::openAtOffsets(const QString& leftPath,
                                      const QString& rightPath,
                                      quint64 offsetA,
                                      quint64 offsetB)
{
    if (busy()) return;
    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(QString::number(offsetA));
    rightStartEdit_->setText(QString::number(offsetB));
    compareLengthEdit_->setText(QStringLiteral("0"));
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = bincompare::CompareOptions();
    lastOptions_.startOffsetA = offsetA;
    lastOptions_.startOffsetB = offsetB;
    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    leftHexEdit_->setFiles(leftPath, rightPath, offsetA, offsetB, 0);
    rightHexEdit_->setFiles(rightPath, leftPath, offsetB, offsetA, 0);
    showOffset(0, false, false, 0, 0, 1);
    statusLabel_->setText(text("已从文本差异跳转到二进制偏移：A %1，B %2")
                              .arg(formatHexOffset(offsetA), formatHexOffset(offsetB)));
    setRunning(false);
    emit autoSessionRequested();
}

bool BinaryComparePage::applyCompareSession(const bincompare::CompareSession& session,
                                            const QString& statusText)
{
    if (busy() || hasUnsavedEdits()) {
        QMessageBox::warning(this,
                             text("无法载入会话"),
                             text("请先结束当前二进制任务并保存或放弃字节修改。"));
        return false;
    }
    restoringState_ = true;
    leftFileEdit_->setText(session.leftPath);
    rightFileEdit_->setText(session.rightPath);
    leftStartEdit_->setText(QString::number(session.startOffsetA));
    rightStartEdit_->setText(QString::number(session.startOffsetB));
    compareLengthEdit_->setText(QString::number(session.compareLength));
    lineBytesEdit_->setText(QString::number(session.lineBytes));
    blockSizeEdit_->setText(QString::number(session.blockSizeMb));
    maxDiffEdit_->setText(QString::number(session.maxDifferences));
    showAllDiffCheck_->setChecked(session.showAllDifferences);
    stopAtMaxCheck_->setChecked(session.stopAtMaxDifferences);
    restoringState_ = false;

    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_ = session.bookmarks;
    diffOverview_->setBookmarks(bookmarks_);
    restoreBookmarks_ = true;
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastReportStatus_ = binaryreport::Running;
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    hasCurrentLogicalOffset_ = false;
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    if (!statusText.isEmpty()) {
        statusLabel_->setText(statusText);
    }
    setRunning(false);
    emit autoSessionRequested();
    return true;
}

bool BinaryComparePage::currentCompareSession(bincompare::CompareSession* session) const
{
    if (!session) return false;
    bincompare::CompareOptions options;
    QString error;
    if (!buildCompareOptions(&options, &error)) return false;

    const QString lPath = leftFileEdit_->text().trimmed();
    const QString rPath = rightFileEdit_->text().trimmed();
    if (lPath.isEmpty() || rPath.isEmpty()) return false;

    quint64 maxDiffs = 0;
    if (!parseU64(maxDiffEdit_, text("最大差异段"), &maxDiffs, &error) || maxDiffs == 0) {
        return false;
    }

    bincompare::CompareSession current;
    current.leftPath = lPath;
    current.rightPath = rPath;
    current.startOffsetA = options.startOffsetA;
    current.startOffsetB = options.startOffsetB;
    current.compareLength = options.compareLength;
    current.lineBytes = lineBytesEdit_->text().trimmed().toInt();
    current.blockSizeMb = blockSizeEdit_->text().trimmed().toInt();
    current.maxDifferences = maxDiffs;
    current.showAllDifferences = showAllDiffCheck_->isChecked();
    current.stopAtMaxDifferences = stopAtMaxCheck_->isChecked();
    current.bookmarks = bookmarks_;
    *session = current;
    return true;
}

QJsonObject BinaryComparePage::sessionState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("binaryLeftPath"), leftFileEdit_->text());
    state.insert(QStringLiteral("binaryRightPath"), rightFileEdit_->text());
    state.insert(QStringLiteral("binaryStartOffsetA"), leftStartEdit_->text());
    state.insert(QStringLiteral("binaryStartOffsetB"), rightStartEdit_->text());
    state.insert(QStringLiteral("binaryCompareLength"), compareLengthEdit_->text());
    state.insert(QStringLiteral("binaryLineBytes"), lineBytesEdit_->text());
    state.insert(QStringLiteral("binaryBlockSizeMb"), blockSizeEdit_->text());
    state.insert(QStringLiteral("maxDifferences"), maxDiffEdit_->text());
    state.insert(QStringLiteral("showAllDifferences"), showAllDiffCheck_->isChecked());
    state.insert(QStringLiteral("stopAtMaxDifferences"), stopAtMaxCheck_->isChecked());
    QJsonArray bookmarks;
    for (quint64 bookmark : bookmarks_) {
        bookmarks.append(QString::number(bookmark));
    }
    state.insert(QStringLiteral("binaryBookmarks"), bookmarks);
    return state;
}

bool BinaryComparePage::restoreState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(error);
    restoringState_ = true;
    leftFileEdit_->setText(state.value(QStringLiteral("binaryLeftPath")).toString());
    rightFileEdit_->setText(state.value(QStringLiteral("binaryRightPath")).toString());
    if (state.contains(QStringLiteral("binaryStartOffsetA"))) {
        leftStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetA")).toString());
    }
    if (state.contains(QStringLiteral("binaryStartOffsetB"))) {
        rightStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetB")).toString());
    }
    if (state.contains(QStringLiteral("binaryCompareLength"))) {
        compareLengthEdit_->setText(state.value(QStringLiteral("binaryCompareLength")).toString());
    }
    if (state.contains(QStringLiteral("binaryLineBytes"))) {
        lineBytesEdit_->setText(state.value(QStringLiteral("binaryLineBytes")).toString());
    }
    if (state.contains(QStringLiteral("binaryBlockSizeMb"))) {
        blockSizeEdit_->setText(state.value(QStringLiteral("binaryBlockSizeMb")).toString());
    }
    if (state.contains(QStringLiteral("maxDifferences"))) {
        maxDiffEdit_->setText(state.value(QStringLiteral("maxDifferences")).toString());
    }
    if (state.contains(QStringLiteral("showAllDifferences"))) {
        showAllDiffCheck_->setChecked(state.value(QStringLiteral("showAllDifferences")).toBool());
    }
    if (state.contains(QStringLiteral("stopAtMaxDifferences"))) {
        stopAtMaxCheck_->setChecked(state.value(QStringLiteral("stopAtMaxDifferences")).toBool());
    }
    bookmarks_.clear();
    for (const QJsonValue& bookmark : state.value(QStringLiteral("binaryBookmarks")).toArray()) {
        bookmarks_.append(bookmark.toString().toULongLong());
    }
    std::sort(bookmarks_.begin(), bookmarks_.end());
    bookmarks_.erase(std::unique(bookmarks_.begin(), bookmarks_.end()), bookmarks_.end());
    diffOverview_->setBookmarks(bookmarks_);
    restoreBookmarks_ = !bookmarks_.isEmpty();
    restoringState_ = false;
    setRunning(false);
    return true;
}

bool BinaryComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("当前任务正在运行，请等待完成或取消后再拖放。"));
    return true;
}

void BinaryComparePage::setDropStatus(const QString& message)
{
    if (statusLabel_) {
        statusLabel_->setText(message);
    }
}

std::optional<bool> BinaryComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {leftPathPane_, leftFileEdit_, leftHexEdit_},
        {rightPathPane_, rightFileEdit_, rightHexEdit_});
}

bool BinaryComparePage::handleDropPaths(const QStringList& paths,
                                        QWidget* target,
                                        const QPointF& position,
                                        std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    std::optional<bool> side = forcedSide;
    if (!side) {
        const auto globalPos = (target && position.x() >= 0 && position.y() >= 0)
            ? std::optional<QPoint>(target->mapToGlobal(position.toPoint()))
            : std::nullopt;
        if (globalPos) {
            side = dropSide(*globalPos);
        }
        if (!side && target) {
            QWidget* cur = target;
            while (cur && cur != this) {
                const QVariant prop = cur->property("binaryInputSide");
                if (prop.isValid()) {
                    const auto bs = static_cast<bincompare::BinaryInputSide>(prop.toInt());
                    if (bs == bincompare::BinaryInputSide::Right) { side = true; break; }
                    if (bs == bincompare::BinaryInputSide::Left) { side = false; break; }
                }
                const QString name = cur->objectName();
                if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) { side = true; break; }
                if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) { side = false; break; }
                cur = cur->parentWidget();
            }
        }
    }
    dropFiles(paths, side);
    return true;
}

void BinaryComparePage::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onInputsChanged) {
        connect(this, &BinaryComparePage::inputsChanged, receiver, [onInputsChanged]() {
            onInputsChanged();
        });
    }
    if (onBusyChanged) {
        connect(this, &BinaryComparePage::busyChanged, receiver, [onBusyChanged]() {
            onBusyChanged();
        });
    }
    if (onDirtyChanged) {
        connect(this, &BinaryComparePage::dirtyChanged, receiver, [onDirtyChanged](bool) {
            onDirtyChanged();
        });
    }
}

void BinaryComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop() || paths.isEmpty()) return;
    if (paths.size() == 1) {
        const bool rightSide = side.value_or(false);
        const bincompare::BinaryDropRequest req = {
            paths,
            rightSide ? bincompare::BinaryInputSide::Right : bincompare::BinaryInputSide::Left,
            false,
            !leftFileEdit_->text().trimmed().isEmpty(),
            !rightFileEdit_->text().trimmed().isEmpty()
        };
        const bincompare::BinaryDropDecision dec = bincompare::decideBinaryDrop(req);
        if (!dec.accepted) {
            setDropStatus(dec.error);
            return;
        }
        HexViewWidget* sideHex = rightSide ? rightHexEdit_ : leftHexEdit_;
        if (sideHex && sideHex->hasEdits()
            && QMessageBox::question(
                   this,
                   text("放弃未保存字节修改"),
                   text("当前%1文件包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？")
                       .arg(rightSide ? text("右侧") : text("左侧")),
                   QMessageBox::Yes | QMessageBox::No,
                   QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        (rightSide ? rightFileEdit_ : leftFileEdit_)->setText(paths.constFirst());
        refreshBinary(true);
        return;
    }

    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        setDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }
    if (first.isDir() || second.isDir()) {
        setDropStatus(text("二进制比较仅支持拖放本地文件。"));
        return;
    }
    if (hasUnsavedEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前二进制视图包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    leftFileEdit_->setText(paths.at(0));
    rightFileEdit_->setText(paths.at(1));
    refreshBinary(true);
}

void BinaryComparePage::setStatusMessage(const QString& message)
{
    if (statusLabel_) {
        statusLabel_->setText(message);
    }
}

void BinaryComparePage::focusLeftPath()
{
    leftFileEdit_->setFocus(Qt::ShortcutFocusReason);
    leftFileEdit_->selectAll();
}

QString BinaryComparePage::leftPath() const
{
    return leftFileEdit_->text().trimmed();
}

QString BinaryComparePage::rightPath() const
{
    return rightFileEdit_->text().trimmed();
}

void BinaryComparePage::browseLeftFile()
{
    if (leftHexEdit_->hasEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前左侧文件包含未保存的字节修改，更换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文件 A"));
    if (!path.isEmpty()) {
        leftFileEdit_->setText(path);
        refreshBinary(true);
    }
}

void BinaryComparePage::browseRightFile()
{
    if (rightHexEdit_->hasEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前右侧文件包含未保存的字节修改，更换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文件 B"));
    if (!path.isEmpty()) {
        rightFileEdit_->setText(path);
        refreshBinary(true);
    }
}
