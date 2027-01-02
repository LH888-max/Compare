#include "folderfindinfilespanel.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "i18n.h"
#include "toggleswitch.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

#include <atomic>
#include <memory>

namespace {

constexpr qint64 kMaxSearchFileBytes = 64ll * 1024ll * 1024ll;
constexpr int kMaxTotalMatches = 20000;
constexpr int kMaxMatchesPerFile = 500;
constexpr int kMaxPreviewChars = 240;

bool isVirtualPath(const QString& path)
{
    return path.contains(QStringLiteral("::")) || path.startsWith(QStringLiteral("snapshot://"));
}

bool entryMatchesScope(const foldercompare::FolderEntry& entry, FolderFindInFilesPanel::Scope scope)
{
    if (entry.isDirectory) return false;
    switch (scope) {
    case FolderFindInFilesPanel::DiffsOnly:
        return entry.status == foldercompare::Different;
    case FolderFindInFilesPanel::OrphansOnly:
        return entry.status == foldercompare::LeftOnly || entry.status == foldercompare::RightOnly;
    case FolderFindInFilesPanel::DiffsAndOrphans:
        return entry.status == foldercompare::Different
            || entry.status == foldercompare::LeftOnly
            || entry.status == foldercompare::RightOnly;
    case FolderFindInFilesPanel::AllFiles:
        return true;
    }
    return false;
}

enum class FileTextEncoding { Utf8, Utf16Le, Utf16Be };

bool sniffTextEncoding(QFile& file, FileTextEncoding* outEnc)
{
    const QByteArray head = file.peek(4096);
    if (outEnc) *outEnc = FileTextEncoding::Utf8;
    if (head.isEmpty()) return true;
    if (head.size() >= 2) {
        const unsigned char b0 = static_cast<unsigned char>(head[0]);
        const unsigned char b1 = static_cast<unsigned char>(head[1]);
        if (b0 == 0xFF && b1 == 0xFE) {
            if (outEnc) *outEnc = FileTextEncoding::Utf16Le;
            return true;
        }
        if (b0 == 0xFE && b1 == 0xFF) {
            if (outEnc) *outEnc = FileTextEncoding::Utf16Be;
            return true;
        }
    }
    return !head.contains('\0');
}

QString decodeUtf16Chunk(const QByteArray& bytes, bool bigEndian)
{
    const int n = bytes.size() / 2;
    QString out;
    out.reserve(n);
    const auto* raw = reinterpret_cast<const unsigned char*>(bytes.constData());
    for (int i = 0; i < n; ++i) {
        const quint16 cu = bigEndian
            ? static_cast<quint16>((static_cast<quint16>(raw[i * 2]) << 8) | raw[i * 2 + 1])
            : static_cast<quint16>(raw[i * 2] | (static_cast<quint16>(raw[i * 2 + 1]) << 8));
        out.append(QChar(cu));
    }
    return out;
}

QString trimPreviewLine(const QString& raw)
{
    QString line = raw;
    while (line.endsWith(QLatin1Char('\n')) || line.endsWith(QLatin1Char('\r'))) {
        line.chop(1);
    }
    line = line.trimmed();
    if (line.size() > kMaxPreviewChars) {
        line = line.left(kMaxPreviewChars) + QStringLiteral("…");
    }
    return line;
}

void scanSingleFile(const QString& path,
                    bool rightSide,
                    const QString& pattern,
                    bool useRegex,
                    bool caseSensitive,
                    const QRegularExpression& regex,
                    const std::atomic_bool& cancel,
                    int* remainingGlobalBudget,
                    QVector<FolderFindResultModel::LineMatch>* outMatches,
                    bool* skippedTooLargeOrBinary)
{
    if (path.isEmpty() || isVirtualPath(path) || !remainingGlobalBudget || *remainingGlobalBudget <= 0) {
        return;
    }
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) return;
    if (info.size() > kMaxSearchFileBytes) {
        if (skippedTooLargeOrBinary) *skippedTooLargeOrBinary = true;
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return;
    FileTextEncoding enc = FileTextEncoding::Utf8;
    if (!sniffTextEncoding(file, &enc)) {
        if (skippedTooLargeOrBinary) *skippedTooLargeOrBinary = true;
        return;
    }

    const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    quint64 lineNo = 0;
    int fileMatchCount = 0;
    auto recordIfMatched = [&](quint64 currentLineNo, const QString& text) -> bool {
        const bool matched = useRegex
            ? regex.match(text).hasMatch()
            : text.contains(pattern, cs);
        if (!matched) return true;
        FolderFindResultModel::LineMatch m;
        m.line1Based = currentLineNo;
        m.rightSide = rightSide;
        m.linePreview = trimPreviewLine(text);
        outMatches->append(std::move(m));
        ++fileMatchCount;
        --(*remainingGlobalBudget);
        return fileMatchCount < kMaxMatchesPerFile && *remainingGlobalBudget > 0;
    };

    if (enc != FileTextEncoding::Utf8) {
        file.seek(2); // skip UTF-16 BOM
        const bool be = (enc == FileTextEncoding::Utf16Be);
        const QString all = decodeUtf16Chunk(file.read(kMaxSearchFileBytes), be);
        int start = 0;
        const int len = all.size();
        while (start < len) {
            if ((lineNo & 0xFFu) == 0 && cancel.load(std::memory_order_acquire)) return;
            const int nl = all.indexOf(QLatin1Char('\n'), start);
            const int end = (nl >= 0) ? (nl + 1) : len;
            ++lineNo;
            if (!recordIfMatched(lineNo, all.mid(start, end - start))) return;
            start = end;
        }
        return;
    }

    bool lineMatchedAlready = false;
    bool inContinuation = false;
    while (!file.atEnd()) {
        if ((lineNo & 0xFFu) == 0 && cancel.load(std::memory_order_acquire)) {
            return;
        }
        const QByteArray rawLine = file.readLine(16384);
        if (rawLine.isEmpty()) break;
        if (!inContinuation) {
            ++lineNo;
            lineMatchedAlready = false;
        }
        const bool endsWithNl = rawLine.endsWith('\n');
        if (!lineMatchedAlready) {
            const QString text = QString::fromUtf8(rawLine);
            const int before = fileMatchCount;
            if (!recordIfMatched(lineNo, text)) return;
            if (fileMatchCount > before) lineMatchedAlready = true;
        }
        inContinuation = !endsWithNl;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// FolderFindResultModel
// ---------------------------------------------------------------------------

FolderFindResultModel::FolderFindResultModel(QObject* parent)
    : QAbstractItemModel(parent)
{
}

void FolderFindResultModel::clear()
{
    beginResetModel();
    files_.clear();
    totalMatches_ = 0;
    endResetModel();
}

void FolderFindResultModel::appendBatch(QVector<FileMatches>&& batch)
{
    if (batch.isEmpty()) return;
    const int first = files_.size();
    const int last = first + batch.size() - 1;
    beginInsertRows(QModelIndex(), first, last);
    for (auto& fm : batch) {
        totalMatches_ += fm.matches.size();
        files_.append(std::move(fm));
    }
    endInsertRows();
}

const FolderFindResultModel::FileMatches* FolderFindResultModel::fileAt(int fileRow) const
{
    if (fileRow < 0 || fileRow >= files_.size()) return nullptr;
    return &files_.at(fileRow);
}

const FolderFindResultModel::LineMatch* FolderFindResultModel::matchAt(int fileRow, int matchRow) const
{
    const FileMatches* f = fileAt(fileRow);
    if (!f || matchRow < 0 || matchRow >= f->matches.size()) return nullptr;
    return &f->matches.at(matchRow);
}

QModelIndex FolderFindResultModel::index(int row, int column, const QModelIndex& parent) const
{
    if (column != 0 || row < 0) return {};
    if (!parent.isValid()) {
        if (row >= files_.size()) return {};
        return createIndex(row, 0, static_cast<quintptr>(0));
    }
    if (parent.internalId() != 0) return {};
    const int fileRow = parent.row();
    if (fileRow < 0 || fileRow >= files_.size()) return {};
    if (row >= files_.at(fileRow).matches.size()) return {};
    return createIndex(row, 0, static_cast<quintptr>(fileRow + 1));
}

QModelIndex FolderFindResultModel::parent(const QModelIndex& child) const
{
    if (!child.isValid()) return {};
    const quintptr id = child.internalId();
    if (id == 0) return {};
    const int fileRow = static_cast<int>(id - 1);
    if (fileRow < 0 || fileRow >= files_.size()) return {};
    return createIndex(fileRow, 0, static_cast<quintptr>(0));
}

int FolderFindResultModel::rowCount(const QModelIndex& parent) const
{
    if (parent.column() > 0) return 0;
    if (!parent.isValid()) return files_.size();
    if (parent.internalId() != 0) return 0;
    const int fileRow = parent.row();
    if (fileRow < 0 || fileRow >= files_.size()) return 0;
    return files_.at(fileRow).matches.size();
}

int FolderFindResultModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return 1;
}

QVariant FolderFindResultModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0) return {};
    const quintptr id = index.internalId();
    if (id == 0) {
        const FileMatches* f = fileAt(index.row());
        if (!f) return {};
        if (role == Qt::DisplayRole) {
            return i18n::tr("%1  (%2 处匹配)").arg(f->relPath).arg(f->matches.size());
        }
        if (role == Qt::ToolTipRole) {
            return f->relPath;
        }
        if (role == Qt::DecorationRole) {
            return apptheme::icon(apptheme::IconId::File);
        }
        if (role == Qt::FontRole) {
            QFont font = QApplication::font();
            font.setBold(true);
            return font;
        }
        return {};
    }
    const int fileRow = static_cast<int>(id - 1);
    const LineMatch* m = matchAt(fileRow, index.row());
    if (!m) return {};
    if (role == Qt::DisplayRole) {
        const QString sideTag = m->rightSide ? i18n::tr("右") : i18n::tr("左");
        return QStringLiteral("[%1 L%2]  %3").arg(sideTag).arg(m->line1Based).arg(m->linePreview);
    }
    if (role == Qt::ToolTipRole) {
        const FileMatches* f = fileAt(fileRow);
        return QStringLiteral("%1 (%2 L%3)\n%4")
            .arg(f ? f->relPath : QString(),
                 m->rightSide ? i18n::tr("右侧") : i18n::tr("左侧"))
            .arg(m->line1Based)
            .arg(m->linePreview);
    }
    if (role == Qt::FontRole) {
        return apptheme::monoFont(9);
    }
    return {};
}

Qt::ItemFlags FolderFindResultModel::flags(const QModelIndex& index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

// ---------------------------------------------------------------------------
// FolderFindInFilesPanel
// ---------------------------------------------------------------------------

FolderFindInFilesPanel::FolderFindInFilesPanel(QWidget* parent)
    : QFrame(parent),
      model_(new FolderFindResultModel(this)),
      taskHost_(new comparetask::AsyncTaskHost(this))
{
    setObjectName(QStringLiteral("folderFindInFilesPanel"));
    setFrameShape(QFrame::NoFrame);
    setMinimumHeight(140);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 6, 10, 6);
    root->setSpacing(6);

    auto* bar = new QHBoxLayout();
    bar->setContentsMargins(0, 0, 0, 0);
    bar->setSpacing(6);

    auto* title = new QLabel(i18n::tr("在文件中搜索内容"), this);
    title->setProperty("paneHeader", true);
    bar->addWidget(title);

    queryEdit_ = new QLineEdit(this);
    queryEdit_->setObjectName(QStringLiteral("folderFindInFilesQueryEdit"));
    queryEdit_->setPlaceholderText(i18n::tr("输入要搜索的文本或正则表达式，回车开始搜索..."));
    queryEdit_->setClearButtonEnabled(true);
    bar->addWidget(queryEdit_, 2);

    scopeCombo_ = new QComboBox(this);
    scopeCombo_->setObjectName(QStringLiteral("folderFindInFilesScopeCombo"));
    scopeCombo_->addItem(i18n::tr("仅差异文件"), static_cast<int>(DiffsOnly));
    scopeCombo_->addItem(i18n::tr("仅单侧文件"), static_cast<int>(OrphansOnly));
    scopeCombo_->addItem(i18n::tr("差异与单侧"), static_cast<int>(DiffsAndOrphans));
    scopeCombo_->addItem(i18n::tr("全部文件"), static_cast<int>(AllFiles));
    bar->addWidget(scopeCombo_);

    regexCheck_ = new ToggleSwitch(i18n::tr("正则"), this);
    regexCheck_->setObjectName(QStringLiteral("folderFindInFilesRegexCheck"));
    bar->addWidget(regexCheck_);

    caseCheck_ = new ToggleSwitch(i18n::tr("区分大小写"), this);
    caseCheck_->setObjectName(QStringLiteral("folderFindInFilesCaseCheck"));
    bar->addWidget(caseCheck_);

    startBtn_ = new QPushButton(i18n::tr("搜索"), this);
    startBtn_->setObjectName(QStringLiteral("folderFindInFilesStartBtn"));
    startBtn_->setProperty("primaryAction", true);
    bar->addWidget(startBtn_);

    stopBtn_ = new QPushButton(i18n::tr("停止"), this);
    stopBtn_->setObjectName(QStringLiteral("folderFindInFilesStopBtn"));
    stopBtn_->setEnabled(false);
    bar->addWidget(stopBtn_);

    closeBtn_ = new QToolButton(this);
    closeBtn_->setObjectName(QStringLiteral("folderFindInFilesCloseBtn"));
    closeBtn_->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeBtn_->setAutoRaise(true);
    closeBtn_->setToolTip(i18n::tr("关闭内容搜索面板 (Esc)"));
    bar->addWidget(closeBtn_);

    root->addLayout(bar);

    treeView_ = new QTreeView(this);
    treeView_->setObjectName(QStringLiteral("folderFindInFilesTree"));
    treeView_->setFrameShape(QFrame::NoFrame);
    treeView_->setModel(model_);
    treeView_->setHeaderHidden(true);
    treeView_->setUniformRowHeights(true);
    treeView_->setRootIsDecorated(true);
    treeView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    treeView_->setSelectionMode(QAbstractItemView::SingleSelection);
    treeView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView_->setExpandsOnDoubleClick(false);
    root->addWidget(treeView_, 1);

    statusLabel_ = new QLabel(i18n::tr("输入关键词后按回车，在当前文件夹比较结果中后台流式搜索。"), this);
    statusLabel_->setObjectName(QStringLiteral("folderFindInFilesStatusLabel"));
    statusLabel_->setProperty("role", QStringLiteral("mutedHint"));
    root->addWidget(statusLabel_);

    connect(startBtn_, &QPushButton::clicked, this, &FolderFindInFilesPanel::startSearch);
    connect(queryEdit_, &QLineEdit::returnPressed, this, &FolderFindInFilesPanel::startSearch);
    connect(stopBtn_, &QPushButton::clicked, this, &FolderFindInFilesPanel::stopSearch);
    connect(closeBtn_, &QToolButton::clicked, this, [this]() {
        stopSearch();
        emit closeRequested();
    });
    connect(treeView_, &QTreeView::clicked, this, &FolderFindInFilesPanel::onTreeClicked);
    connect(treeView_, &QTreeView::activated, this, &FolderFindInFilesPanel::onTreeActivated);

    auto* escSc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escSc, &QShortcut::activated, this, [this]() {
        if (isSearching()) stopSearch();
        else emit closeRequested();
    });

    setVisible(false);
}

FolderFindInFilesPanel::~FolderFindInFilesPanel()
{
    if (taskHost_) taskHost_->cancelAndWait();
}

void FolderFindInFilesPanel::setEntries(const QVector<foldercompare::FolderEntry>& entries)
{
    ++generation_;
    if (taskHost_ && taskHost_->isRunning()) {
        taskHost_->requestCancel();
    }
    setSearchingUi(false);
    entries_ = entries;
    model_->clear();
    statusLabel_->setText(i18n::tr("已同步 %1 个目录项，可按差异 / 仅单侧 / 全部范围搜索内容。").arg(entries_.size()));
}

void FolderFindInFilesPanel::focusQueryInput()
{
    if (queryEdit_) {
        queryEdit_->setFocus(Qt::ShortcutFocusReason);
        queryEdit_->selectAll();
    }
}

bool FolderFindInFilesPanel::isSearching() const
{
    return taskHost_ && taskHost_->isRunning();
}

int FolderFindInFilesPanel::fileCount() const
{
    return model_ ? model_->fileCount() : 0;
}

int FolderFindInFilesPanel::totalMatchCount() const
{
    return model_ ? model_->totalMatchCount() : 0;
}

void FolderFindInFilesPanel::stopSearch()
{
    if (taskHost_ && taskHost_->isRunning()) {
        taskHost_->requestCancel();
        if (stopBtn_) stopBtn_->setEnabled(false);
    } else {
        setSearchingUi(false);
    }
}

void FolderFindInFilesPanel::setSearchingUi(bool running)
{
    if (startBtn_) startBtn_->setEnabled(!running);
    if (stopBtn_) stopBtn_->setEnabled(running);
    if (scopeCombo_) scopeCombo_->setEnabled(!running);
    if (regexCheck_) regexCheck_->setEnabled(!running);
    if (caseCheck_) caseCheck_->setEnabled(!running);
}

void FolderFindInFilesPanel::startSearch()
{
    const QString pattern = queryEdit_ ? queryEdit_->text() : QString();
    if (pattern.isEmpty()) {
        statusLabel_->setText(i18n::tr("请先输入要搜索的内容。"));
        return;
    }
    const bool useRegex = regexCheck_ && regexCheck_->isChecked();
    const bool caseSensitive = caseCheck_ && caseCheck_->isChecked();
    QRegularExpression regex;
    if (useRegex) {
        QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
        if (!caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
        regex = QRegularExpression(pattern, opts);
        if (!regex.isValid()) {
            statusLabel_->setText(i18n::tr("正则表达式无效：%1").arg(regex.errorString()));
            return;
        }
    }

    if (taskHost_->isRunning()) {
        taskHost_->cancelAndWait();
    }
    model_->clear();
    const Scope scope = static_cast<Scope>(scopeCombo_ ? scopeCombo_->currentData().toInt() : 0);
    struct TargetFile {
        QString relPath;
        QString leftPath;
        QString rightPath;
    };
    QVector<TargetFile> targets;
    targets.reserve(entries_.size());
    for (const auto& e : std::as_const(entries_)) {
        if (!entryMatchesScope(e, scope)) continue;
        if (e.leftPath.isEmpty() && e.rightPath.isEmpty()) continue;
        targets.append({e.relativePath, e.leftPath, e.rightPath});
    }
    if (targets.isEmpty()) {
        statusLabel_->setText(i18n::tr("当前筛选范围内没有可搜索的文件。"));
        return;
    }

    const quint64 gen = ++generation_;
    setSearchingUi(true);
    statusLabel_->setText(i18n::tr("正在后台搜索 %1 个文件...").arg(targets.size()));

    auto scannedCount = std::make_shared<int>(0);
    auto skippedCount = std::make_shared<int>(0);
    auto hitCap = std::make_shared<bool>(false);
    const int totalFiles = targets.size();
    QPointer<FolderFindInFilesPanel> self(this);

    taskHost_->start(
        [self, gen, targets, pattern, useRegex, caseSensitive, regex,
         scannedCount, skippedCount, hitCap, totalFiles](
            const std::atomic_bool& cancel,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            int budget = kMaxTotalMatches;
            QVector<FolderFindResultModel::FileMatches> pendingBatch;
            QElapsedTimer flushTimer;
            flushTimer.start();
            auto flush = [&]() {
                if (pendingBatch.isEmpty() || !self) return;
                auto payload = std::make_shared<QVector<FolderFindResultModel::FileMatches>>(std::move(pendingBatch));
                pendingBatch.clear();
                const int scanned = *scannedCount;
                QMetaObject::invokeMethod(
                    self,
                    [self, gen, payload, scanned, totalFiles]() {
                        if (!self || self->generation_ != gen) return;
                        const bool autoExpand = self->model_->fileCount() < 16;
                        const int prevFiles = self->model_->fileCount();
                        self->model_->appendBatch(std::move(*payload));
                        if (autoExpand && self->treeView_) {
                            const int endRow = qMin(self->model_->fileCount(), 16);
                            for (int r = prevFiles; r < endRow; ++r) {
                                self->treeView_->expand(self->model_->index(r, 0));
                            }
                        }
                        self->statusLabel_->setText(
                            i18n::tr("正在搜索：%1 / %2 个文件，已找到 %3 个文件共 %4 处匹配...")
                                .arg(scanned).arg(totalFiles)
                                .arg(self->model_->fileCount()).arg(self->model_->totalMatchCount()));
                    },
                    Qt::QueuedConnection);
                flushTimer.restart();
            };

            for (const auto& t : targets) {
                if (cancel.load(std::memory_order_acquire)) break;
                if (budget <= 0) {
                    *hitCap = true;
                    break;
                }
                FolderFindResultModel::FileMatches fm;
                fm.relPath = t.relPath;
                fm.leftPath = t.leftPath;
                fm.rightPath = t.rightPath;
                bool skippedFile = false;
                if (!t.leftPath.isEmpty() && budget > 0) {
                    scanSingleFile(t.leftPath, false, pattern, useRegex, caseSensitive, regex,
                                   cancel, &budget, &fm.matches, &skippedFile);
                }
                if (!t.rightPath.isEmpty() && budget > 0 && !cancel.load(std::memory_order_acquire)) {
                    scanSingleFile(t.rightPath, true, pattern, useRegex, caseSensitive, regex,
                                   cancel, &budget, &fm.matches, &skippedFile);
                }
                if (skippedFile) ++(*skippedCount);
                ++(*scannedCount);
                if (!fm.matches.isEmpty()) {
                    pendingBatch.append(std::move(fm));
                }
                if (pendingBatch.size() >= 16 || flushTimer.elapsed() >= 40) {
                    flush();
                }
            }
            flush();
            comparetask::AsyncTaskOutcome out;
            out.ok = !cancel.load(std::memory_order_acquire);
            out.canceled = cancel.load(std::memory_order_acquire);
            return out;
        },
        [self, gen, scannedCount, skippedCount, hitCap, totalFiles](const comparetask::AsyncTaskOutcome& out) {
            if (!self || self->generation_ != gen) return;
            self->setSearchingUi(false);
            const int files = self->model_->fileCount();
            const int matches = self->model_->totalMatchCount();
            if (out.canceled) {
                self->statusLabel_->setText(
                    i18n::tr("已停止搜索（已扫描 %1 / %2 个文件，找到 %3 个文件共 %4 处匹配）。")
                        .arg(*scannedCount).arg(totalFiles).arg(files).arg(matches));
                return;
            }
            QString summary = i18n::tr("搜索完成：共扫描 %1 个文件，找到 %2 个文件共 %3 处匹配。")
                                  .arg(*scannedCount).arg(files).arg(matches);
            if (*skippedCount > 0) {
                summary += i18n::tr(" 已自动跳过 %1 个二进制或超大文件。").arg(*skippedCount);
            }
            if (*hitCap) {
                summary += i18n::tr(" 已达到 %1 条安全显示上限，请缩小范围或精确关键词。").arg(kMaxTotalMatches);
            }
            self->statusLabel_->setText(summary);
        });
}

void FolderFindInFilesPanel::onTreeClicked(const QModelIndex& index)
{
    if (!index.isValid() || !model_) return;
    if (index.internalId() == 0) {
        if (const auto* f = model_->fileAt(index.row())) {
            emit entrySelected(f->relPath);
        }
        return;
    }
    const int fileRow = static_cast<int>(index.internalId() - 1);
    if (const auto* f = model_->fileAt(fileRow)) {
        emit entrySelected(f->relPath);
    }
}

void FolderFindInFilesPanel::onTreeActivated(const QModelIndex& index)
{
    if (!index.isValid() || !model_) return;
    if (index.internalId() == 0) {
        if (treeView_->isExpanded(index)) treeView_->collapse(index);
        else treeView_->expand(index);
        return;
    }
    activateMatch(static_cast<int>(index.internalId() - 1), index.row());
}

bool FolderFindInFilesPanel::activateMatch(int fileRow, int matchRow)
{
    if (!model_) return false;
    const auto* f = model_->fileAt(fileRow);
    const auto* m = model_->matchAt(fileRow, matchRow);
    if (!f || !m) return false;
    emit entrySelected(f->relPath);
    emit matchActivated(f->relPath, f->leftPath, f->rightPath, m->rightSide, m->line1Based);
    return true;
}
