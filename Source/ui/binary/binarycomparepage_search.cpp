#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binaryreportdialog.h"
#include "diffoverviewwidget.h"
#include "filereplacer.h"
#include "filesearcher.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "printbus.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <limits>

namespace {
inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}
} // namespace

void BinaryComparePage::openFindBar(bool showReplace)
{
    if (busy()) return;
    searchBar_->setTargetLeft(activeHexView() != rightHexEdit_);
    searchBar_->open(showReplace);
}

void BinaryComparePage::findNext()
{
    if (searchPattern_.isEmpty() || !hasSearchResult_) {
        if (!searchBar_->patternText().trimmed().isEmpty()) {
            beginSearch(false, false);
        } else {
            openFindBar(false);
        }
        return;
    }
    beginSearch(true, false);
}

void BinaryComparePage::findPrevious()
{
    if (searchPattern_.isEmpty() || !hasSearchResult_) {
        if (!searchBar_->patternText().trimmed().isEmpty()) {
            beginSearch(false, true);
        } else {
            openFindBar(false);
        }
        return;
    }
    beginSearch(true, true);
}

void BinaryComparePage::beginSearch(bool repeat, bool backwards)
{
    if (busy()) return;
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        searchBar_->setStatusMessage(text("请先完成一次比对后再搜索"), true);
        statusLabel_->setText(text("请先完成一次比对，再搜索指定范围。"));
        return;
    }

    HexViewWidget* targetView = (repeat ? searchTargetLeft_ : searchBar_->targetLeft())
        ? leftHexEdit_ : rightHexEdit_;
    if (!repeat) {
        const QString input = searchBar_->patternText();
        searchTargetLeft_ = searchBar_->targetLeft();
        targetView = searchTargetLeft_ ? leftHexEdit_ : rightHexEdit_;
        QByteArray pattern;
        QByteArray mask;
        QString error;
        if (searchBar_->isHexFormat()) {
            if (!HexSearchBar::parseHexSearchPattern(input, &pattern, &mask, &error)) {
                searchBar_->setStatusMessage(error, true);
                return;
            }
        } else {
            pattern = input.toUtf8();
            if (pattern.isEmpty()) {
                searchBar_->setStatusMessage(text("搜索文本不能为空"), true);
                return;
            }
        }
        if (pattern.size() > 1024 * 1024) {
            searchBar_->setStatusMessage(text("单次搜索内容不能超过 1 MB"), true);
            return;
        }
        const QString targetPath = searchTargetLeft_ ? lastLeftPath_ : lastRightPath_;
        const quint64 baseOffset = searchTargetLeft_ ? lastOptions_.startOffsetA : lastOptions_.startOffsetB;
        const quint64 fileSize = (targetView && targetView->hasEdits())
            ? targetView->logicalFileSize()
            : (QFileInfo(targetPath).size() >= 0 ? static_cast<quint64>(QFileInfo(targetPath).size()) : 0);
        if ((!targetView || !targetView->hasEdits()) && QFileInfo(targetPath).size() < 0) {
            searchBar_->setStatusMessage(text("文件不存在或起始偏移超出范围"), true);
            return;
        }
        if (fileSize < baseOffset) {
            searchBar_->setStatusMessage(text("文件不存在或起始偏移超出范围"), true);
            return;
        }
        const quint64 available = fileSize - baseOffset;
        const quint64 endOffset = lastOptions_.compareLength == 0
            ? fileSize
            : baseOffset + qMin(lastOptions_.compareLength, available);

        const bool sameQuery = hasSearchResult_
            && searchPattern_ == pattern
            && searchMask_ == mask
            && searchPath_ == targetPath
            && searchBaseOffset_ == baseOffset
            && searchEndOffset_ == endOffset;
        if (sameQuery) {
            repeat = true;
        } else {
            searchPattern_ = pattern;
            searchMask_ = mask;
            searchDescription_ = input;
            searchPath_ = targetPath;
            searchBaseOffset_ = baseOffset;
            searchEndOffset_ = endOffset;
            hasSearchResult_ = false;
        }
    } else if (searchPattern_.isEmpty() || !hasSearchResult_) {
        return;
    }

    std::shared_ptr<QTemporaryDir> tempSnapDir;
    QString effectiveSearchPath = searchPath_;
    if (targetView && targetView->hasEdits()) {
        const bool reuseSnap = searchSnapDir_ && searchSnapDir_->isValid()
            && searchSnapLeft_ == searchTargetLeft_
            && !searchSnapPath_.isEmpty()
            && QFileInfo::exists(searchSnapPath_);
        if (!reuseSnap) {
            auto freshDir = std::make_shared<QTemporaryDir>();
            if (!freshDir->isValid()) {
                searchBar_->setStatusMessage(text("无法创建临时目录以搜索未保存修改"), true);
                return;
            }
            const QString snapPath = freshDir->filePath(QStringLiteral("search_edited.bin"));
            QString snapErr;
            if (!targetView->writeSnapshot(snapPath, &snapErr)) {
                searchBar_->setStatusMessage(snapErr.isEmpty() ? text("准备未保存搜索内容失败") : snapErr, true);
                return;
            }
            searchSnapDir_ = freshDir;
            searchSnapPath_ = snapPath;
            searchSnapLeft_ = searchTargetLeft_;
        }
        tempSnapDir = searchSnapDir_;
        effectiveSearchPath = searchSnapPath_;
        const quint64 snapSize = static_cast<quint64>(QFileInfo(effectiveSearchPath).size());
        const quint64 available = snapSize >= searchBaseOffset_ ? (snapSize - searchBaseOffset_) : 0;
        searchEndOffset_ = lastOptions_.compareLength == 0
            ? snapSize
            : searchBaseOffset_ + qMin(lastOptions_.compareLength, available);
    }

    quint64 startOffset = searchBaseOffset_;
    quint64 endOffset = searchEndOffset_;
    if (repeat) {
        if (backwards) {
            if (lastSearchOffset_ <= searchBaseOffset_) {
                searchBar_->setStatusMessage(text("已到范围开头"));
                statusLabel_->setText(text("已到搜索范围开头，没有更早的匹配。"));
                setRunning(false);
                return;
            }
            const quint64 overlap = static_cast<quint64>(searchPattern_.size() - 1);
            const quint64 candidateEnd = lastSearchOffset_ > (std::numeric_limits<quint64>::max)() - overlap
                ? (std::numeric_limits<quint64>::max)()
                : lastSearchOffset_ + overlap;
            endOffset = qMin(searchEndOffset_, candidateEnd);
        } else {
            if (lastSearchOffset_ == (std::numeric_limits<quint64>::max)()
                || lastSearchOffset_ + 1 >= searchEndOffset_) {
                searchBar_->setStatusMessage(text("已到范围末尾"));
                statusLabel_->setText(text("已到搜索范围末尾，没有更晚的匹配。"));
                setRunning(false);
                return;
            }
            startOffset = lastSearchOffset_ + 1;
        }
    }

    progressBar_->setValue(0);
    searchBar_->setStatusMessage(text("搜索中..."));
    statusLabel_->setText((backwards ? text("正在反向搜索") : text("正在搜索"))
                          + (searchTargetLeft_ ? text("左侧 A：") : text("右侧 B："))
                          + searchDescription_);

    auto resultBox = std::make_shared<binsearch::SearchResult>();
    const QString path = effectiveSearchPath;
    const QByteArray pattern = searchPattern_;
    const QByteArray mask = searchMask_;
    const bool targetLeft = searchTargetLeft_;
    searchTaskHost_->start(
        [path, tempSnapDir, pattern, mask, startOffset, endOffset, backwards, targetLeft, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            const binsearch::CancelCallback cancel = [&canceled]() {
                return canceled.load(std::memory_order_acquire);
            };
            const binsearch::ProgressCallback progress = [backwards, targetLeft, &report](
                                                             quint64 totalBytes,
                                                             quint64 bytesScanned) {
                const int pct = totalBytes == 0 ? 0
                    : static_cast<int>(qMin<quint64>(1000, bytesScanned * 1000 / totalBytes));
                report(pct, 1000,
                       (backwards ? text("正在反向搜索") : text("正在搜索"))
                           + (targetLeft ? text("左侧 A，已扫描 ") : text("右侧 B，已扫描 "))
                           + formatBytes(bytesScanned) + text(" / ") + formatBytes(totalBytes));
            };
            *resultBox = backwards
                ? binsearch::searchFileBackwardMasked(path, pattern, mask,
                                                      startOffset, endOffset,
                                                      8ll * 1024ll * 1024ll,
                                                      cancel, progress)
                : binsearch::searchFileMasked(path, pattern, mask,
                                              startOffset, endOffset,
                                              8ll * 1024ll * 1024ll,
                                              cancel, progress);
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [this, repeat, backwards, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                searchBar_->setStatusMessage(text("已取消"));
                statusLabel_->setText(text("搜索已取消，已扫描 ") + formatBytes(resultBox->bytesScanned));
            } else if (!out.ok || !resultBox->ok) {
                hasSearchResult_ = false;
                searchBar_->setStatusMessage(text("搜索失败"), true);
                statusLabel_->setText(text("搜索失败：") + out.error);
            } else {
                progressBar_->setValue(progressBar_->maximum());
                if (resultBox->found || !repeat) {
                    hasSearchResult_ = resultBox->found;
                }
                if (resultBox->found) {
                    lastSearchOffset_ = resultBox->offset;
                    const quint64 logicalOffset = resultBox->offset - searchBaseOffset_;
                    showOffset(logicalOffset,
                               searchTargetLeft_, !searchTargetLeft_,
                               resultBox->offset, static_cast<quint64>(searchPattern_.size()));
                    const QString hitMsg = (searchTargetLeft_ ? text("A ") : text("B "))
                        + formatHexOffset(resultBox->offset);
                    searchBar_->setStatusMessage(text("命中 ") + hitMsg);
                    statusLabel_->setText(text("搜索命中：") + hitMsg
                                          + text("，逻辑偏移 ") + formatHexOffset(logicalOffset));
                } else {
                    const QString missMsg = repeat
                        ? (backwards ? text("已到搜索范围开头，没有更早的匹配。") : text("已到搜索范围末尾，没有更晚的匹配。"))
                        : text("搜索完成：指定范围内没有找到匹配内容。");
                    searchBar_->setStatusMessage(repeat ? text("无更多匹配") : text("未找到"), !repeat);
                    statusLabel_->setText(missMsg);
                }
            }
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void BinaryComparePage::replaceSearchResult()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty() || busy()) return;
    HexViewWidget* view = searchTargetLeft_ ? leftHexEdit_ : rightHexEdit_;
    QByteArray replacement;
    QString error;
    const QString rawReplacement = searchBar_->replacementText();
    if (searchBar_->isHexFormat()) {
        if (!HexSearchBar::parseHexPattern(rawReplacement, &replacement, &error)) {
            searchBar_->setStatusMessage(error, true);
            return;
        }
        if (replacement.size() != searchPattern_.size()) {
            searchBar_->setStatusMessage(text("十六进制替换当前仅支持等长字节"), true);
            return;
        }
    } else {
        replacement = rawReplacement.toUtf8();
        if (replacement.isEmpty()) {
            searchBar_->setStatusMessage(text("替换文本不能为空（如需删除请使用全部替换）"), true);
            return;
        }
    }
    const quint64 logicalOffset = lastSearchOffset_ - searchBaseOffset_;
    const bool ok = (replacement.size() == searchPattern_.size())
        ? view->replaceBytes(logicalOffset, replacement)
        : view->replaceRange(logicalOffset, static_cast<quint64>(searchPattern_.size()), replacement);
    if (!ok) {
        searchBar_->setStatusMessage(text("匹配范围已失效，请重新搜索"), true);
        hasSearchResult_ = false;
        setRunning(false);
        return;
    }
    view->setSearchRange(0, 0);
    hasSearchResult_ = false;
    searchBar_->setStatusMessage(text("已替换当前匹配"));
    setRunning(false);
}

void BinaryComparePage::replaceAllSearch()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty() || busy()) {
        openFindBar(true);
        return;
    }
    if (hasUnsavedEdits()) {
        searchBar_->setStatusMessage(text("请先保存或撤销两侧字节修改"), true);
        return;
    }
    const QString input = searchBar_->replacementText();
    QByteArray replacement;
    QString error;
    if (searchBar_->isHexFormat()) {
        if (!input.trimmed().isEmpty()
                && !HexSearchBar::parseHexPattern(input, &replacement, &error)) {
            searchBar_->setStatusMessage(error, true);
            return;
        }
    } else {
        replacement = input.toUtf8();
    }
    const QString sideName = searchTargetLeft_ ? text("左侧 A") : text("右侧 B");
    if (QMessageBox::question(this,
                              text("确认全部替换"),
                              text("将在%1的当前比较范围内查找全部非重叠匹配并保存修改；"
                                   "替换内容可以改变文件长度。"
                                   "此操作不进入编辑撤销栈；取消或失败不会修改原文件。是否继续？")
                                  .arg(sideName),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    progressBar_->setValue(0);
    statusLabel_->setText(text("正在全部替换 ") + sideName + text("..."));
    hasSearchResult_ = false;
    recompareAfterReplace_ = false;
    auto resultBox = std::make_shared<binreplace::ReplaceResult>();
    const QString path = searchPath_;
    const QByteArray pattern = searchPattern_;
    const QByteArray mask = searchMask_;
    const quint64 baseOffset = searchBaseOffset_;
    const quint64 endOffset = searchEndOffset_;
    replaceTaskHost_->start(
        [path, pattern, mask, replacement, baseOffset, endOffset, sideName, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = binreplace::replaceMasked(
                path, pattern, mask, replacement, baseOffset, endOffset,
                8ll * 1024ll * 1024ll,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [sideName, &report](quint64 totalBytes, quint64 bytesProcessed, quint64 replacements) {
                    const int pct = totalBytes == 0 ? 0
                        : static_cast<int>(qMin<quint64>(1000, bytesProcessed * 1000 / totalBytes));
                    report(pct, 1000,
                           text("正在全部替换 ") + sideName + text("：")
                               + formatBytes(bytesProcessed) + text(" / ")
                               + formatBytes(totalBytes) + text("，已替换 ")
                               + QString::number(replacements) + text(" 处"));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [this, sideName, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                statusLabel_->setText(text("全部替换已取消，原文件未修改；已处理 ")
                                      + formatBytes(resultBox->bytesProcessed));
            } else if (!out.ok || !resultBox->ok) {
                statusLabel_->setText(text("全部替换失败，原文件未修改：") + out.error);
            } else {
                progressBar_->setValue(progressBar_->maximum());
                if (resultBox->replacements == 0) {
                    statusLabel_->setText(sideName + text("没有找到可替换的匹配，原文件未修改。"));
                } else {
                    statusLabel_->setText(sideName + text("已替换 ")
                                          + QString::number(resultBox->replacements)
                                          + text(" 处，正在重新比对。"));
                    recompareAfterReplace_ = true;
                }
            }
            setRunning(false);
            if (recompareAfterReplace_) {
                recompareAfterReplace_ = false;
                startCompare();
            }
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}
