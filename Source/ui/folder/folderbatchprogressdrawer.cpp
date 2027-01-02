#include "folderbatchprogressdrawer.h"

#include "apptheme.h"
#include "formatutils.h"
#include "i18n.h"
#include "smoothscroll.h"
#include "workflowux.h"

#include <QAbstractItemView>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

FolderBatchProgressDrawer::FolderBatchProgressDrawer(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("folderBatchProgressDrawer"));
    setProperty("unifiedGroup", true);
    setFrameShape(QFrame::NoFrame);
    setVisible(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 8, 12, 8);
    root->setSpacing(6);

    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(8);

    titleLabel_ = new QLabel(i18n::tr("批量文件操作进度"), this);
    titleLabel_->setObjectName(QStringLiteral("batchDrawerTitleLabel"));
    QFont tf = titleLabel_->font();
    tf.setWeight(QFont::DemiBold);
    titleLabel_->setFont(tf);
    headerRow->addWidget(titleLabel_);

    metricsLabel_ = new QLabel(this);
    metricsLabel_->setObjectName(QStringLiteral("batchDrawerMetricsLabel"));
    metricsLabel_->setProperty("role", QStringLiteral("mutedHint"));
    headerRow->addWidget(metricsLabel_, 1);

    pauseBtn_ = new QPushButton(i18n::tr("暂停"), this);
    pauseBtn_->setObjectName(QStringLiteral("batchDrawerPauseButton"));
    pauseBtn_->setProperty("compactAction", true);
    connect(pauseBtn_, &QPushButton::clicked, this, &FolderBatchProgressDrawer::pauseRequested);
    headerRow->addWidget(pauseBtn_);

    cancelBtn_ = new QPushButton(i18n::tr("取消"), this);
    cancelBtn_->setObjectName(QStringLiteral("batchDrawerCancelButton"));
    cancelBtn_->setProperty("compactAction", true);
    connect(cancelBtn_, &QPushButton::clicked, this, &FolderBatchProgressDrawer::cancelRequested);
    headerRow->addWidget(cancelBtn_);

    closeBtn_ = new QToolButton(this);
    closeBtn_->setObjectName(QStringLiteral("batchDrawerCloseButton"));
    closeBtn_->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeBtn_->setIconSize(QSize(12, 12));
    closeBtn_->setFixedSize(22, 22);
    closeBtn_->setToolTip(i18n::tr("收起批量操作进度抽屉"));
    closeBtn_->setAutoRaise(true);
    connect(closeBtn_, &QToolButton::clicked, this, [this]() {
        if (!running_) setVisible(false);
    });
    headerRow->addWidget(closeBtn_);
    root->addLayout(headerRow);

    auto* barsGrid = new QGridLayout();
    barsGrid->setContentsMargins(0, 0, 0, 0);
    barsGrid->setHorizontalSpacing(10);
    barsGrid->setVerticalSpacing(4);

    auto* overallTag = new QLabel(i18n::tr("总进度"), this);
    overallTag->setProperty("role", QStringLiteral("mutedHint"));
    overallBar_ = new QProgressBar(this);
    overallBar_->setObjectName(QStringLiteral("batchOverallProgressBar"));
    overallBar_->setRange(0, 1000);
    overallBar_->setValue(0);
    overallBar_->setTextVisible(false);
    overallLabel_ = new QLabel(this);
    overallLabel_->setObjectName(QStringLiteral("batchOverallProgressLabel"));
    overallLabel_->setProperty("role", QStringLiteral("mutedHint"));
    overallLabel_->setMinimumWidth(190);
    barsGrid->addWidget(overallTag, 0, 0);
    barsGrid->addWidget(overallBar_, 0, 1);
    barsGrid->addWidget(overallLabel_, 0, 2);

    auto* fileTag = new QLabel(i18n::tr("当前文件"), this);
    fileTag->setProperty("role", QStringLiteral("mutedHint"));
    currentFileBar_ = new QProgressBar(this);
    currentFileBar_->setObjectName(QStringLiteral("batchCurrentFileProgressBar"));
    currentFileBar_->setRange(0, 1000);
    currentFileBar_->setValue(0);
    currentFileBar_->setTextVisible(false);
    currentFileLabel_ = new QLabel(this);
    currentFileLabel_->setObjectName(QStringLiteral("batchCurrentFileProgressLabel"));
    currentFileLabel_->setProperty("role", QStringLiteral("mutedHint"));
    currentFileLabel_->setMinimumWidth(190);
    barsGrid->addWidget(fileTag, 1, 0);
    barsGrid->addWidget(currentFileBar_, 1, 1);
    barsGrid->addWidget(currentFileLabel_, 1, 2);
    barsGrid->setColumnStretch(1, 1);
    root->addLayout(barsGrid);

    issuesContainer_ = new QWidget(this);
    issuesContainer_->setObjectName(QStringLiteral("batchIssuesContainer"));
    issuesContainer_->setVisible(false);
    auto* issuesLay = new QVBoxLayout(issuesContainer_);
    issuesLay->setContentsMargins(0, 4, 0, 0);
    issuesLay->setSpacing(6);

    auto* issueBar = new QHBoxLayout();
    issueBar->setContentsMargins(0, 0, 0, 0);
    issueBar->setSpacing(8);
    auto* issueTitle = new QLabel(i18n::tr("已跳过 / 失败文件列表"), issuesContainer_);
    issueTitle->setProperty("role", QStringLiteral("mutedHint"));
    issueBar->addWidget(issueTitle, 1);

    retrySelectedBtn_ = new QPushButton(i18n::tr("重试选中项"), issuesContainer_);
    retrySelectedBtn_->setObjectName(QStringLiteral("batchRetrySelectedButton"));
    retrySelectedBtn_->setProperty("compactAction", true);
    retrySelectedBtn_->setEnabled(false);
    connect(retrySelectedBtn_, &QPushButton::clicked, this, [this]() { triggerRetry(true); });
    issueBar->addWidget(retrySelectedBtn_);

    retryAllBtn_ = new QPushButton(i18n::tr("一键重试全部"), issuesContainer_);
    retryAllBtn_->setObjectName(QStringLiteral("batchRetryAllButton"));
    retryAllBtn_->setProperty("primaryAction", true);
    retryAllBtn_->setProperty("compactAction", true);
    connect(retryAllBtn_, &QPushButton::clicked, this, [this]() { triggerRetry(false); });
    issueBar->addWidget(retryAllBtn_);
    issuesLay->addLayout(issueBar);

    issuesModel_ = new QStandardItemModel(0, 4, issuesContainer_);
    issuesModel_->setHorizontalHeaderLabels({
        i18n::tr("操作"),
        i18n::tr("文件"),
        i18n::tr("状态"),
        i18n::tr("原因")
    });
    issuesTable_ = new QTableView(issuesContainer_);
    issuesTable_->setObjectName(QStringLiteral("batchIssuesTable"));
    issuesTable_->setModel(issuesModel_);
    issuesTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    issuesTable_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    issuesTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    issuesTable_->setAlternatingRowColors(true);
    issuesTable_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    issuesTable_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    issuesTable_->verticalHeader()->setVisible(false);
    issuesTable_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    issuesTable_->verticalHeader()->setDefaultSectionSize(24);
    issuesTable_->horizontalHeader()->setHighlightSections(false);
    issuesTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    issuesTable_->setColumnWidth(0, 68);
    issuesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    issuesTable_->setColumnWidth(1, 220);
    issuesTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    issuesTable_->setColumnWidth(2, 68);
    issuesTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    issuesTable_->setMaximumHeight(136);
    smoothscroll::install(issuesTable_);
    connect(issuesTable_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &FolderBatchProgressDrawer::updateIssueButtons);
    issuesLay->addWidget(issuesTable_);

    root->addWidget(issuesContainer_);
}

void FolderBatchProgressDrawer::beginBatch(const folderoperation::Plan& plan)
{
    lastPlan_ = plan;
    issues_.clear();
    issuesModel_->removeRows(0, issuesModel_->rowCount());
    issuesContainer_->setVisible(false);
    running_ = true;
    paused_ = false;
    timer_.restart();
    pausedMsTotal_ = 0;
    pauseStartedMs_ = -1;
    lastSampleMs_ = 0;
    lastSampleBytes_ = 0;
    smoothedBytesPerSec_ = 0.0;

    titleLabel_->setText(i18n::tr("正在执行批量文件操作"));
    metricsLabel_->setText(i18n::tr("正在计算速率与剩余时间..."));
    overallBar_->setRange(0, 1000);
    overallBar_->setValue(0);
    overallLabel_->setText(i18n::tr("0 / %1 项").arg(plan.operations.size()));
    currentFileBar_->setRange(0, 1000);
    currentFileBar_->setValue(0);
    currentFileLabel_->setText(i18n::tr("准备中..."));
    pauseBtn_->setVisible(true);
    pauseBtn_->setEnabled(true);
    pauseBtn_->setText(i18n::tr("暂停"));
    cancelBtn_->setVisible(true);
    cancelBtn_->setEnabled(true);
    closeBtn_->setEnabled(false);
    setVisible(true);
}

void FolderBatchProgressDrawer::updateProgress(const folderoperation::Progress& progress)
{
    if (!running_) return;

    const quint64 overallVal = progress.bytesTotal == 0
        ? (progress.operationsTotal == 0 ? 0 : progress.operationsCompleted * 1000 / progress.operationsTotal)
        : qMin<quint64>(1000, progress.bytesCompleted * 1000 / progress.bytesTotal);
    overallBar_->setValue(static_cast<int>(overallVal));
    overallLabel_->setText(
        i18n::tr("%1 / %2 项 · %3 / %4")
            .arg(progress.operationsCompleted)
            .arg(progress.operationsTotal)
            .arg(formatutils::formatBytes(static_cast<qint64>(progress.bytesCompleted), formatutils::ByteUnitStyle::Short),
                 formatutils::formatBytes(static_cast<qint64>(progress.bytesTotal), formatutils::ByteUnitStyle::Short)));

    const quint64 fileVal = progress.currentFileBytesTotal == 0
        ? (progress.operationsCompleted > 0 ? 1000 : 0)
        : qMin<quint64>(1000, progress.currentFileBytesCompleted * 1000 / progress.currentFileBytesTotal);
    currentFileBar_->setValue(static_cast<int>(fileVal));
    const QString shortFile = workflowux::elidePathMiddle(
        progress.currentPath, currentFileLabel_->fontMetrics(), 160);
    if (progress.currentFileBytesTotal > 0) {
        currentFileLabel_->setText(
            i18n::tr("%1：%2（%3 / %4）")
                .arg(progress.currentAction,
                     shortFile,
                     formatutils::formatBytes(static_cast<qint64>(progress.currentFileBytesCompleted), formatutils::ByteUnitStyle::Short),
                     formatutils::formatBytes(static_cast<qint64>(progress.currentFileBytesTotal), formatutils::ByteUnitStyle::Short)));
    } else if (!progress.currentPath.isEmpty()) {
        currentFileLabel_->setText(i18n::tr("%1：%2").arg(progress.currentAction, shortFile));
    }

    const qint64 rawElapsed = timer_.elapsed();
    const qint64 activePauseMs = (paused_ && pauseStartedMs_ >= 0) ? qMax<qint64>(0, rawElapsed - pauseStartedMs_) : 0;
    const qint64 elapsedMs = qMax<qint64>(1, rawElapsed - pausedMsTotal_ - activePauseMs);
    const qint64 dtMs = elapsedMs - lastSampleMs_;
    if (dtMs >= 120 && progress.bytesCompleted >= lastSampleBytes_) {
        const double instRate = static_cast<double>(progress.bytesCompleted - lastSampleBytes_)
            * 1000.0 / static_cast<double>(dtMs);
        if (instRate > 0.0) {
            smoothedBytesPerSec_ = smoothedBytesPerSec_ <= 0.0
                ? instRate
                : (0.35 * instRate + 0.65 * smoothedBytesPerSec_);
        }
        lastSampleMs_ = elapsedMs;
        lastSampleBytes_ = progress.bytesCompleted;
    }

    const double avgBytesPerSec = static_cast<double>(progress.bytesCompleted) * 1000.0
        / static_cast<double>(elapsedMs);
    const double effRate = smoothedBytesPerSec_ > 0.0 ? smoothedBytesPerSec_ : avgBytesPerSec;
    QString rateText = effRate > 0.0
        ? (formatutils::formatBytes(static_cast<qint64>(std::llround(effRate)), formatutils::ByteUnitStyle::Short)
           + QStringLiteral("/s"))
        : i18n::tr("计算中");

    QString etaText = i18n::tr("计算中");
    if (progress.bytesTotal > 0 && effRate > 1.0) {
        const double remainBytes = progress.bytesTotal > progress.bytesCompleted
            ? static_cast<double>(progress.bytesTotal - progress.bytesCompleted)
            : 0.0;
        etaText = formatEtaSeconds(remainBytes / effRate);
    } else if (progress.operationsTotal > 0 && progress.operationsCompleted > 0) {
        const double opsPerSec = static_cast<double>(progress.operationsCompleted) * 1000.0
            / static_cast<double>(elapsedMs);
        if (opsPerSec > 0.01) {
            const double remainOps = progress.operationsTotal > progress.operationsCompleted
                ? static_cast<double>(progress.operationsTotal - progress.operationsCompleted)
                : 0.0;
            etaText = formatEtaSeconds(remainOps / opsPerSec);
        }
    }

    QString metrics = i18n::tr("速率：%1 · 预计剩余：%2").arg(rateText, etaText);
    if (progress.skippedCount > 0) {
        metrics += i18n::tr(" · 已跳过 %1 项").arg(progress.skippedCount);
    }
    metricsLabel_->setText(metrics);
}

void FolderBatchProgressDrawer::setPaused(bool paused)
{
    if (running_ && paused != paused_) {
        const qint64 nowMs = timer_.elapsed();
        if (paused) {
            pauseStartedMs_ = nowMs;
        } else if (pauseStartedMs_ >= 0) {
            pausedMsTotal_ += qMax<qint64>(0, nowMs - pauseStartedMs_);
            pauseStartedMs_ = -1;
        }
    }
    paused_ = paused;
    if (!running_) return;
    pauseBtn_->setText(paused ? i18n::tr("继续") : i18n::tr("暂停"));
    titleLabel_->setText(paused ? i18n::tr("批量文件操作已暂停") : i18n::tr("正在执行批量文件操作"));
}

void FolderBatchProgressDrawer::finishBatch(const folderoperation::Plan& executedPlan,
                                            const folderoperation::Result& result)
{
    lastPlan_ = executedPlan;
    if (paused_ && pauseStartedMs_ >= 0) {
        pausedMsTotal_ += qMax<qint64>(0, timer_.elapsed() - pauseStartedMs_);
        pauseStartedMs_ = -1;
    }
    running_ = false;
    paused_ = false;
    pauseBtn_->setVisible(false);
    cancelBtn_->setVisible(false);
    closeBtn_->setEnabled(true);

    const qint64 elapsedMs = qMax<qint64>(1, timer_.elapsed() - pausedMsTotal_);
    const double avgRate = static_cast<double>(result.progress.bytesCompleted) * 1000.0
        / static_cast<double>(elapsedMs);
    const QString rateStr = avgRate > 0.0
        ? (formatutils::formatBytes(static_cast<qint64>(std::llround(avgRate)), formatutils::ByteUnitStyle::Short)
           + QStringLiteral("/s"))
        : QStringLiteral("0 B/s");

    const quint64 overallVal = result.ok ? 1000
        : (result.progress.bytesTotal == 0
               ? (result.progress.operationsTotal == 0 ? 0
                      : result.progress.operationsCompleted * 1000 / result.progress.operationsTotal)
               : qMin<quint64>(1000, result.progress.bytesCompleted * 1000 / result.progress.bytesTotal));
    overallBar_->setValue(static_cast<int>(overallVal));
    overallLabel_->setText(
        i18n::tr("%1 / %2 项 · %3 / %4")
            .arg(result.progress.operationsCompleted)
            .arg(result.progress.operationsTotal)
            .arg(formatutils::formatBytes(static_cast<qint64>(result.progress.bytesCompleted), formatutils::ByteUnitStyle::Short),
                 formatutils::formatBytes(static_cast<qint64>(result.progress.bytesTotal), formatutils::ByteUnitStyle::Short)));

    if (result.ok) {
        currentFileBar_->setValue(1000);
        currentFileLabel_->setText(i18n::tr("全部处理完毕"));
    }

    populateIssues(result.failedOrSkippedOperations);

    if (result.canceled) {
        titleLabel_->setText(i18n::tr("批量文件操作已取消"));
        metricsLabel_->setText(i18n::tr("平均速率：%1 · 已完成 %2 / %3 项")
                                   .arg(rateStr)
                                   .arg(result.progress.operationsCompleted)
                                   .arg(result.progress.operationsTotal));
        setVisible(true);
        return;
    }

    if (!result.failedOrSkippedOperations.isEmpty()) {
        titleLabel_->setText(
            result.ok
                ? i18n::tr("批量操作已完成（%1 项已跳过，可一键重试）").arg(result.failedOrSkippedOperations.size())
                : i18n::tr("批量操作中断（%1 项失败/跳过，可一键重试）").arg(result.failedOrSkippedOperations.size()));
        metricsLabel_->setText(i18n::tr("平均速率：%1 · 耗时 %2")
                                   .arg(rateStr, formatEtaSeconds(static_cast<double>(elapsedMs) / 1000.0)));
        setVisible(true);
        return;
    }

    if (!result.ok) {
        titleLabel_->setText(i18n::tr("批量文件操作失败"));
        metricsLabel_->setText(result.error);
        setVisible(true);
        return;
    }

    titleLabel_->setText(i18n::tr("批量文件操作全部完成"));
    metricsLabel_->setText(i18n::tr("平均速率：%1 · 耗时 %2")
                               .arg(rateStr, formatEtaSeconds(static_cast<double>(elapsedMs) / 1000.0)));
    setVisible(false);
}

void FolderBatchProgressDrawer::populateIssues(const QVector<folderoperation::Operation>& issues)
{
    issues_ = issues;
    issuesModel_->removeRows(0, issuesModel_->rowCount());
    for (int r = 0; r < issues_.size(); ++r) {
        const folderoperation::Operation& op = issues_.at(r);
        auto* actItem = new QStandardItem(folderoperation::operationName(op.type));
        auto* pathItem = new QStandardItem(op.relativePath);
        pathItem->setToolTip(op.relativePath);
        const QString stateText = (op.state == folderoperation::Skipped)
            ? i18n::tr("已跳过")
            : i18n::tr("失败");
        auto* stateItem = new QStandardItem(stateText);
        auto* errItem = new QStandardItem(op.error);
        errItem->setToolTip(op.error);
        issuesModel_->appendRow({actItem, pathItem, stateItem, errItem});
    }
    const bool hasIssues = !issues_.isEmpty();
    issuesContainer_->setVisible(hasIssues);
    retryAllBtn_->setText(i18n::tr("一键重试全部 (%1)").arg(issues_.size()));
    retryAllBtn_->setEnabled(hasIssues);
    updateIssueButtons();
}

void FolderBatchProgressDrawer::updateIssueButtons()
{
    if (!retrySelectedBtn_ || !issuesTable_ || !issuesTable_->selectionModel()) return;
    const bool hasSel = !issuesTable_->selectionModel()->selectedRows().isEmpty();
    retrySelectedBtn_->setEnabled(!running_ && hasSel);
    retryAllBtn_->setEnabled(!running_ && !issues_.isEmpty());
}

void FolderBatchProgressDrawer::triggerRetry(bool selectedOnly)
{
    if (running_ || issues_.isEmpty()) return;
    QVector<folderoperation::Operation> toRetry;
    if (selectedOnly) {
        const QModelIndexList rows = issuesTable_->selectionModel()->selectedRows();
        for (const QModelIndex& idx : rows) {
            if (idx.row() >= 0 && idx.row() < issues_.size()) {
                toRetry.append(issues_.at(idx.row()));
            }
        }
    } else {
        toRetry = issues_;
    }
    if (toRetry.isEmpty()) return;
    const folderoperation::Plan retryPlan = folderoperation::buildRetryPlan(lastPlan_, toRetry);
    emit retryOperationsRequested(retryPlan);
}

QString FolderBatchProgressDrawer::formatEtaSeconds(double seconds)
{
    if (!std::isfinite(seconds) || seconds < 0.0) return i18n::tr("计算中");
    if (seconds < 1.0) return i18n::tr("< 1 秒");
    const qint64 total = static_cast<qint64>(std::llround(seconds));
    if (total < 60) return i18n::tr("%1 秒").arg(total);
    const qint64 mins = total / 60;
    const qint64 secs = total % 60;
    if (mins < 60) return i18n::tr("%1 分 %2 秒").arg(mins).arg(secs);
    const qint64 hours = mins / 60;
    return i18n::tr("%1 小时 %2 分").arg(hours).arg(mins % 60);
}
