#include "folderquickpreviewpane.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "filecontentpipeline.h"
#include "folderresultmodel.h"
#include "formatutils.h"
#include "textcomparer.h"
#include "i18n.h"

#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

namespace {

constexpr qint64 kPreviewMaxBytes = 128ll * 1024ll;
constexpr int kPreviewMaxLines = 200;
constexpr int kBinaryHexPreviewBytes = 1024;
constexpr int kPreviewDebounceMs = 120;


QString formatBinaryHexPreview(const QString& path, qint64 totalSize)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return i18n::tr("无法读取二进制文件预览。");
    }
    const QByteArray sample = f.read(kBinaryHexPreviewBytes);
    QString out;
    out.reserve(sample.size() * 5 + 128);
    out.append(i18n::tr("二进制文件（大小 %1，展示前 %2 字节）\n\n")
                   .arg(formatutils::formatBytes(totalSize, formatutils::ByteUnitStyle::Short))
                   .arg(sample.size()));
    for (int offset = 0; offset < sample.size(); offset += 16) {
        out.append(QStringLiteral("%1  ").arg(offset, 8, 16, QLatin1Char('0')).toUpper());
        QString ascii;
        ascii.reserve(16);
        for (int c = 0; c < 16; ++c) {
            if (offset + c < sample.size()) {
                const unsigned char b = static_cast<unsigned char>(sample.at(offset + c));
                out.append(QStringLiteral("%1 ").arg(b, 2, 16, QLatin1Char('0')).toUpper());
                ascii.append((b >= 0x20 && b <= 0x7E) ? QChar::fromLatin1(static_cast<char>(b)) : QLatin1Char('.'));
            } else {
                out.append(QStringLiteral("   "));
                ascii.append(QLatin1Char(' '));
            }
            if (c == 7) out.append(QLatin1Char(' '));
        }
        out.append(QStringLiteral(" |"));
        out.append(ascii);
        out.append(QStringLiteral("|\n"));
    }
    if (totalSize > sample.size()) {
        out.append(i18n::tr("\n…（已截断，请点击“完整打开”进入二进制比较视图）"));
    }
    return out;
}

struct PreviewPayload {
    QString title;
    QString badge;
    QString summary;
    QString leftText;
    QString rightText;
    QSet<int> leftDiffLines;
    QSet<int> rightDiffLines;
    bool canOpenFull = false;
};

PreviewPayload buildEntryPreview(const foldercompare::FolderEntry& entry,
                                 const foldercompare::FolderCompareOptions& options,
                                 const std::atomic_bool& canceled)
{
    PreviewPayload out;
    out.title = entry.relativePath;
    const bool leftVirt = foldercommon::isVirtualPath(entry.leftPath);
    const bool rightVirt = foldercommon::isVirtualPath(entry.rightPath);
    const bool hasLeft = !entry.leftPath.isEmpty() && !leftVirt;
    const bool hasRight = !entry.rightPath.isEmpty() && !rightVirt;
    out.canOpenFull = !entry.isDirectory && (!entry.leftPath.isEmpty() || !entry.rightPath.isEmpty());

    if (leftVirt || rightVirt) {
        out.badge = i18n::tr("虚拟条目");
        out.summary = i18n::tr("压缩包内部或目录快照条目，请双击或点击“完整打开”查看完整差异。");
        out.leftText = entry.leftPath.isEmpty() ? i18n::tr("左侧不存在") : entry.leftPath;
        out.rightText = entry.rightPath.isEmpty() ? i18n::tr("右侧不存在") : entry.rightPath;
        return out;
    }

    contentpipeline::ExtractOptions extOpts;
    extOpts.allowExternalConverter = true;
    extOpts.allowDocumentExtract = true;
    extOpts.allowStructuredNormalize = options.rulesStructuredNormalize;
    extOpts.maxBytes = kPreviewMaxBytes;
    extOpts.maxPreviewLines = kPreviewMaxLines;

    const auto checkCancel = [&canceled]() { return canceled.load(std::memory_order_acquire); };
    contentpipeline::ExtractedContent leftExt;
    contentpipeline::ExtractedContent rightExt;
    if (hasLeft) {
        leftExt = contentpipeline::extractFileContent(entry.leftPath, extOpts, checkCancel);
        if (leftExt.canceled) return out;
    }
    if (hasRight) {
        rightExt = contentpipeline::extractFileContent(entry.rightPath, extOpts, checkCancel);
        if (rightExt.canceled) return out;
    }

    const auto formatSide = [](bool exists,
                               const QString& path,
                               qint64 size,
                               const contentpipeline::ExtractedContent& ext) -> QString {
        if (!exists) return i18n::tr("（此侧不存在该文件）");
        if (!ext.ok) return i18n::tr("预览加载失败：") + ext.error;
        if (ext.kind == contentpipeline::ContentKind::Binary) {
            return formatBinaryHexPreview(path, size);
        }
        QString txt = ext.text;
        if (ext.truncated) {
            txt.append(i18n::tr("\n…（快速预览仅显示前 %1 行 / 128 KiB，点击“完整打开”查看全部）")
                           .arg(kPreviewMaxLines));
        }
        return txt;
    };

    out.leftText = formatSide(hasLeft, entry.leftPath, entry.leftSize, leftExt);
    out.rightText = formatSide(hasRight, entry.rightPath, entry.rightSize, rightExt);
    out.badge = !leftExt.formatBadge.isEmpty() ? leftExt.formatBadge : rightExt.formatBadge;
    if (out.badge.isEmpty()) out.badge = i18n::tr("预览");

    const bool bothText = hasLeft && hasRight && leftExt.ok && rightExt.ok
        && leftExt.kind != contentpipeline::ContentKind::Binary
        && rightExt.kind != contentpipeline::ContentKind::Binary;
    if (bothText && !canceled.load(std::memory_order_acquire)) {
        textcompare::TextCompareOptions textOpts;
        textOpts.ignoreWhitespace = options.compareRules && options.rulesIgnoreWhitespace;
        textOpts.ignoreCase = options.compareRules && options.rulesIgnoreCase;
        textOpts.compareEol = !(options.compareRules && options.rulesIgnoreEol);
        textOpts.ignoreComments = options.compareRules && options.rulesIgnoreComments;
        textOpts.structuredFormat = textcompare::StructuredFormat::None;
        textOpts.languageHintPath = entry.leftPath;
        textOpts.maxDifferences = 200;
        textOpts.stopAfterMaxDifferences = true;
        const auto diffRes = textcompare::compareTextContents(
            leftExt.text, rightExt.text, textOpts, checkCancel);
        if (diffRes.ok && !diffRes.canceled) {
            for (const auto& d : diffRes.differences) {
                if (d.lineA > 0) out.leftDiffLines.insert(static_cast<int>(d.lineA) - 1);
                if (d.lineB > 0) out.rightDiffLines.insert(static_cast<int>(d.lineB) - 1);
            }
            if (diffRes.equal) {
                out.summary = i18n::tr("预览范围内内容一致");
            } else {
                out.summary = i18n::tr("预览范围内发现 %1 处差异%2")
                    .arg(diffRes.progress.differencesFound)
                    .arg(diffRes.maxDifferencesReached ? i18n::tr("+") : QString());
            }
        }
    }
    if (out.summary.isEmpty()) {
        out.summary = foldercompare::statusName(entry.status);
        if (!entry.detail.isEmpty()) {
            out.summary.append(QStringLiteral(" · "));
            out.summary.append(entry.detail);
        }
    }
    return out;
}

} // namespace

FolderQuickPreviewPane::FolderQuickPreviewPane(QWidget* parent)
    : QWidget(parent),
      titleLabel_(new QLabel(i18n::tr("快速预览"), this)),
      badgeLabel_(new QLabel(this)),
      summaryLabel_(new QLabel(i18n::tr("选择文件条目以查看内容预览"), this)),
      openFullButton_(new QPushButton(i18n::tr("完整打开"), this)),
      closeButton_(new QToolButton(this)),
      viewSplitter_(new QSplitter(Qt::Horizontal, this)),
      leftEdit_(new QPlainTextEdit(this)),
      rightEdit_(new QPlainTextEdit(this)),
      debounceTimer_(new QTimer(this)),
      taskHost_(new comparetask::AsyncTaskHost(this))
{
    setObjectName(QStringLiteral("folderQuickPreviewPane"));
    setMinimumHeight(140);
    setVisible(false);

    titleLabel_->setObjectName(QStringLiteral("folderQuickPreviewTitle"));
    badgeLabel_->setObjectName(QStringLiteral("folderQuickPreviewBadge"));
    badgeLabel_->setProperty("role", QStringLiteral("mutedHint"));
    summaryLabel_->setObjectName(QStringLiteral("folderQuickPreviewSummary"));
    summaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    openFullButton_->setObjectName(QStringLiteral("folderQuickPreviewOpenFull"));
    openFullButton_->setProperty("compactAction", true);
    openFullButton_->setEnabled(false);
    closeButton_->setObjectName(QStringLiteral("folderQuickPreviewClose"));
    closeButton_->setAutoRaise(true);
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton_->setToolTip(i18n::tr("收起快速预览栏"));

    auto* headerLayout = new QHBoxLayout;
    headerLayout->setContentsMargins(8, 4, 8, 4);
    headerLayout->setSpacing(8);
    headerLayout->addWidget(titleLabel_);
    headerLayout->addWidget(badgeLabel_);
    headerLayout->addWidget(summaryLabel_, 1);
    headerLayout->addWidget(openFullButton_);
    headerLayout->addWidget(closeButton_);

    leftEdit_->setObjectName(QStringLiteral("folderQuickPreviewLeft"));
    rightEdit_->setObjectName(QStringLiteral("folderQuickPreviewRight"));
    for (QPlainTextEdit* edit : {leftEdit_, rightEdit_}) {
        edit->setFrameShape(QFrame::NoFrame);
        edit->setReadOnly(true);
        edit->setLineWrapMode(QPlainTextEdit::NoWrap);
        edit->setFont(apptheme::monoFont(9));
        edit->setPlaceholderText(i18n::tr("未选中文件"));
    }

    viewSplitter_->setChildrenCollapsible(false);
    viewSplitter_->addWidget(leftEdit_);
    viewSplitter_->addWidget(rightEdit_);
    viewSplitter_->setStretchFactor(0, 1);
    viewSplitter_->setStretchFactor(1, 1);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addLayout(headerLayout);
    rootLayout->addWidget(viewSplitter_, 1);

    // Sync vertical scrolling between left and right preview panes
    connect(leftEdit_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        rightEdit_->verticalScrollBar()->setValue(val);
        syncingScroll_ = false;
    });
    connect(rightEdit_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (syncingScroll_) return;
        syncingScroll_ = true;
        leftEdit_->verticalScrollBar()->setValue(val);
        syncingScroll_ = false;
    });

    debounceTimer_->setSingleShot(true);
    debounceTimer_->setTimerType(Qt::PreciseTimer);
    debounceTimer_->setInterval(kPreviewDebounceMs);
    connect(debounceTimer_, &QTimer::timeout, this, &FolderQuickPreviewPane::runPendingPreview);
    connect(openFullButton_, &QPushButton::clicked, this, &FolderQuickPreviewPane::openFullRequested);
    connect(closeButton_, &QToolButton::clicked, this, &FolderQuickPreviewPane::closeRequested);
}

FolderQuickPreviewPane::~FolderQuickPreviewPane()
{
    if (taskHost_) taskHost_->cancelAndWait();
}

bool FolderQuickPreviewPane::isExpanded() const
{
    return expanded_;
}

void FolderQuickPreviewPane::setExpanded(bool expanded)
{
    if (expanded_ == expanded && isVisible() == expanded) return;
    expanded_ = expanded;
    setVisible(expanded);
    if (!expanded) {
        ++generation_;
        debounceTimer_->stop();
        if (taskHost_ && taskHost_->isRunning()) {
            taskHost_->requestCancel();
        }
        pending_.valid = false;
        lastLeftDiffLines_.clear();
        lastRightDiffLines_.clear();
        leftEdit_->clear();
        rightEdit_->clear();
        openFullButton_->setEnabled(false);
    }
}

void FolderQuickPreviewPane::previewEntry(const foldercompare::FolderEntry& entry,
                                          const foldercompare::FolderCompareOptions& options,
                                          bool immediate)
{
    pending_.entry = entry;
    pending_.options = options;
    pending_.valid = true;
    if (!expanded_) return;
    if (immediate) {
        debounceTimer_->stop();
        runPendingPreview();
        return;
    }
    debounceTimer_->start();
}

void FolderQuickPreviewPane::previewDirectory(const QString& dirRel,
                                              const foldercompare::DirectorySummary& summary)
{
    ++generation_;
    debounceTimer_->stop();
    pending_.valid = false;
    if (taskHost_ && taskHost_->isRunning()) taskHost_->requestCancel();
    if (!expanded_) return;

    const int changed = summary.diffCount + summary.leftOnlyCount + summary.rightOnlyCount
        + summary.leftNewerCount + summary.rightNewerCount + summary.readErrorCount;
    titleLabel_->setText(dirRel.isEmpty() ? i18n::tr("目录汇总") : dirRel);
    badgeLabel_->setText(i18n::tr("[目录]"));
    summaryLabel_->setText(i18n::tr("左 %1 项 / 右 %2 项 · 差异 %3 项")
                               .arg(summary.leftFileCount)
                               .arg(summary.rightFileCount)
                               .arg(changed));
    openFullButton_->setEnabled(false);
    lastLeftDiffLines_.clear();
    lastRightDiffLines_.clear();
    leftEdit_->setExtraSelections({});
    rightEdit_->setExtraSelections({});
    leftEdit_->setPlainText(i18n::tr("左侧目录：%1\n文件数：%2\n总大小：%3")
                                .arg(dirRel)
                                .arg(summary.leftFileCount)
                                .arg(formatutils::formatBytes(summary.leftFileCount > 0 ? summary.leftTotalBytes : 0,
                                                              formatutils::ByteUnitStyle::Short)));
    rightEdit_->setPlainText(i18n::tr("右侧目录：%1\n文件数：%2\n总大小：%3")
                                 .arg(dirRel)
                                 .arg(summary.rightFileCount)
                                 .arg(formatutils::formatBytes(summary.rightFileCount > 0 ? summary.rightTotalBytes : 0,
                                                               formatutils::ByteUnitStyle::Short)));
}

void FolderQuickPreviewPane::clearPreview(const QString& hint)
{
    ++generation_;
    debounceTimer_->stop();
    pending_.valid = false;
    if (taskHost_ && taskHost_->isRunning()) taskHost_->requestCancel();
    titleLabel_->setText(i18n::tr("快速预览"));
    badgeLabel_->clear();
    summaryLabel_->setText(hint.isEmpty() ? i18n::tr("选择文件条目以查看内容预览") : hint);
    openFullButton_->setEnabled(false);
    lastLeftDiffLines_.clear();
    lastRightDiffLines_.clear();
    leftEdit_->setExtraSelections({});
    rightEdit_->setExtraSelections({});
    leftEdit_->clear();
    rightEdit_->clear();
}

void FolderQuickPreviewPane::applyTheme()
{
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Close));
    for (QPlainTextEdit* edit : {leftEdit_, rightEdit_}) {
        edit->setFont(apptheme::monoFont(9));
    }
    applyHighlights(leftEdit_, lastLeftDiffLines_, true);
    applyHighlights(rightEdit_, lastRightDiffLines_, false);
}

void FolderQuickPreviewPane::runPendingPreview()
{
    if (!expanded_ || !pending_.valid) return;
    if (taskHost_->isRunning()) {
        taskHost_->requestCancel();
        QTimer::singleShot(60, this, &FolderQuickPreviewPane::runPendingPreview);
        return;
    }

    const quint64 gen = ++generation_;
    const foldercompare::FolderEntry entry = pending_.entry;
    const foldercompare::FolderCompareOptions opts = pending_.options;
    titleLabel_->setText(entry.relativePath);
    badgeLabel_->setText(i18n::tr("[加载中…]"));
    summaryLabel_->setText(i18n::tr("正在后台提取预览内容…"));
    openFullButton_->setEnabled(false);

    auto payloadBox = std::make_shared<PreviewPayload>();
    QPointer<FolderQuickPreviewPane> self(this);
    taskHost_->start(
        [entry, opts, payloadBox](const std::atomic_bool& canceled,
                                  const comparetask::AsyncTaskHost::ProgressReporter&) {
            *payloadBox = buildEntryPreview(entry, opts, canceled);
            comparetask::AsyncTaskOutcome out;
            out.canceled = canceled.load(std::memory_order_acquire);
            out.ok = !out.canceled;
            return out;
        },
        [self, gen, payloadBox](const comparetask::AsyncTaskOutcome& out) {
            if (!self || !self->expanded_ || gen != self->generation_ || out.canceled) return;
            self->titleLabel_->setText(payloadBox->title);
            self->badgeLabel_->setText(QStringLiteral("[%1]").arg(payloadBox->badge));
            self->summaryLabel_->setText(payloadBox->summary);
            self->openFullButton_->setEnabled(payloadBox->canOpenFull);
            self->lastLeftDiffLines_ = payloadBox->leftDiffLines;
            self->lastRightDiffLines_ = payloadBox->rightDiffLines;
            self->leftEdit_->setPlainText(payloadBox->leftText);
            self->rightEdit_->setPlainText(payloadBox->rightText);
            self->applyHighlights(self->leftEdit_, self->lastLeftDiffLines_, true);
            self->applyHighlights(self->rightEdit_, self->lastRightDiffLines_, false);
        });
}

void FolderQuickPreviewPane::applyHighlights(QPlainTextEdit* edit,
                                             const QSet<int>& diffLines,
                                             bool leftSide)
{
    if (!edit) return;
    if (diffLines.isEmpty()) {
        edit->setExtraSelections({});
        return;
    }
    const bool dark = apptheme::isDarkPalette(edit);
    const QColor bg = apptheme::diffColor(
        leftSide ? apptheme::DiffColorRole::LeftOnly : apptheme::DiffColorRole::RightOnly, dark);
    QList<QTextEdit::ExtraSelection> selections;
    selections.reserve(diffLines.size());
    QTextDocument* doc = edit->document();
    for (int line : diffLines) {
        const QTextBlock block = doc->findBlockByNumber(line);
        if (!block.isValid()) continue;
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(bg);
        sel.format.setProperty(QTextFormat::FullWidthSelection, true);
        sel.cursor = QTextCursor(block);
        selections.append(sel);
    }
    edit->setExtraSelections(selections);
}
