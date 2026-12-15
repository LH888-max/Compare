#include "foldercomparedialog_internal.h"

using namespace foldercomparedialog_detail;

FolderResultModel::FolderResultModel(QVector<foldercompare::FolderEntry>* entries,
                                     QObject* parent)
    : QAbstractTableModel(parent),
      entries_(entries),
      filter_(0),
      sortColumn_(0),
      sortOrder_(Qt::AscendingOrder),
      structured_(true)
{
}

int FolderResultModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : rows_.size();
}

int FolderResultModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 8;
}

QVariant FolderResultModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= rows_.size()
        || index.column() < 0 || index.column() >= 8) {
        return QVariant();
    }
    const Row row = rows_.at(index.row());
    if (row.directory) {
        if (role == Qt::DecorationRole && index.column() == 1) {
            return apptheme::icon(apptheme::IconId::Folder);
        }
        if (role == Qt::DisplayRole && index.column() == 1) {
            const QString marker = collapsedDirectories_.contains(row.path)
                ? text("▸ ") : text("▾ ");
            return QString(row.depth * 2, QLatin1Char(' ')) + marker
                + QFileInfo(row.path).fileName();
        }
        if (role == Qt::UserRole) return -1;
        if (role == Qt::UserRole + 2) return row.path;
        if (role == Qt::FontRole && index.column() == 1) {
            QFont font;
            font.setBold(true);
            return font;
        }
        return QVariant();
    }
    const int entryIndex = row.entryIndex;
    const foldercompare::FolderEntry& entry = entries_->at(entryIndex);
    if (role == Qt::ToolTipRole) {
        QStringList lines;
        lines << text("状态：") + foldercompare::statusName(entry.status)
              << text("路径：") + entry.relativePath
              << text("左侧：") + formatSize(entry.leftSize) + text("，")
                     + formatTime(entry.leftModifiedMs)
              << text("右侧：") + formatSize(entry.rightSize) + text("，")
                     + formatTime(entry.rightModifiedMs)
              << text("同步建议：")
                     + foldersync::actionName(
                         foldersync::recommendedAction(entry, timestampToleranceMs_));
        if (!entry.detail.isEmpty()) {
            lines << text("说明：") + entry.detail;
        }
        return lines.join(QLatin1Char('\n'));
    }
    if (role == Qt::BackgroundRole) {
        const bool dark = qApp && qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
        const bool missingLeft = entry.leftPath.isEmpty()
            && (index.column() == 2 || index.column() == 4);
        const bool missingRight = entry.rightPath.isEmpty()
            && (index.column() == 3 || index.column() == 5);
        if (missingLeft || missingRight) {
            return QBrush(dark ? QColor(45, 52, 64) : QColor(226, 232, 240), Qt::BDiagPattern);
        }
        if (entry.status == foldercompare::Equal) {
            return apptheme::diffColor(apptheme::DiffColorRole::Equal, dark);
        }
        if (entry.status == foldercompare::ReadError) {
            return dark ? QColor(58, 42, 22) : QColor(255, 230, 190);
        }
        if (entry.status == foldercompare::LeftOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
        }
        if (entry.status == foldercompare::RightOnly) {
            return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
        }
        if (entry.status == foldercompare::LeftNewer) {
            const bool leftCol = (index.column() == 0 || index.column() == 1
                                  || index.column() == 2 || index.column() == 4);
            return leftCol
                ? (dark ? QColor(68, 46, 22) : QColor(255, 234, 206))
                : (dark ? QColor(36, 41, 52) : QColor(241, 245, 249));
        }
        if (entry.status == foldercompare::RightNewer) {
            const bool rightCol = (index.column() == 0 || index.column() == 1
                                   || index.column() == 3 || index.column() == 5);
            return rightCol
                ? (dark ? QColor(24, 52, 76) : QColor(216, 237, 255))
                : (dark ? QColor(36, 41, 52) : QColor(241, 245, 249));
        }
        return dark ? QColor(62, 30, 36) : QColor(255, 225, 228);
    }
    if (role == Qt::UserRole) return entryIndex;
    if (role == Qt::UserRole + 1) return entry.status != foldercompare::Equal;
    if (role == PairedResultView::MissingSideRole) {
        return entry.leftPath.isEmpty() ? 1 : (entry.rightPath.isEmpty() ? 2 : 0);
    }
    if (role == PairedResultView::BadgeRole && index.column() == 0) {
        if (entry.status == foldercompare::Equal) return PairedResultView::EqualBadge;
        if (entry.status == foldercompare::LeftOnly || entry.status == foldercompare::LeftNewer)
            return PairedResultView::LeftBadge;
        if (entry.status == foldercompare::RightOnly || entry.status == foldercompare::RightNewer)
            return PairedResultView::RightBadge;
        if (entry.status == foldercompare::ReadError) return PairedResultView::WarnBadge;
        return PairedResultView::DiffBadge;
    }
    if (role == Qt::DecorationRole && index.column() == 1) {
        const int dot = entry.relativePath.lastIndexOf(QLatin1Char('.'));
        const int slash = entry.relativePath.lastIndexOf(QLatin1Char('/'));
        const QString ext = (dot > slash && dot >= 0)
            ? entry.relativePath.mid(dot + 1).toLower()
            : QString();
        if (ext == QLatin1String("png") || ext == QLatin1String("jpg")
            || ext == QLatin1String("jpeg") || ext == QLatin1String("bmp")
            || ext == QLatin1String("webp") || ext == QLatin1String("svg")) {
            return apptheme::icon(apptheme::IconId::ImageCompare);
        }
        if (ext == QLatin1String("csv") || ext == QLatin1String("tsv")
            || ext == QLatin1String("xlsx")) {
            return apptheme::icon(apptheme::IconId::TableCompare);
        }
        if (ext == QLatin1String("zip") || ext == QLatin1String("7z")
            || ext == QLatin1String("tar") || ext == QLatin1String("gz")) {
            return apptheme::icon(apptheme::IconId::ArchiveCompare);
        }
        return apptheme::icon(apptheme::IconId::File);
    }
    if (role == Qt::FontRole && index.column() >= 2 && index.column() <= 5) {
        return apptheme::monoFont(9);
    }
    if (role == Qt::TextAlignmentRole && (index.column() == 2 || index.column() == 3)) {
        return static_cast<int>(Qt::AlignVCenter | Qt::AlignRight);
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    if (index.column() == 1 && structured_) {
        QString rel = entry.relativePath;
        const bool trailingSlash = rel.endsWith(QLatin1Char('/'));
        if (trailingSlash) rel.chop(1);
        const int slash = rel.lastIndexOf(QLatin1Char('/'));
        QString name = slash >= 0 ? rel.mid(slash + 1) : rel;
        if (trailingSlash) name += QLatin1Char('/');
        return QString(row.depth * 2, QLatin1Char(' ')) + text("  ") + name;
    }
    return value(entry, index.column());
}

QVariant FolderResultModel::headerData(int section,
                                       Qt::Orientation orientation,
                                       int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    static const char* headers[] = {
        "状态", "相对路径", "大小", "大小", "修改时间",
        "修改时间", "同步建议", "说明"
    };
    return section >= 0 && section < 8 ? text(headers[section]) : QVariant();
}

void FolderResultModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= 8) return;
    beginResetModel();
    sortColumn_ = column;
    sortOrder_ = order;
    if (structured_) {
        rebuildRows();
    } else {
        sortRows();
    }
    endResetModel();
}

void FolderResultModel::setFilter(int filter)
{
    if (filter_ == filter) return;
    beginResetModel();
    filter_ = filter;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::setQuickFilter(const QString& pattern)
{
    const QString trimmed = pattern.trimmed();
    if (quickFilter_ == trimmed) return;
    beginResetModel();
    quickFilter_ = trimmed;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::setTimestampToleranceMs(qint64 toleranceMs)
{
    const qint64 clamped = qMax<qint64>(0, toleranceMs);
    if (timestampToleranceMs_ == clamped) return;
    timestampToleranceMs_ = clamped;
    if (!rows_.isEmpty()) {
        emit dataChanged(index(0, 6), index(rows_.size() - 1, 6));
    }
}

void FolderResultModel::replaceEntries(const QVector<foldercompare::FolderEntry>& entries)
{
    beginResetModel();
    *entries_ = entries;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::refreshModel()
{
    beginResetModel();
    rebuildRows();
    endResetModel();
}

void FolderResultModel::setStructured(bool structured)
{
    if (structured_ == structured) return;
    beginResetModel();
    structured_ = structured;
    rebuildRows();
    endResetModel();
}

void FolderResultModel::expandAll()
{
    beginResetModel();
    collapsedDirectories_.clear();
    rebuildRows();
    endResetModel();
}

void FolderResultModel::collapseAll()
{
    beginResetModel();
    collapsedDirectories_.clear();
    const QSet<QString> directories = directoryPaths();
    for (const QString& directory : directories) {
        collapsedDirectories_.insert(directory);
    }
    rebuildRows();
    endResetModel();
}

bool FolderResultModel::toggleDirectory(int row)
{
    if (row < 0 || row >= rows_.size() || !rows_.at(row).directory) {
        return false;
    }
    beginResetModel();
    const QString path = rows_.at(row).path;
    if (collapsedDirectories_.contains(path)) {
        collapsedDirectories_.remove(path);
    } else {
        collapsedDirectories_.insert(path);
    }
    rebuildRows();
    endResetModel();
    return true;
}

int FolderResultModel::visibleFileCount() const
{
    int count = 0;
    for (const Row& row : rows_) {
        count += row.directory ? 0 : 1;
    }
    return count;
}

bool FolderResultModel::matchesEntry(const foldercompare::FolderEntry& entry) const
{
    if (!quickFilter_.isEmpty()) {
        const bool isGlob = quickFilter_.contains(QLatin1Char('*'))
            || quickFilter_.contains(QLatin1Char('?'));
        const QString fileName = QFileInfo(entry.relativePath).fileName();
        const bool matched = isGlob
            ? (QDir::match(quickFilter_, entry.relativePath) || QDir::match(quickFilter_, fileName))
            : entry.relativePath.contains(quickFilter_, Qt::CaseInsensitive);
        if (!matched) return false;
    }
    switch (filter_) {
    case 1: return entry.status != foldercompare::Equal;
    case 2: return entry.status == foldercompare::Equal;
    case 3: return entry.status == foldercompare::LeftOnly;
    case 4: return entry.status == foldercompare::RightOnly;
    case 5: return entry.status == foldercompare::ReadError;
    case 6: return entry.status == foldercompare::LeftNewer;
    case 7: return entry.status == foldercompare::RightNewer;
    default: return true;
    }
}

QVariant FolderResultModel::value(const foldercompare::FolderEntry& entry, int column) const
{
    switch (column) {
    case 0: return foldercompare::statusName(entry.status);
    case 1: return entry.relativePath;
    case 2: return formatSize(entry.leftSize);
    case 3: return formatSize(entry.rightSize);
    case 4: return formatTime(entry.leftModifiedMs);
    case 5: return formatTime(entry.rightModifiedMs);
    case 6: return foldersync::actionName(foldersync::recommendedAction(entry, timestampToleranceMs_));
    case 7: return entry.detail;
    default: return QVariant();
    }
}

QString FolderResultModel::parentDir(const QString& relPath)
{
    const int slash = relPath.lastIndexOf(QLatin1Char('/'));
    return slash > 0 ? relPath.left(slash) : QString();
}

QSet<QString> FolderResultModel::directoryPaths() const
{
    QSet<QString> directories;
    for (int i = 0; i < entries_->size(); ++i) {
        if (!matchesEntry(entries_->at(i))) continue;
        QString cur = parentDir(QDir::fromNativeSeparators(entries_->at(i).relativePath));
        while (!cur.isEmpty() && !directories.contains(cur)) {
            directories.insert(cur);
            cur = parentDir(cur);
        }
    }
    return directories;
}

void FolderResultModel::rebuildRows()
{
    rows_.clear();
    if (!structured_) {
        rows_.reserve(entries_->size());
        for (int i = 0; i < entries_->size(); ++i) {
            if (matchesEntry(entries_->at(i))) {
                rows_.append({i, entries_->at(i).relativePath, 0, false});
            }
        }
        sortRows();
        return;
    }
    QHash<QString, QStringList> childDirs;
    QHash<QString, QVector<int>> childFiles;
    QSet<QString> seenDirs;
    for (int i = 0; i < entries_->size(); ++i) {
        if (!matchesEntry(entries_->at(i))) continue;
        const QString norm = QDir::fromNativeSeparators(entries_->at(i).relativePath);
        QString dir = parentDir(norm);
        childFiles[dir].append(i);
        while (!dir.isEmpty() && !seenDirs.contains(dir)) {
            seenDirs.insert(dir);
            const QString up = parentDir(dir);
            childDirs[up].append(dir);
            dir = up;
        }
    }
    rows_.reserve(entries_->size() + seenDirs.size());
    appendTree(QString(), 0, childDirs, childFiles);
}

void FolderResultModel::appendTree(const QString& parent,
                                   int depth,
                                   QHash<QString, QStringList>& childDirs,
                                   QHash<QString, QVector<int>>& childFiles)
{
    auto dirIt = childDirs.find(parent);
    if (dirIt != childDirs.end()) {
        QStringList& dirs = dirIt.value();
        std::sort(dirs.begin(), dirs.end(),
                  [](const QString& left, const QString& right) {
            return QString::localeAwareCompare(left, right) < 0;
        });
        for (const QString& dir : dirs) {
            rows_.append({-1, dir, depth, true});
            if (!collapsedDirectories_.contains(dir)) {
                appendTree(dir, depth + 1, childDirs, childFiles);
            }
        }
    }
    auto fileIt = childFiles.find(parent);
    if (fileIt != childFiles.end()) {
        QVector<int>& files = fileIt.value();
        std::stable_sort(files.begin(), files.end(),
                         [this](int leftIdx, int rightIdx) {
            return entryLess(leftIdx, rightIdx);
        });
        for (int entryIndex : files) {
            rows_.append({entryIndex, entries_->at(entryIndex).relativePath, depth, false});
        }
    }
}

bool FolderResultModel::entryLess(int leftIndex, int rightIndex) const
{
    const foldercompare::FolderEntry& leftEntry = entries_->at(leftIndex);
    const foldercompare::FolderEntry& rightEntry = entries_->at(rightIndex);
    int comparison = 0;
    const auto compareInteger = [](qint64 leftValue, qint64 rightValue) {
        return leftValue < rightValue ? -1 : leftValue > rightValue ? 1 : 0;
    };
    switch (sortColumn_) {
    case 2: comparison = compareInteger(leftEntry.leftSize, rightEntry.leftSize); break;
    case 3: comparison = compareInteger(leftEntry.rightSize, rightEntry.rightSize); break;
    case 4: comparison = compareInteger(leftEntry.leftModifiedMs, rightEntry.leftModifiedMs); break;
    case 5: comparison = compareInteger(leftEntry.rightModifiedMs, rightEntry.rightModifiedMs); break;
    default:
        comparison = QString::localeAwareCompare(
            value(leftEntry, sortColumn_).toString(),
            value(rightEntry, sortColumn_).toString());
        break;
    }
    return sortOrder_ == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
}

void FolderResultModel::sortRows()
{
    std::stable_sort(rows_.begin(), rows_.end(),
                     [this](const Row& left, const Row& right) {
        return entryLess(left.entryIndex, right.entryIndex);
    });
}

void FolderCompareDialog::populateContextMenu(QMenu& menu, int row, int viewSide)
{
    const auto ensureRowSelected = [this](int targetRow) {
        if (!table_->selectionModel()) return;
        for (const QModelIndex& sel : table_->selectionModel()->selectedRows()) {
            if (sel.row() == targetRow) return;
        }
        pairedResults_->selectRow(targetRow);
    };
    const auto appendExcludePattern = [this](const QString& pattern) {
        if (pattern.trimmed().isEmpty()) return;
        QString cur = excludeEdit_->text().trimmed();
        if (!cur.isEmpty() && !cur.endsWith(QLatin1Char(';'))) cur += QLatin1Char(';');
        excludeEdit_->setText(cur + pattern.trimmed());
        if (!busy() && !inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
            startCompare();
        }
    };
    const QModelIndex idx = model_->index(row, 0);
    const int entryIndex = idx.isValid() ? idx.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        const QString dirRel = idx.isValid() ? idx.data(Qt::UserRole + 2).toString() : QString();
        if (dirRel.isEmpty()) return;
        const QVector<int> dirEntries = indicesUnderDir(dirRel);
        int leftCount = 0;
        int rightCount = 0;
        for (int ei : dirEntries) {
            if (!entries_.at(ei).leftPath.isEmpty()) ++leftCount;
            if (!entries_.at(ei).rightPath.isEmpty()) ++rightCount;
        }
        QAction* toggleAct = menu.addAction(text("展开 / 折叠此目录 (Space)"));
        connect(toggleAct, &QAction::triggered, this, [this, row]() {
            if (model_->toggleDirectory(row)) pairedResults_->refreshNavigation();
        });
        QAction* refreshDirAct = menu.addAction(text("局部刷新此目录"));
        refreshDirAct->setEnabled(!busy());
        connect(refreshDirAct, &QAction::triggered, this, [this, dirRel]() {
            refreshRelativePaths({}, {dirRel});
        });
        menu.addSeparator();
        QAction* toRightAct = menu.addAction(text("复制目录到右侧"));
        toRightAct->setEnabled(!busy() && leftCount > 0);
        connect(toRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            copyRightSide();
        });
        QAction* toLeftAct = menu.addAction(text("复制目录到左侧"));
        toLeftAct->setEnabled(!busy() && rightCount > 0);
        connect(toLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            copyLeftSide();
        });
        QString cleanDirRel = QDir::fromNativeSeparators(dirRel).trimmed();
        while (cleanDirRel.startsWith(QLatin1Char('/'))) cleanDirRel.remove(0, 1);
        while (cleanDirRel.endsWith(QLatin1Char('/'))) cleanDirRel.chop(1);
        QAction* excludeDirAct = menu.addAction(
            cleanDirRel.isEmpty()
                ? text("排除此目录...")
                : text("排除此目录 (%1)").arg(cleanDirRel));
        excludeDirAct->setEnabled(!busy() && !cleanDirRel.isEmpty());
        connect(excludeDirAct, &QAction::triggered, this, [cleanDirRel, appendExcludePattern]() {
            appendExcludePattern(cleanDirRel + QStringLiteral("/*"));
        });
        menu.addSeparator();
        QAction* renLeftAct = menu.addAction(text("批量重命名左侧目录文件..."));
        renLeftAct->setEnabled(!busy() && leftCount > 0);
        connect(renLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            renameSelectedLeft();
        });
        QAction* renRightAct = menu.addAction(text("批量重命名右侧目录文件..."));
        renRightAct->setEnabled(!busy() && rightCount > 0);
        connect(renRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
            ensureRowSelected(row);
            renameSelectedRight();
        });
        menu.addSeparator();
        menu.addAction(text("展开全部目录"), this, [this]() {
            model_->expandAll();
            pairedResults_->refreshNavigation();
        });
        menu.addAction(text("折叠全部目录"), this, [this]() {
            model_->collapseAll();
            pairedResults_->refreshNavigation();
        });
        const QString leftDir = QDir(leftRoot_).filePath(dirRel);
        const QString rightDir = QDir(rightRoot_).filePath(dirRel);
        const QString revealDir = (viewSide == 2 && QFileInfo::exists(rightDir))
            ? rightDir : (QFileInfo::exists(leftDir) ? leftDir : rightDir);
        QAction* revealAct = menu.addAction(text("在资源管理器中显示"));
        revealAct->setEnabled(!revealDir.isEmpty() && QFileInfo::exists(revealDir));
        connect(revealAct, &QAction::triggered, this, [revealDir]() {
            QProcess::startDetached(QStringLiteral("explorer.exe"),
                                    {QDir::toNativeSeparators(revealDir)});
        });
        return;
    }
    if (entryIndex >= entries_.size()) return;
    const foldercompare::FolderEntry entry = entries_.at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) return;
    QAction* openAct = menu.addAction(text("打开比较 / 查看内容 (Enter)"));
    connect(openAct, &QAction::triggered, this, [this, row]() { openSelectedFile(row, 1); });
    QAction* openTextAct = menu.addAction(text("以文本方式打开"));
    connect(openTextAct, &QAction::triggered, this, [this, entry]() {
        bool ls = false, rs = false;
        QString err;
        const QString rl = resolveVirtualPath(entry.leftPath, &ls, &err);
        if (!err.isEmpty()) { statusLabel_->setText(err); return; }
        const QString rr = resolveVirtualPath(entry.rightPath, &rs, &err);
        if (!err.isEmpty()) { statusLabel_->setText(err); return; }
        emit openAsTextRequested(rl, rr);
    });
    QAction* refreshFileAct = menu.addAction(text("局部刷新此文件"));
    refreshFileAct->setEnabled(!busy() && !entry.relativePath.contains(QLatin1String("::")));
    connect(refreshFileAct, &QAction::triggered, this, [this, entry]() {
        refreshRelativePaths({entry.relativePath}, {});
    });
    menu.addSeparator();
    QAction* toRightAct = menu.addAction(text("复制到右侧 (Ctrl+Alt+Right)"));
    toRightAct->setEnabled(!busy() && !entry.leftPath.isEmpty());
    connect(toRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        copyRightSide();
    });
    QAction* toLeftAct = menu.addAction(text("复制到左侧 (Ctrl+Alt+Left)"));
    toLeftAct->setEnabled(!busy() && !entry.rightPath.isEmpty());
    connect(toLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        copyLeftSide();
    });
    QAction* moveRightAct = menu.addAction(text("移动到右侧"));
    moveRightAct->setEnabled(!busy() && !entry.leftPath.isEmpty());
    connect(moveRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        moveRightSide();
    });
    QAction* moveLeftAct = menu.addAction(text("移动到左侧"));
    moveLeftAct->setEnabled(!busy() && !entry.rightPath.isEmpty());
    connect(moveLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        moveLeftSide();
    });
    QAction* delLeftAct = menu.addAction(text("删除左侧选中项..."));
    delLeftAct->setEnabled(!busy() && !entry.leftPath.isEmpty());
    connect(delLeftAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        deleteSelectedLeft();
    });
    QAction* delRightAct = menu.addAction(text("删除右侧选中项..."));
    delRightAct->setEnabled(!busy() && !entry.rightPath.isEmpty());
    connect(delRightAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        deleteSelectedRight();
    });
    menu.addSeparator();
    const QFileInfo relInfo(entry.relativePath);
    QAction* excludeFileAct = menu.addAction(text("排除此文件 (%1)").arg(relInfo.fileName()));
    excludeFileAct->setEnabled(!busy());
    connect(excludeFileAct, &QAction::triggered, this, [relInfo, appendExcludePattern]() {
        appendExcludePattern(relInfo.fileName());
    });
    if (!relInfo.suffix().isEmpty()) {
        const QString extPat = QStringLiteral("*.") + relInfo.suffix();
        QAction* excludeExtAct = menu.addAction(text("排除所有 %1 文件").arg(extPat));
        excludeExtAct->setEnabled(!busy());
        connect(excludeExtAct, &QAction::triggered, this, [extPat, appendExcludePattern]() {
            appendExcludePattern(extPat);
        });
    }
    QAction* renAct = menu.addAction(viewSide == 2 ? text("重命名右侧...") : text("重命名左侧..."));
    renAct->setEnabled(!busy() && (viewSide == 2 ? !entry.rightPath.isEmpty() : !entry.leftPath.isEmpty()));
    connect(renAct, &QAction::triggered, this, [this, row, viewSide, ensureRowSelected]() {
        ensureRowSelected(row);
        renameSelected(viewSide == 2);
    });
    QAction* touchAct = menu.addAction(text("修改时间 (Touch)..."));
    touchAct->setEnabled(!busy());
    connect(touchAct, &QAction::triggered, this, [this, row, ensureRowSelected]() {
        ensureRowSelected(row);
        touchSelected();
    });
    const QString revealPath = (viewSide == 2 && !entry.rightPath.isEmpty())
        ? entry.rightPath : (!entry.leftPath.isEmpty() ? entry.leftPath : entry.rightPath);
    QAction* revealAct = menu.addAction(text("在资源管理器中显示"));
    revealAct->setEnabled(!revealPath.isEmpty());
    connect(revealAct, &QAction::triggered, this, [revealPath]() {
        QProcess::startDetached(QStringLiteral("explorer.exe"),
                                {QStringLiteral("/select,") + QDir::toNativeSeparators(revealPath)});
    });
}

void FolderCompareDialog::applyFilter(int)
{
    refreshTable();
    for (int i = 0; i < 3; ++i) filterActions_[i]->setChecked(filterCombo_->currentIndex() == i);
    if (!entries_.isEmpty()) {
        statusLabel_->setText(text("当前显示 ")
                              + QString::number(model_->visibleFileCount())
                              + text(" / ")
                              + QString::number(entries_.size())
                              + text(" 个结果。"));
    }
}

void FolderCompareDialog::refreshTable()
{
    model_->setFilter(filterCombo_->currentIndex());
    pairedResults_->setEmptyText(
        !entries_.isEmpty() && filterCombo_->currentIndex() != 0 && model_->rowCount() == 0
            ? text("当前筛选没有匹配结果")
            : text("没有可显示的比较结果"));
    pairedResults_->refreshNavigation();
    updateCopyButtons();
}

QVector<int> FolderCompareDialog::indicesUnderDir(const QString& dirRel) const
{
    QVector<int> matched;
    const QString norm = QDir::fromNativeSeparators(dirRel.trimmed());
    if (norm.isEmpty()) return matched;
    const QString prefix = norm.endsWith(QLatin1Char('/')) ? norm : (norm + QLatin1Char('/'));
    for (int i = 0; i < entries_.size(); ++i) {
        const foldercompare::FolderEntry& entry = entries_.at(i);
        if (entry.isDirectory || !model_->matchesEntry(entry)) continue;
        const QString rel = QDir::fromNativeSeparators(entry.relativePath);
        if (rel.startsWith(prefix, Qt::CaseInsensitive)) {
            matched.append(i);
        }
    }
    return matched;
}

QVector<int> FolderCompareDialog::selectedIndices() const
{
    QVector<int> result;
    if (!table_->selectionModel()) return result;
    QSet<int> seen;
    const QModelIndexList selectedRows = table_->selectionModel()->selectedRows();
    for (const QModelIndex& index : selectedRows) {
        const int entryIndex = index.data(Qt::UserRole).toInt();
        if (entryIndex >= 0 && entryIndex < entries_.size()) {
            const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
            if (entry.isDirectory) {
                for (int childIdx : indicesUnderDir(entry.relativePath)) {
                    if (!seen.contains(childIdx)) {
                        seen.insert(childIdx);
                        result.append(childIdx);
                    }
                }
            } else if (!seen.contains(entryIndex)) {
                seen.insert(entryIndex);
                result.append(entryIndex);
            }
            continue;
        }
        const QString dirRel = index.data(Qt::UserRole + 2).toString();
        if (!dirRel.isEmpty()) {
            for (int childIdx : indicesUnderDir(dirRel)) {
                if (!seen.contains(childIdx)) {
                    seen.insert(childIdx);
                    result.append(childIdx);
                }
            }
        }
    }
    return result;
}

int FolderCompareDialog::selectNewer(bool rightSide)
{
    if (!table_ || !table_->selectionModel() || !model_) return 0;
    table_->clearSelection();
    int matched = 0;
    const foldercompare::EntryStatus wanted = rightSide
        ? foldercompare::RightNewer : foldercompare::LeftNewer;
    const qint64 tolMs = syncToleranceMs();
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.isDirectory) continue;
        bool isNewer = (e.status == wanted);
        if (!isNewer && e.status == foldercompare::Different
            && e.leftModifiedMs >= 0 && e.rightModifiedMs >= 0) {
            isNewer = rightSide
                ? (e.rightModifiedMs - e.leftModifiedMs > tolMs)
                : (e.leftModifiedMs - e.rightModifiedMs > tolMs);
        }
        if (isNewer) {
            table_->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    statusLabel_->setText(
        text("已选中 %1 个%2较新文件。").arg(matched).arg(rightSide ? text("右侧") : text("左侧")));
    updateCopyButtons();
    return matched;
}

int FolderCompareDialog::selectOrphans(bool rightSide)
{
    if (!table_ || !table_->selectionModel() || !model_) return 0;
    table_->clearSelection();
    int matched = 0;
    const foldercompare::EntryStatus wanted = rightSide
        ? foldercompare::RightOnly : foldercompare::LeftOnly;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int idx = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.status == wanted) {
            table_->selectionModel()->select(
                model_->index(r, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
            ++matched;
        }
    }
    statusLabel_->setText(
        text("已选中 %1 个%2孤立项。").arg(matched).arg(rightSide ? text("右侧") : text("左侧")));
    updateCopyButtons();
    return matched;
}
