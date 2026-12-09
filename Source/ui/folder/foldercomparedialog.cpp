#include "foldercomparedialog.h"

#include "apptheme.h"
#include "archivecomparer.h"
#include "asynctaskhost.h"
#include "folderfilterbar.h"
#include "folderrename.h"
#include "folderreport.h"
#include "foldersync.h"
#include "pairedresultview.h"
#include "printbus.h"
#include "responsivecommandbar.h"
#include "workflowux.h"

#include <QAbstractTableModel>
#include <QAction>
#include <QCheckBox>
#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QMutex>
#include <QMutexLocker>
#include <QWaitCondition>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QStyle>
#include <QSpinBox>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QStringList splitPatterns(const QString& value)
{
    QStringList patterns;
    const QStringList parts = value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (int i = 0; i < parts.size(); ++i) {
        const QString pattern = parts.at(i).trimmed();
        if (!pattern.isEmpty()) {
            patterns.append(pattern);
        }
    }
    return patterns;
}

QString formatSize(qint64 bytes)
{
    if (bytes < 0) {
        return text("-");
    }
    const double value = static_cast<double>(bytes);
    if (bytes >= 1024ll * 1024ll * 1024ll) {
        return QString::number(value / 1024.0 / 1024.0 / 1024.0, 'f', 2) + text(" GB");
    }
    if (bytes >= 1024ll * 1024ll) {
        return QString::number(value / 1024.0 / 1024.0, 'f', 2) + text(" MB");
    }
    if (bytes >= 1024ll) {
        return QString::number(value / 1024.0, 'f', 2) + text(" KB");
    }
    return QString::number(bytes) + text(" B");
}

QString formatTime(qint64 modifiedMs)
{
    return modifiedMs < 0
        ? text("-")
        : QDateTime::fromMSecsSinceEpoch(modifiedMs)
              .toString(text("yyyy-MM-dd HH:mm:ss"));
}

class BatchRenameDialog final : public QDialog {
public:
    BatchRenameDialog(const QVector<foldercompare::FolderEntry>& entries,
                      bool onRight,
                      const QString& leftRoot,
                      const QString& rightRoot,
                      QWidget* parent)
        : QDialog(parent),
          entries_(entries),
          onRight_(onRight),
          leftRoot_(leftRoot),
          rightRoot_(rightRoot)
    {
        setObjectName(QStringLiteral("batchRenameDialog"));
        setWindowTitle(onRight ? text("批量重命名右侧文件") : text("批量重命名左侧文件"));
        resize(720, 480);

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(12, 12, 12, 12);
        root->setSpacing(8);

        auto* form = new QGridLayout();
        form->setHorizontalSpacing(8);
        form->setVerticalSpacing(6);

        findEdit_ = new QLineEdit(this);
        findEdit_->setObjectName(QStringLiteral("batchRenameFind"));
        findEdit_->setPlaceholderText(text("要查找的文本或正则"));
        replaceEdit_ = new QLineEdit(this);
        replaceEdit_->setObjectName(QStringLiteral("batchRenameReplace"));
        replaceEdit_->setPlaceholderText(text("替换为"));
        regexCheck_ = new QCheckBox(text("使用正则"), this);
        regexCheck_->setObjectName(QStringLiteral("batchRenameRegex"));
        caseCheck_ = new QCheckBox(text("区分大小写"), this);
        caseCheck_->setObjectName(QStringLiteral("batchRenameCaseSensitive"));

        prefixEdit_ = new QLineEdit(this);
        prefixEdit_->setObjectName(QStringLiteral("batchRenamePrefix"));
        prefixEdit_->setPlaceholderText(text("前缀"));
        suffixEdit_ = new QLineEdit(this);
        suffixEdit_->setObjectName(QStringLiteral("batchRenameSuffix"));
        suffixEdit_->setPlaceholderText(text("后缀（扩展名前）"));

        caseCombo_ = new QComboBox(this);
        caseCombo_->setObjectName(QStringLiteral("batchRenameCase"));
        caseCombo_->addItems({text("保持大小写"), text("全部小写"), text("全部大写")});
        includeExtCheck_ = new QCheckBox(text("包含扩展名"), this);
        includeExtCheck_->setObjectName(QStringLiteral("batchRenameIncludeExt"));

        numberCheck_ = new QCheckBox(text("追加序号"), this);
        numberCheck_->setObjectName(QStringLiteral("batchRenameNumber"));
        startSpin_ = new QSpinBox(this);
        startSpin_->setObjectName(QStringLiteral("batchRenameStart"));
        startSpin_->setRange(0, 999999);
        startSpin_->setValue(1);
        startSpin_->setPrefix(text("起始 "));
        widthSpin_ = new QSpinBox(this);
        widthSpin_->setObjectName(QStringLiteral("batchRenameWidth"));
        widthSpin_->setRange(1, 6);
        widthSpin_->setValue(3);
        widthSpin_->setPrefix(text("位数 "));

        form->addWidget(new QLabel(text("查找："), this), 0, 0);
        form->addWidget(findEdit_, 0, 1);
        form->addWidget(new QLabel(text("替换："), this), 0, 2);
        form->addWidget(replaceEdit_, 0, 3);
        form->addWidget(regexCheck_, 0, 4);
        form->addWidget(caseCheck_, 0, 5);

        form->addWidget(new QLabel(text("前缀："), this), 1, 0);
        form->addWidget(prefixEdit_, 1, 1);
        form->addWidget(new QLabel(text("后缀："), this), 1, 2);
        form->addWidget(suffixEdit_, 1, 3);
        form->addWidget(caseCombo_, 1, 4);
        form->addWidget(includeExtCheck_, 1, 5);

        auto* seqRow = new QHBoxLayout();
        seqRow->setSpacing(8);
        seqRow->addWidget(numberCheck_);
        seqRow->addWidget(startSpin_);
        seqRow->addWidget(widthSpin_);
        seqRow->addStretch();
        form->addLayout(seqRow, 2, 0, 1, 6);
        root->addLayout(form);

        previewTable_ = new QTableWidget(0, 4, this);
        previewTable_->setObjectName(QStringLiteral("batchRenamePreview"));
        previewTable_->setHorizontalHeaderLabels(
            {text("相对路径"), text("原文件名"), text("新文件名"), text("状态")});
        previewTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        previewTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        previewTable_->verticalHeader()->setVisible(false);
        previewTable_->horizontalHeader()->setStretchLastSection(true);
        previewTable_->setColumnWidth(0, 220);
        previewTable_->setColumnWidth(1, 160);
        previewTable_->setColumnWidth(2, 180);
        root->addWidget(previewTable_, 1);

        statusLabel_ = new QLabel(this);
        statusLabel_->setObjectName(QStringLiteral("batchRenameStatus"));
        statusLabel_->setWordWrap(true);
        root->addWidget(statusLabel_);

        auto* btnRow = new QHBoxLayout();
        btnRow->addStretch();
        cancelBtn_ = new QPushButton(text("取消"), this);
        acceptBtn_ = new QPushButton(text("执行重命名"), this);
        acceptBtn_->setObjectName(QStringLiteral("batchRenameAccept"));
        acceptBtn_->setDefault(true);
        btnRow->addWidget(cancelBtn_);
        btnRow->addWidget(acceptBtn_);
        root->addLayout(btnRow);

        const auto refresh = [this]() { updatePreview(); };
        connect(findEdit_, &QLineEdit::textChanged, this, refresh);
        connect(replaceEdit_, &QLineEdit::textChanged, this, refresh);
        connect(prefixEdit_, &QLineEdit::textChanged, this, refresh);
        connect(suffixEdit_, &QLineEdit::textChanged, this, refresh);
        connect(regexCheck_, &QCheckBox::toggled, this, refresh);
        connect(caseCheck_, &QCheckBox::toggled, this, refresh);
        connect(includeExtCheck_, &QCheckBox::toggled, this, refresh);
        connect(numberCheck_, &QCheckBox::toggled, this, refresh);
        connect(caseCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, refresh);
        connect(startSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, refresh);
        connect(widthSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, refresh);
        connect(cancelBtn_, &QPushButton::clicked, this, &QDialog::reject);
        connect(acceptBtn_, &QPushButton::clicked, this, &QDialog::accept);
        updatePreview();
    }

    const folderoperation::Plan& plan() const { return plan_; }

private:
    void updatePreview()
    {
        folderrename::Rule rule;
        rule.find = findEdit_->text();
        rule.replace = replaceEdit_->text();
        rule.useRegex = regexCheck_->isChecked();
        rule.caseSensitive = caseCheck_->isChecked();
        rule.prefix = prefixEdit_->text();
        rule.suffix = suffixEdit_->text();
        rule.caseMode = static_cast<folderrename::CaseMode>(caseCombo_->currentIndex());
        rule.addNumber = numberCheck_->isChecked();
        rule.startNumber = startSpin_->value();
        rule.numberWidth = widthSpin_->value();
        rule.includeExt = includeExtCheck_->isChecked();

        startSpin_->setEnabled(rule.addNumber);
        widthSpin_->setEnabled(rule.addNumber);

        QVector<folderrename::Item> items;
        QString error;
        const bool valid = folderrename::buildPlan(
            entries_, onRight_, leftRoot_, rightRoot_, rule, &items, &plan_, &error);

        previewTable_->setRowCount(items.size());
        const bool dark = palette().color(QPalette::Base).lightnessF() < 0.5;
        for (int i = 0; i < items.size(); ++i) {
            const folderrename::Item& item = items.at(i);
            previewTable_->setItem(i, 0, new QTableWidgetItem(item.relativePath));
            previewTable_->setItem(i, 1, new QTableWidgetItem(item.oldName));
            previewTable_->setItem(i, 2, new QTableWidgetItem(item.newName));
            const QString state = !item.error.isEmpty()
                ? item.error
                : (item.changed ? text("待重命名") : text("无变化"));
            auto* stateItem = new QTableWidgetItem(state);
            if (!item.error.isEmpty()) {
                stateItem->setForeground(dark ? QColor(248, 113, 113) : QColor(185, 28, 28));
            } else if (item.changed) {
                stateItem->setForeground(dark ? QColor(96, 165, 250) : QColor(15, 108, 189));
            }
            previewTable_->setItem(i, 3, stateItem);
        }

        if (valid) {
            statusLabel_->setText(
                text("共 %1 个文件，其中 %2 个将被重命名；目标已存在时会停止，不会覆盖。")
                    .arg(items.size()).arg(plan_.operations.size()));
            acceptBtn_->setEnabled(true);
        } else {
            statusLabel_->setText(error);
            acceptBtn_->setEnabled(false);
        }
    }

    QVector<foldercompare::FolderEntry> entries_;
    bool onRight_ = false;
    QString leftRoot_;
    QString rightRoot_;
    folderoperation::Plan plan_;
    QLineEdit* findEdit_ = nullptr;
    QLineEdit* replaceEdit_ = nullptr;
    QLineEdit* prefixEdit_ = nullptr;
    QLineEdit* suffixEdit_ = nullptr;
    QCheckBox* regexCheck_ = nullptr;
    QCheckBox* caseCheck_ = nullptr;
    QCheckBox* includeExtCheck_ = nullptr;
    QCheckBox* numberCheck_ = nullptr;
    QComboBox* caseCombo_ = nullptr;
    QSpinBox* startSpin_ = nullptr;
    QSpinBox* widthSpin_ = nullptr;
    QTableWidget* previewTable_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* cancelBtn_ = nullptr;
    QPushButton* acceptBtn_ = nullptr;
};

} // namespace

class FolderResultModel : public QAbstractTableModel {
public:
    struct Row {
        int entryIndex;
        QString path;
        int depth;
        bool directory;
    };

    FolderResultModel(QVector<foldercompare::FolderEntry>* entries,
                      QObject* parent)
        : QAbstractTableModel(parent),
          entries_(entries),
          filter_(0),
          sortColumn_(0),
          sortOrder_(Qt::AscendingOrder),
          structured_(true)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : rows_.size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 8;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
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
            if (role == Qt::UserRole) {
                return -1;
            }
            if (role == Qt::UserRole + 2) {
                return row.path;
            }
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
        if (role == Qt::UserRole) {
            return entryIndex;
        }
        if (role == Qt::UserRole + 1) {
            return entry.status != foldercompare::Equal;
        }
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

    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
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

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override
    {
        if (column < 0 || column >= 8) {
            return;
        }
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

    void setFilter(int filter)
    {
        if (filter_ == filter) return;
        beginResetModel();
        filter_ = filter;
        rebuildRows();
        endResetModel();
    }

    void setQuickFilter(const QString& pattern)
    {
        const QString trimmed = pattern.trimmed();
        if (quickFilter_ == trimmed) return;
        beginResetModel();
        quickFilter_ = trimmed;
        rebuildRows();
        endResetModel();
    }

    void setTimestampToleranceMs(qint64 toleranceMs)
    {
        const qint64 clamped = qMax<qint64>(0, toleranceMs);
        if (timestampToleranceMs_ == clamped) return;
        timestampToleranceMs_ = clamped;
        if (!rows_.isEmpty()) {
            emit dataChanged(index(0, 6), index(rows_.size() - 1, 6));
        }
    }

    void replaceEntries(const QVector<foldercompare::FolderEntry>& entries)
    {
        beginResetModel();
        *entries_ = entries;
        rebuildRows();
        endResetModel();
    }

    void refreshModel()
    {
        beginResetModel();
        rebuildRows();
        endResetModel();
    }

    void setStructured(bool structured)
    {
        if (structured_ == structured) {
            return;
        }
        beginResetModel();
        structured_ = structured;
        rebuildRows();
        endResetModel();
    }

    void expandAll()
    {
        beginResetModel();
        collapsedDirectories_.clear();
        rebuildRows();
        endResetModel();
    }

    void collapseAll()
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

    bool toggleDirectory(int row)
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

    int visibleFileCount() const
    {
        int count = 0;
        for (const Row& row : rows_) {
            count += row.directory ? 0 : 1;
        }
        return count;
    }

    bool matchesEntry(const foldercompare::FolderEntry& entry) const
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
        case 1:
            return entry.status != foldercompare::Equal;
        case 2:
            return entry.status == foldercompare::Equal;
        case 3:
            return entry.status == foldercompare::LeftOnly;
        case 4:
            return entry.status == foldercompare::RightOnly;
        case 5:
            return entry.status == foldercompare::ReadError;
        case 6:
            return entry.status == foldercompare::LeftNewer;
        case 7:
            return entry.status == foldercompare::RightNewer;
        default:
            return true;
        }
    }

private:
    QVariant value(const foldercompare::FolderEntry& entry, int column) const
    {
        switch (column) {
        case 0:
            return foldercompare::statusName(entry.status);
        case 1:
            return entry.relativePath;
        case 2:
            return formatSize(entry.leftSize);
        case 3:
            return formatSize(entry.rightSize);
        case 4:
            return formatTime(entry.leftModifiedMs);
        case 5:
            return formatTime(entry.rightModifiedMs);
        case 6:
            return foldersync::actionName(
                foldersync::recommendedAction(entry, timestampToleranceMs_));
        case 7:
            return entry.detail;
        default:
            return QVariant();
        }
    }

    static QString parentDir(const QString& relPath)
    {
        const int slash = relPath.lastIndexOf(QLatin1Char('/'));
        return slash > 0 ? relPath.left(slash) : QString();
    }

    QSet<QString> directoryPaths() const
    {
        QSet<QString> directories;
        for (int i = 0; i < entries_->size(); ++i) {
            if (!matchesEntry(entries_->at(i))) {
                continue;
            }
            QString cur = parentDir(QDir::fromNativeSeparators(entries_->at(i).relativePath));
            while (!cur.isEmpty() && !directories.contains(cur)) {
                directories.insert(cur);
                cur = parentDir(cur);
            }
        }
        return directories;
    }

    void rebuildRows()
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
            if (!matchesEntry(entries_->at(i))) {
                continue;
            }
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

    void appendTree(const QString& parent,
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

    bool entryLess(int leftIndex, int rightIndex) const
    {
        const foldercompare::FolderEntry& leftEntry = entries_->at(leftIndex);
        const foldercompare::FolderEntry& rightEntry = entries_->at(rightIndex);
        int comparison = 0;
        const auto compareInteger = [](qint64 leftValue, qint64 rightValue) {
            return leftValue < rightValue ? -1 : leftValue > rightValue ? 1 : 0;
        };
        switch (sortColumn_) {
        case 2:
            comparison = compareInteger(leftEntry.leftSize, rightEntry.leftSize);
            break;
        case 3:
            comparison = compareInteger(leftEntry.rightSize, rightEntry.rightSize);
            break;
        case 4:
            comparison = compareInteger(leftEntry.leftModifiedMs,
                                        rightEntry.leftModifiedMs);
            break;
        case 5:
            comparison = compareInteger(leftEntry.rightModifiedMs,
                                        rightEntry.rightModifiedMs);
            break;
        default:
            comparison = QString::localeAwareCompare(
                value(leftEntry, sortColumn_).toString(),
                value(rightEntry, sortColumn_).toString());
            break;
        }
        return sortOrder_ == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
    }

    void sortRows()
    {
        std::stable_sort(rows_.begin(), rows_.end(),
                         [this](const Row& left, const Row& right) {
            return entryLess(left.entryIndex, right.entryIndex);
        });
    }

    QVector<foldercompare::FolderEntry>* entries_;
    QVector<Row> rows_;
    int filter_;
    QString quickFilter_;
    qint64 timestampToleranceMs_ = 0;
    int sortColumn_;
    Qt::SortOrder sortOrder_;
    bool structured_;
    QSet<QString> collapsedDirectories_;
};

struct FolderCompareDialog::OperationPauseGate {
    QMutex mutex;
    QWaitCondition cv;
    std::atomic_bool paused{false};
    std::atomic_bool canceled{false};

    void requestPause()
    {
        QMutexLocker locker(&mutex);
        paused.store(true, std::memory_order_release);
    }

    void resume()
    {
        QMutexLocker locker(&mutex);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }

    void cancel()
    {
        QMutexLocker locker(&mutex);
        canceled.store(true, std::memory_order_release);
        paused.store(false, std::memory_order_release);
        cv.wakeAll();
    }
};

bool FolderCompareDialog::busy() const
{
    return (compareTaskHost_ && compareTaskHost_->isRunning())
        || (operationTaskHost_ && operationTaskHost_->isRunning())
        || (snapshotTaskHost_ && snapshotTaskHost_->isRunning());
}

qint64 FolderCompareDialog::syncToleranceMs() const
{
    return static_cast<qint64>(modifiedTimeToleranceSpin_
                                   ? modifiedTimeToleranceSpin_->value()
                                   : 0) * 1000ll;
}

bool FolderCompareDialog::canRecompare() const
{
    return recompareAction_ && recompareAction_->isEnabled();
}

QString FolderCompareDialog::inputPath(bool rightSide) const
{
    return (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
}

void FolderCompareDialog::setInputPath(bool rightSide, const QString& path)
{
    if (!busy()) (rightSide ? rightEdit_ : leftEdit_)->setText(path);
}

QJsonObject FolderCompareDialog::sessionState() const
{
    QJsonObject state{
        {QStringLiteral("folderLeftPath"), leftEdit_->text()},
        {QStringLiteral("folderRightPath"), rightEdit_->text()},
        {QStringLiteral("folderIncludePatterns"), includeEdit_->text()},
        {QStringLiteral("folderExcludePatterns"), excludeEdit_->text()},
        {QStringLiteral("folderExactContent"), exactCheck_->isChecked()},
        {QStringLiteral("folderIncludeHidden"), hiddenCheck_->isChecked()},
        {QStringLiteral("folderCompareEmptyDirs"), emptyDirsCheck_->isChecked()},
        {QStringLiteral("folderCompareModifiedTime"), modifiedTimeCheck_->isChecked()},
        {QStringLiteral("folderIgnoreDstHour"), ignoreDstCheck_->isChecked()},
        {QStringLiteral("folderCompareRules"), rulesCompareCheck_->isChecked()},
        {QStringLiteral("folderExpandArchives"), expandArchivesCheck_->isChecked()},
        {QStringLiteral("folderSyncBackup"), syncBackupCheck_->isChecked()},
        {QStringLiteral("folderModifiedTimeTolerance"), modifiedTimeToleranceSpin_->value()}
    };
    if (rulesCompareCheck_->isChecked()) {
        state.insert(QStringLiteral("folderRulesIgnoreWs"), rulesIgnoreWsCheck_->isChecked());
        state.insert(QStringLiteral("folderRulesIgnoreCase"), rulesIgnoreCaseCheck_->isChecked());
        state.insert(QStringLiteral("folderRulesIgnoreEol"), rulesIgnoreEolCheck_->isChecked());
        state.insert(QStringLiteral("folderRulesIgnoreComments"), rulesIgnoreCommentsCheck_->isChecked());
    }
    if (quickFilterEdit_ && !quickFilterEdit_->text().isEmpty()) {
        state.insert(QStringLiteral("folderQuickFilter"), quickFilterEdit_->text());
    }
    if (syncOperationCombo_ && syncOperationCombo_->currentIndex() > 0) {
        state.insert(QStringLiteral("folderSyncOperation"), syncOperationCombo_->currentIndex());
    }
    return state;
}

bool FolderCompareDialog::restoreState(const QJsonObject& state, QString* error)
{
    if (busy()) {
        if (error) *error = text("文件夹任务仍在运行，请等待结束后再恢复会话。");
        return false;
    }
    leftEdit_->setText(state.value(QStringLiteral("folderLeftPath")).toString());
    rightEdit_->setText(state.value(QStringLiteral("folderRightPath")).toString());
    includeEdit_->setText(state.value(QStringLiteral("folderIncludePatterns")).toString());
    excludeEdit_->setText(state.value(QStringLiteral("folderExcludePatterns")).toString());
    exactCheck_->setChecked(state.value(QStringLiteral("folderExactContent")).toBool());
    hiddenCheck_->setChecked(state.contains(QStringLiteral("folderIncludeHidden"))
                                 ? state.value(QStringLiteral("folderIncludeHidden")).toBool()
                                 : true);
    emptyDirsCheck_->setChecked(state.value(QStringLiteral("folderCompareEmptyDirs")).toBool(false));
    modifiedTimeCheck_->setChecked(state.value(QStringLiteral("folderCompareModifiedTime")).toBool());
    ignoreDstCheck_->setChecked(state.value(QStringLiteral("folderIgnoreDstHour")).toBool(false));
    rulesCompareCheck_->setChecked(state.value(QStringLiteral("folderCompareRules")).toBool(false));
    if (rulesIgnoreWsCheck_) {
        rulesIgnoreWsCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreWs")).toBool(true));
    }
    if (rulesIgnoreCaseCheck_) {
        rulesIgnoreCaseCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreCase")).toBool(false));
    }
    if (rulesIgnoreEolCheck_) {
        rulesIgnoreEolCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreEol")).toBool(true));
    }
    if (rulesIgnoreCommentsCheck_) {
        rulesIgnoreCommentsCheck_->setChecked(state.value(QStringLiteral("folderRulesIgnoreComments")).toBool(false));
    }
    expandArchivesCheck_->setChecked(state.value(QStringLiteral("folderExpandArchives")).toBool(false));
    syncBackupCheck_->setChecked(state.value(QStringLiteral("folderSyncBackup")).toBool(syncFocusedMode_));
    modifiedTimeToleranceSpin_->setValue(state.value(QStringLiteral("folderModifiedTimeTolerance")).toInt());
    if (quickFilterEdit_) {
        quickFilterEdit_->setText(state.value(QStringLiteral("folderQuickFilter")).toString());
    }
    if (syncOperationCombo_ && state.contains(QStringLiteral("folderSyncOperation"))) {
        const int idx = state.value(QStringLiteral("folderSyncOperation")).toInt(0);
        if (idx >= 0 && idx < syncOperationCombo_->count()) {
            syncOperationCombo_->setCurrentIndex(idx);
        }
    }
    return true;
}

void FolderCompareDialog::setDropStatus(const QString& message)
{
    statusLabel_->setText(message);
}

bool FolderCompareDialog::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("文件夹任务正在运行，请等待任务结束后再替换输入。"));
    return true;
}

std::optional<bool> FolderCompareDialog::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {table_, leftEdit_, leftButton_},
        {pairedResults_->rightView(), rightEdit_, rightButton_});
}

void FolderCompareDialog::dropFolders(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop()) return;
    if (paths.isEmpty() || paths.size() > 2 ||
        !std::all_of(paths.cbegin(), paths.cend(), [](const QString& path) {
            return QFileInfo(path).isDir();
        })) {
        setDropStatus(text("请拖入一个或两个本地文件夹。"));
        return;
    }
    if (paths.size() == 2) {
        setInputPath(false, paths.first());
        setInputPath(true, paths.last());
    } else {
        const bool right = side.value_or(!inputPath(false).isEmpty() && inputPath(true).isEmpty());
        if (busy()) return;
        setInputPath(right, paths.first());
    }
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
}

void FolderCompareDialog::recompare()
{
    if (canRecompare()) recompareAction_->trigger();
}

FolderCompareDialog::FolderCompareDialog(QWidget* parent, const workflowux::AppMenus& menus)
    : QDialog(parent),
      leftEdit_(new QLineEdit(this)),
      rightEdit_(new QLineEdit(this)),
      includeEdit_(new QLineEdit(text("*"), this)),
      excludeEdit_(new QLineEdit(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      exactCheck_(new QCheckBox(text("精确比较文件内容"), this)),
      hiddenCheck_(new QCheckBox(text("包含隐藏文件"), this)),
      emptyDirsCheck_(new QCheckBox(text("比较空目录"), this)),
      modifiedTimeCheck_(new QCheckBox(text("比较修改时间"), this)),
      ignoreDstCheck_(new QCheckBox(text("忽略夏令时 1 小时时差"), this)),
      rulesCompareCheck_(new QCheckBox(text("按文本规则比较内容"), this)),
      rulesIgnoreWsCheck_(new QCheckBox(text("忽略空白"), this)),
      rulesIgnoreCaseCheck_(new QCheckBox(text("忽略大小写"), this)),
      rulesIgnoreEolCheck_(new QCheckBox(text("忽略行尾"), this)),
      rulesIgnoreCommentsCheck_(new QCheckBox(text("忽略注释"), this)),
      expandArchivesCheck_(new QCheckBox(text("原地展开归档（.zip / .tar / .7z / .rar）"), this)),
      modifiedTimeToleranceSpin_(new QSpinBox(this)),
      filterBar_(new FolderFilterBar(this)),
      quickFilterEdit_(filterBar_->lineEdit()),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      filterCombo_(new QComboBox(this)),
      exportButton_(new QPushButton(text("导出"), this)),
      copyToLeftButton_(new QPushButton(text("复制到左侧"), this)),
      copyToRightButton_(new QPushButton(text("复制到右侧"), this)),
      moveToLeftButton_(new QPushButton(text("移动到左侧"), this)),
      moveToRightButton_(new QPushButton(text("移动到右侧"), this)),
      deleteLeftButton_(new QPushButton(text("删除左侧"), this)),
      deleteRightButton_(new QPushButton(text("删除右侧"), this)),
      renameLeftButton_(new QPushButton(text("重命名左侧"), this)),
      renameRightButton_(new QPushButton(text("重命名右侧"), this)),
      touchButton_(new QPushButton(text("修改时间..."), this)),
      pauseOperationsButton_(new QPushButton(text("暂停操作"), this)),
      retryOperationsButton_(new QPushButton(text("重试失败项"), this)),
      resumeOperationsButton_(new QPushButton(text("恢复未完成任务"), this)),
      discardRecoveryButton_(new QPushButton(text("放弃恢复"), this)),
      syncButton_(new QPushButton(text("文件夹同步"), this)),
      syncPanel_(new QWidget(this)),
      syncOperationCombo_(new QComboBox(this)),
      syncSummaryLabel_(new QLabel(this)),
      syncAcceptButton_(new QPushButton(text("接受预览"), this)),
      syncCancelPreviewButton_(new QPushButton(text("取消预览"), this)),
      syncNowButton_(new QPushButton(text("立即同步"), this)),
      syncDecisionTree_(new QTreeWidget(this)),
      syncConflictBar_(new QWidget(this)),
      syncBackupCheck_(new QCheckBox(text("覆盖或删除前自动版本化备份（.compare_backup）"), this)),
      allButton_(new QPushButton(text("全部"), this)),
      differencesButton_(new QPushButton(text("差异"), this)),
      sameButton_(new QPushButton(text("相同"), this)),
      structureButton_(new QPushButton(text("结构"), this)),
      filtersButton_(new QPushButton(text("过滤"), this)),
      expandButton_(new QPushButton(text("展开"), this)),
      collapseButton_(new QPushButton(text("折叠"), this)),
      refreshButton_(new QPushButton(text("刷新"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      logView_(new QPlainTextEdit(this)),
      advancedButton_(new QToolButton(this)),
      advancedWidget_(new QWidget(this)),
      pairedResults_(new PairedResultView(this)),
      table_(0),
      model_(0),
      compareTaskHost_(new comparetask::AsyncTaskHost(this)),
      operationTaskHost_(new comparetask::AsyncTaskHost(this)),
      snapshotTaskHost_(new comparetask::AsyncTaskHost(this)),
      refreshAfterOperation_(false),
      syncPreviewAccepted_(false),
      operationPaused_(false)
{
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个文件夹。"), this, false);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    qRegisterMetaType<QVector<foldercompare::FolderEntry> >(
        "QVector<foldercompare::FolderEntry>");

    setWindowTitle(text("递归文件夹比较"));
    resize(1080, 700);
    setMinimumSize(760, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setPlaceholderText(text("左侧文件夹 A"));
    rightEdit_->setPlaceholderText(text("右侧文件夹 B"));
    leftEdit_->setObjectName(QStringLiteral("folderLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("folderRightPath"));
    leftButton_->setObjectName(QStringLiteral("folderLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("folderRightBrowse"));
    includeEdit_->setObjectName(QStringLiteral("folderIncludePatterns"));
    excludeEdit_->setObjectName(QStringLiteral("folderExcludePatterns"));
    exactCheck_->setObjectName(QStringLiteral("folderExactContent"));
    hiddenCheck_->setObjectName(QStringLiteral("folderIncludeHidden"));
    emptyDirsCheck_->setObjectName(QStringLiteral("folderCompareEmptyDirs"));
    startButton_->setObjectName(QStringLiteral("folderStartButton"));
    cancelButton_->setObjectName(QStringLiteral("folderCancelButton"));
    filterCombo_->setObjectName(QStringLiteral("folderFilter"));
    exportButton_->setObjectName(QStringLiteral("folderExportButton"));
    copyToLeftButton_->setObjectName(QStringLiteral("folderCopyToLeftButton"));
    copyToRightButton_->setObjectName(QStringLiteral("folderCopyToRightButton"));
    moveToLeftButton_->setObjectName(QStringLiteral("folderMoveToLeftButton"));
    moveToRightButton_->setObjectName(QStringLiteral("folderMoveToRightButton"));
    deleteLeftButton_->setObjectName(QStringLiteral("folderDeleteLeftButton"));
    deleteRightButton_->setObjectName(QStringLiteral("folderDeleteRightButton"));
    renameLeftButton_->setObjectName(QStringLiteral("folderRenameLeftButton"));
    renameRightButton_->setObjectName(QStringLiteral("folderRenameRightButton"));
    pauseOperationsButton_->setObjectName(QStringLiteral("folderPauseOperationsButton"));
    retryOperationsButton_->setObjectName(QStringLiteral("folderRetryOperationsButton"));
    resumeOperationsButton_->setObjectName(QStringLiteral("folderResumeOperationsButton"));
    discardRecoveryButton_->setObjectName(QStringLiteral("folderDiscardRecoveryButton"));
    syncButton_->setObjectName(QStringLiteral("folderSyncButton"));
    syncPanel_->setObjectName(QStringLiteral("folderSyncPreview"));
    syncOperationCombo_->setObjectName(QStringLiteral("folderSyncOperation"));
    syncSummaryLabel_->setObjectName(QStringLiteral("folderSyncSummary"));
    syncAcceptButton_->setObjectName(QStringLiteral("folderSyncAccept"));
    syncCancelPreviewButton_->setObjectName(QStringLiteral("folderSyncCancelPreview"));
    syncNowButton_->setObjectName(QStringLiteral("folderSyncNow"));
    allButton_->setObjectName(QStringLiteral("folderShowAllButton"));
    differencesButton_->setObjectName(QStringLiteral("folderShowDifferencesButton"));
    sameButton_->setObjectName(QStringLiteral("folderShowSameButton"));
    structureButton_->setObjectName(QStringLiteral("folderStructureButton"));
    filtersButton_->setObjectName(QStringLiteral("folderFiltersButton"));
    expandButton_->setObjectName(QStringLiteral("folderExpandButton"));
    collapseButton_->setObjectName(QStringLiteral("folderCollapseButton"));
    refreshButton_->setObjectName(QStringLiteral("folderRefreshButton"));
    logView_->setObjectName(QStringLiteral("folderLog"));
    logView_->setReadOnly(true);
    logView_->setMaximumBlockCount(1000);
    logView_->setMaximumHeight(82);
    logView_->setPlaceholderText(text("比较与文件操作日志"));
    logView_->hide();
    logToggleButton_ = new QToolButton(this);
    logToggleButton_->setObjectName(QStringLiteral("folderLogToggle"));
    logToggleButton_->setCheckable(true);
    logToggleButton_->setAutoRaise(true);
    logToggleButton_->setText(text("日志 (0) ▴"));
    logToggleButton_->setToolTip(text("展开或收起底部操作日志抽屉"));
    sessionStatusBar->addIndicator(logToggleButton_);
    const auto updateLogToggle = [this]() {
        const int count = logView_->document()->isEmpty()
            ? 0
            : logView_->document()->blockCount();
        const bool open = logView_->isVisible();
        logToggleButton_->setChecked(open);
        logToggleButton_->setText(open
            ? text("日志 (%1) ▾").arg(count)
            : text("日志 (%1) ▴").arg(count));
    };
    connect(logToggleButton_, &QToolButton::toggled, this, [this, updateLogToggle](bool checked) {
        logView_->setVisible(checked);
        updateLogToggle();
    });
    connect(logView_, &QPlainTextEdit::textChanged, this, updateLogToggle);
    statusLabel_->setObjectName(QStringLiteral("folderStatus"));
    advancedButton_->setObjectName(QStringLiteral("folderAdvancedToggle"));
    advancedButton_->setText(text("高级选项"));
    advancedButton_->setProperty("sectionToggle", true);
    advancedButton_->setCheckable(true);
    advancedButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    advancedButton_->setArrowType(Qt::RightArrow);
    advancedWidget_->setObjectName(QStringLiteral("folderAdvancedOptions"));
    pairedResults_->setObjectName(QStringLiteral("folderPairedResults"));

    pairedResults_->setSideTitles(text("左侧文件夹 A"), text("右侧文件夹 B"));
    table_ = pairedResults_->leftView();
    table_->setObjectName(QStringLiteral("folderResults"));
    pairedResults_->rightView()->setObjectName(QStringLiteral("folderRightResults"));
    table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    pairedResults_->rightView()->setSelectionMode(QAbstractItemView::ExtendedSelection);
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    model_ = new FolderResultModel(&entries_, this);
    model_->setObjectName(QStringLiteral("folderResultsModel"));
    pairedResults_->setModel(model_);
    pairedResults_->setVisibleColumns({0, 1, 2, 4},
                                      {1, 3, 5, 6});
    modifiedTimeCheck_->setObjectName(QStringLiteral("folderCompareModifiedTime"));
    ignoreDstCheck_->setObjectName(QStringLiteral("folderIgnoreDstHour"));
    rulesCompareCheck_->setObjectName(QStringLiteral("folderCompareRules"));
    rulesIgnoreWsCheck_->setObjectName(QStringLiteral("folderRulesIgnoreWs"));
    rulesIgnoreCaseCheck_->setObjectName(QStringLiteral("folderRulesIgnoreCase"));
    rulesIgnoreEolCheck_->setObjectName(QStringLiteral("folderRulesIgnoreEol"));
    rulesIgnoreCommentsCheck_->setObjectName(QStringLiteral("folderRulesIgnoreComments"));
    rulesIgnoreWsCheck_->setChecked(true);
    rulesIgnoreCaseCheck_->setChecked(false);
    rulesIgnoreEolCheck_->setChecked(true);
    rulesIgnoreCommentsCheck_->setChecked(false);
    expandArchivesCheck_->setObjectName(QStringLiteral("folderExpandArchives"));
    syncBackupCheck_->setObjectName(QStringLiteral("folderSyncBackup"));
    modifiedTimeToleranceSpin_->setObjectName(QStringLiteral("folderModifiedTimeTolerance"));
    touchButton_->setObjectName(QStringLiteral("folderTouchButton"));
    touchButton_->setVisible(false);
    modifiedTimeToleranceSpin_->setRange(0, 315360000);
    modifiedTimeToleranceSpin_->setSuffix(text(" 秒"));
    exactCheck_->setChecked(true);
    hiddenCheck_->setChecked(true);
    emptyDirsCheck_->setChecked(false);
    filterCombo_->addItem(text("全部"));
    filterCombo_->addItem(text("仅差异和单侧"));
    filterCombo_->addItem(text("仅相同"));
    filterCombo_->addItem(text("仅左侧"));
    filterCombo_->addItem(text("仅右侧"));
    filterCombo_->addItem(text("仅读取错误"));
    filterCombo_->addItem(text("左侧较新"));
    filterCombo_->addItem(text("右侧较新"));
    filterCombo_->setVisible(false);
    for (QPushButton* button : {allButton_, differencesButton_, sameButton_}) {
        button->setCheckable(true);
        button->setAutoExclusive(true);
    }
    allButton_->setChecked(true);
    structureButton_->setCheckable(true);
    structureButton_->setChecked(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    syncOperationCombo_->addItem(text("按建议双向更新"));
    syncOperationCombo_->addItem(text("仅执行建议的 A → B"));
    syncOperationCombo_->addItem(text("仅执行建议的 B → A"));
    syncOperationCombo_->addItem(text("镜像 A → B（删除 B 侧孤立文件）"));
    syncOperationCombo_->addItem(text("镜像 B → A（删除 A 侧孤立文件）"));
    syncSummaryLabel_->setWordWrap(true);
    syncNowButton_->setEnabled(false);
    for (QPushButton* button : {pauseOperationsButton_, retryOperationsButton_,
                                resumeOperationsButton_, discardRecoveryButton_}) {
        button->setEnabled(false);
    }
    for (QPushButton* menuCommand : {
             moveToLeftButton_, moveToRightButton_,
             deleteLeftButton_, deleteRightButton_,
             renameLeftButton_, renameRightButton_,
             pauseOperationsButton_, retryOperationsButton_,
             resumeOperationsButton_, discardRecoveryButton_}) {
        menuCommand->setVisible(false);
    }

    syncDecisionTree_->setObjectName(QStringLiteral("folderSyncDecisions"));
    syncDecisionTree_->setColumnCount(3);
    syncDecisionTree_->setHeaderLabels({text("冲突文件"), text("状态"), text("裁决方式")});
    syncDecisionTree_->setRootIsDecorated(false);
    syncDecisionTree_->setMaximumHeight(130);
    syncDecisionTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    syncDecisionTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    syncDecisionTree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    syncDecisionTree_->setVisible(false);

    QHBoxLayout* conflictBarLayout = new QHBoxLayout(syncConflictBar_);
    conflictBarLayout->setContentsMargins(0, 0, 0, 0);
    conflictBarLayout->setSpacing(6);
    QLabel* conflictHint = new QLabel(text("冲突逐项裁决："), syncConflictBar_);
    QPushButton* allLeftBtn = new QPushButton(text("冲突全用左侧 (A → B)"), syncConflictBar_);
    QPushButton* allRightBtn = new QPushButton(text("冲突全用右侧 (B → A)"), syncConflictBar_);
    QPushButton* allSkipBtn = new QPushButton(text("冲突全部跳过"), syncConflictBar_);
    conflictBarLayout->addWidget(conflictHint);
    conflictBarLayout->addWidget(allLeftBtn);
    conflictBarLayout->addWidget(allRightBtn);
    conflictBarLayout->addWidget(allSkipBtn);
    conflictBarLayout->addStretch();
    syncConflictBar_->setVisible(false);
    connect(allLeftBtn, &QPushButton::clicked, this, [this]() {
        const auto mode = static_cast<foldersync::SyncMode>(syncOperationCombo_->currentIndex());
        const auto base = foldersync::buildOperationPlan(
            entries_, leftRoot_, rightRoot_, mode, syncToleranceMs());
        for (const auto& item : base.items) {
            if (item.defaultAction == foldersync::Conflict)
                syncOverrides_.insert(item.relativePath.toCaseFolded(), foldersync::CopyLeftToRight);
        }
        updateSyncPreview();
    });
    connect(allRightBtn, &QPushButton::clicked, this, [this]() {
        const auto mode = static_cast<foldersync::SyncMode>(syncOperationCombo_->currentIndex());
        const auto base = foldersync::buildOperationPlan(
            entries_, leftRoot_, rightRoot_, mode, syncToleranceMs());
        for (const auto& item : base.items) {
            if (item.defaultAction == foldersync::Conflict)
                syncOverrides_.insert(item.relativePath.toCaseFolded(), foldersync::CopyRightToLeft);
        }
        updateSyncPreview();
    });
    connect(allSkipBtn, &QPushButton::clicked, this, [this]() {
        const auto mode = static_cast<foldersync::SyncMode>(syncOperationCombo_->currentIndex());
        const auto base = foldersync::buildOperationPlan(
            entries_, leftRoot_, rightRoot_, mode, syncToleranceMs());
        for (const auto& item : base.items) {
            if (item.defaultAction == foldersync::Conflict)
                syncOverrides_.insert(item.relativePath.toCaseFolded(), foldersync::NoAction);
        }
        updateSyncPreview();
    });

    QGridLayout* syncPreviewLayout = new QGridLayout(syncPanel_);
    syncPreviewLayout->setContentsMargins(8, 6, 8, 6);
    syncPreviewLayout->setHorizontalSpacing(8);
    syncPreviewLayout->addWidget(new QLabel(text("操作"), this), 0, 0);
    syncPreviewLayout->addWidget(syncOperationCombo_, 0, 1);
    syncPreviewLayout->addWidget(syncAcceptButton_, 0, 2);
    syncPreviewLayout->addWidget(syncCancelPreviewButton_, 0, 3);
    syncPreviewLayout->addWidget(syncNowButton_, 0, 4);
    syncPreviewLayout->addWidget(syncSummaryLabel_, 1, 0, 1, 5);
    syncPreviewLayout->addWidget(syncBackupCheck_, 2, 0, 1, 5);
    syncPreviewLayout->addWidget(syncConflictBar_, 3, 0, 1, 5);
    syncPreviewLayout->addWidget(syncDecisionTree_, 4, 0, 1, 5);
    syncPreviewLayout->setColumnStretch(1, 1);
    if (menus.session.isEmpty()) {
        syncPanel_->setStyleSheet(QStringLiteral(
            "QWidget#folderSyncPreview { background: #eef5fb; border: 1px solid #a9bfd2; }"
            "QWidget#folderSyncPreview QLabel { color: #183247; background: transparent; }"));
    }
    syncPanel_->setVisible(false);

    QGridLayout* paths = new QGridLayout;
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(6);
    QLabel* leftPathLabel = new QLabel(text("A"), this);
    QLabel* rightPathLabel = new QLabel(text("B"), this);
    leftPathLabel->setObjectName(QStringLiteral("folderLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("folderRightPathSideBadge"));
    for (QLabel* label : {leftPathLabel, rightPathLabel}) {
        label->setAlignment(Qt::AlignCenter);
        label->setFixedWidth(24);
    }
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧文件夹路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧文件夹路径"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(rightPathLabel, 0, 3);
    paths->addWidget(rightEdit_, 0, 4);
    paths->addWidget(rightButton_, 0, 5);
    paths->addWidget(filterBar_, 0, 6);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(4, 1);
    QWidget* pathContent = new QWidget(this);
    pathContent->setLayout(paths);

    QGridLayout* advanced = new QGridLayout(advancedWidget_);
    advanced->setContentsMargins(0, 0, 0, 0);
    advanced->addWidget(new QLabel(text("包含规则"), this), 0, 0);
    advanced->addWidget(includeEdit_, 0, 1);
    advanced->addWidget(new QLabel(text("用分号分隔，例如 *.bin;*.dat"), this), 0, 2);
    advanced->addWidget(new QLabel(text("排除规则"), this), 1, 0);
    advanced->addWidget(excludeEdit_, 1, 1);
    advanced->addWidget(new QLabel(text("支持目录名剪枝，如 .git;node_modules;*.tmp"), this), 1, 2);
    advanced->addWidget(exactCheck_, 2, 1);
    advanced->addWidget(hiddenCheck_, 2, 2);
    advanced->addWidget(emptyDirsCheck_, 2, 3);
    advanced->addWidget(modifiedTimeCheck_, 3, 1);
    advanced->addWidget(new QLabel(text("修改时间容差"), this), 3, 2);
    advanced->addWidget(modifiedTimeToleranceSpin_, 3, 3);
    advanced->addWidget(ignoreDstCheck_, 4, 1);
    advanced->addWidget(rulesCompareCheck_, 4, 2, 1, 2);
    QWidget* rulesSubRow = new QWidget(advancedWidget_);
    auto* rulesSubLayout = new QHBoxLayout(rulesSubRow);
    rulesSubLayout->setContentsMargins(0, 0, 0, 0);
    rulesSubLayout->setSpacing(10);
    rulesSubLayout->addWidget(rulesIgnoreWsCheck_);
    rulesSubLayout->addWidget(rulesIgnoreCaseCheck_);
    rulesSubLayout->addWidget(rulesIgnoreEolCheck_);
    rulesSubLayout->addWidget(rulesIgnoreCommentsCheck_);
    rulesSubLayout->addStretch(1);
    advanced->addWidget(rulesSubRow, 5, 1, 1, 3);
    advanced->addWidget(expandArchivesCheck_, 6, 1, 1, 3);
    advancedWidget_->setVisible(false);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    sessionAdvancedLayout->addWidget(advancedWidget_);
    sessionAdvancedRow->setVisible(false);

    // Set icons before the buttons enter ResponsiveCommandBar so its
    // size-hints and overflow breakpoints include the icon width.
    const auto setCommandIcon = [](QAbstractButton* button,
                                   apptheme::IconId iconId) {
        if (!button) {
            return;
        }
        button->setIcon(apptheme::icon(iconId));
        button->setIconSize(QSize(16, 16));
    };
    setCommandIcon(leftButton_, apptheme::IconId::Open);
    setCommandIcon(rightButton_, apptheme::IconId::Open);
    setCommandIcon(startButton_, apptheme::IconId::Reload);
    setCommandIcon(cancelButton_, apptheme::IconId::Cancel);
    setCommandIcon(allButton_, apptheme::IconId::FilterAll);
    setCommandIcon(differencesButton_, apptheme::IconId::FilterDiff);
    setCommandIcon(sameButton_, apptheme::IconId::FilterSame);
    setCommandIcon(structureButton_, apptheme::IconId::Structure);
    setCommandIcon(filtersButton_, apptheme::IconId::Rules);
    setCommandIcon(expandButton_, apptheme::IconId::ExpandAll);
    setCommandIcon(collapseButton_, apptheme::IconId::CollapseAll);
    setCommandIcon(refreshButton_, apptheme::IconId::Reload);
    setCommandIcon(exportButton_, apptheme::IconId::Save);
    setCommandIcon(copyToLeftButton_, apptheme::IconId::CopyLeft);
    setCommandIcon(copyToRightButton_, apptheme::IconId::CopyRight);
    setCommandIcon(syncButton_, apptheme::IconId::Sync);

    for (QPushButton* button : {allButton_, differencesButton_, sameButton_}) {
        button->setProperty("filterPill", true);
    }

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("folderCommandBar"), this);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveCompactWidth", 1040);
    controls->setProperty("responsiveWideWidth", 1360);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential, text("重新比较"));
    controls->addButton(cancelButton_, ResponsiveCommandBar::Essential, text("取消"));
    controls->addButton(allButton_, ResponsiveCommandBar::Essential);
    controls->addButton(differencesButton_, ResponsiveCommandBar::Essential);
    controls->addButton(sameButton_, ResponsiveCommandBar::Essential);
    pairedResults_->attachNav(controls);
    controls->addButton(structureButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary, text("规则"));
    controls->addButton(filtersButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(expandButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(collapseButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(refreshButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(exportButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(copyToLeftButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(copyToRightButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(syncButton_, ResponsiveCommandBar::WideOnly);

    pairedResults_->setProperty("sessionSection", QStringLiteral("content"));

    for (QTableView* view : {pairedResults_->leftView(), pairedResults_->rightView()}) {
        view->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        view->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        view->setColumnWidth(0, 82);
        view->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        view->setColumnWidth(2, 92);
        view->setColumnWidth(3, 92);
        view->setColumnWidth(4, 140);
        view->setColumnWidth(5, 140);
        view->setColumnWidth(6, 104);
        view->setColumnWidth(7, 150);
    }

    auto* sessionHeader = new workflowux::CompareShellHeader(controls, pathContent, this);
    sessionHeader->addExtension(sessionAdvancedRow);
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(syncPanel_);
    sessionContentLayout->addWidget(pairedResults_);
    sessionContentLayout->addWidget(logView_);

    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, sessionStatusBar, this);
    recompareAction_ = new QAction(text("重新比较"), shell);
    recompareAction_->setObjectName(QStringLiteral("folderStartButtonMenuAction"));
    connect(recompareAction_, &QAction::triggered, this, &FolderCompareDialog::startCompare);
    connect(recompareAction_, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(recompareAction_->isEnabled());
    });
    workflowux::SessionShellCommands shellCommands;
    cancelAction_ = new QAction(text("取消"), shell);
    cancelAction_->setObjectName(QStringLiteral("folderCancelButtonMenuAction"));
    connect(cancelAction_, &QAction::triggered, this, &FolderCompareDialog::cancelCompare);
    connect(cancelAction_, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(cancelAction_->isEnabled());
    });
    shellCommands.session = {{text("重新比较"), nullptr, recompareAction_},
                             {text("取消"), nullptr, cancelAction_}};
    printPreviewAction_ = new QAction(text("打印预览..."), shell);
    printPreviewAction_->setObjectName(QStringLiteral("folderPrintPreviewAction"));
    printPreviewAction_->setEnabled(false);
    connect(printPreviewAction_, &QAction::triggered, this, &FolderCompareDialog::printPreview);
    exportPdfAction_ = new QAction(text("导出 PDF..."), shell);
    exportPdfAction_->setObjectName(QStringLiteral("folderExportPdfAction"));
    exportPdfAction_->setEnabled(false);
    connect(exportPdfAction_, &QAction::triggered, this, &FolderCompareDialog::promptExportPdf);
    auto* saveLeftSnapAct = new QAction(text("保存左侧目录快照 (.bfcsnap)..."), this);
    saveLeftSnapAct->setObjectName(QStringLiteral("folderSaveLeftSnapshotAction"));
    connect(saveLeftSnapAct, &QAction::triggered, this, [this]() { saveSnapshot(false); });
    auto* saveRightSnapAct = new QAction(text("保存右侧目录快照 (.bfcsnap)..."), this);
    saveRightSnapAct->setObjectName(QStringLiteral("folderSaveRightSnapshotAction"));
    connect(saveRightSnapAct, &QAction::triggered, this, [this]() { saveSnapshot(true); });
    auto* loadLeftSnapAct = new QAction(text("加载快照到左侧 (.bfcsnap)..."), this);
    loadLeftSnapAct->setObjectName(QStringLiteral("folderLoadLeftSnapshotAction"));
    connect(loadLeftSnapAct, &QAction::triggered, this, [this]() { loadSnapshot(false); });
    auto* loadRightSnapAct = new QAction(text("加载快照到右侧 (.bfcsnap)..."), this);
    loadRightSnapAct->setObjectName(QStringLiteral("folderLoadRightSnapshotAction"));
    connect(loadRightSnapAct, &QAction::triggered, this, [this]() { loadSnapshot(true); });
    shellCommands.file = {{text("选择左侧文件夹..."), leftButton_},
                          {text("选择右侧文件夹..."), rightButton_},
                          {QString(), nullptr, saveLeftSnapAct},
                          {QString(), nullptr, saveRightSnapAct},
                          {QString(), nullptr, loadLeftSnapAct},
                          {QString(), nullptr, loadRightSnapAct},
                          {text("导出报告..."), exportButton_},
                          {QString(), nullptr, printPreviewAction_},
                          {QString(), nullptr, exportPdfAction_}};
    auto* selectLeftNewerAct = new QAction(text("选中左侧较新文件"), this);
    selectLeftNewerAct->setObjectName(QStringLiteral("folderSelectLeftNewerAction"));
    connect(selectLeftNewerAct, &QAction::triggered, this, [this]() { selectNewer(false); });
    auto* selectRightNewerAct = new QAction(text("选中右侧较新文件"), this);
    selectRightNewerAct->setObjectName(QStringLiteral("folderSelectRightNewerAction"));
    connect(selectRightNewerAct, &QAction::triggered, this, [this]() { selectNewer(true); });
    auto* selectLeftOrphanAct = new QAction(text("选中左侧孤立项"), this);
    selectLeftOrphanAct->setObjectName(QStringLiteral("folderSelectLeftOrphansAction"));
    connect(selectLeftOrphanAct, &QAction::triggered, this, [this]() { selectOrphans(false); });
    auto* selectRightOrphanAct = new QAction(text("选中右侧孤立项"), this);
    selectRightOrphanAct->setObjectName(QStringLiteral("folderSelectRightOrphansAction"));
    connect(selectRightOrphanAct, &QAction::triggered, this, [this]() { selectOrphans(true); });
    shellCommands.edit = {{text("复制到左侧"), copyToLeftButton_},
                          {text("复制到右侧"), copyToRightButton_},
                          {text("移动到左侧"), moveToLeftButton_},
                          {text("移动到右侧"), moveToRightButton_},
                          {text("删除左侧"), deleteLeftButton_},
                          {text("删除右侧"), deleteRightButton_},
                          {text("重命名左侧"), renameLeftButton_},
                          {text("重命名右侧"), renameRightButton_},
                          {text("修改时间 (Touch)..."), touchButton_},
                          {QString(), nullptr, selectLeftNewerAct},
                          {QString(), nullptr, selectRightNewerAct},
                          {QString(), nullptr, selectLeftOrphanAct},
                          {QString(), nullptr, selectRightOrphanAct}};
    const QList<QPushButton*> shellFilterButtons = {allButton_, differencesButton_, sameButton_};
    for (int i = 0; i < shellFilterButtons.size(); ++i) {
        auto* button = shellFilterButtons.at(i);
        auto* action = new QAction(button->text(), shell);
        filterActions_[i] = action;
        action->setObjectName(button->objectName() + QStringLiteral("MenuAction"));
        action->setCheckable(true);
        action->setChecked(i == filterCombo_->currentIndex());
        action->setToolTip(button->toolTip());
        connect(action, &QAction::changed, button, [action, button]() {
            button->setEnabled(action->isEnabled());
            button->setChecked(action->isChecked());
        });
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::triggered, this, [this, i]() {
            if (filterCombo_->currentIndex() == i) applyFilter(i);
            else filterCombo_->setCurrentIndex(i);
        });
    }
    auto* leftNewerAct = new QAction(text("仅左侧较新"), shell);
    connect(leftNewerAct, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(6); });
    auto* rightNewerAct = new QAction(text("仅右侧较新"), shell);
    connect(rightNewerAct, &QAction::triggered, this, [this]() { filterCombo_->setCurrentIndex(7); });
    shellCommands.view = {{text("全部"), nullptr, filterActions_[0]},
                          {text("差异"), nullptr, filterActions_[1]},
                          {text("相同"), nullptr, filterActions_[2]},
                          {QString(), nullptr, leftNewerAct},
                          {QString(), nullptr, rightNewerAct},
                          {text("结构"), structureButton_}, {text("展开全部"), expandButton_},
                          {text("折叠全部"), collapseButton_}, {text("刷新"), refreshButton_}};
    shellCommands.tools = {{text("高级规则"), advancedButton_}, {text("名称过滤"), filtersButton_},
                           {text("文件夹同步"), syncButton_}, {text("暂停/继续操作"), pauseOperationsButton_},
                           {text("重试失败项"), retryOperationsButton_}, {text("恢复未完成任务"), resumeOperationsButton_},
                           {text("放弃恢复"), discardRecoveryButton_}};

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    workflowux::installSessionShell(
        static_cast<QVBoxLayout*>(shell->layout()), shell, text("递归文件夹比较"), shellCommands, menus);
    layout->addWidget(shell, 1);

    for (auto* edit : {leftEdit_, rightEdit_, includeEdit_, excludeEdit_})
        connect(edit, &QLineEdit::textChanged, this, &FolderCompareDialog::inputsChanged);
    for (auto* box : {exactCheck_, hiddenCheck_, emptyDirsCheck_, modifiedTimeCheck_,
                      ignoreDstCheck_, rulesCompareCheck_, rulesIgnoreWsCheck_,
                      rulesIgnoreCaseCheck_, rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_,
                      expandArchivesCheck_, syncBackupCheck_})
        connect(box, &QCheckBox::toggled, this, &FolderCompareDialog::inputsChanged);
    connect(rulesCompareCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        const bool enableSub = checked && !busy();
        for (QCheckBox* sub : {rulesIgnoreWsCheck_, rulesIgnoreCaseCheck_,
                               rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_}) {
            if (sub) sub->setEnabled(enableSub);
        }
    });
    connect(syncBackupCheck_, &QCheckBox::toggled, this, [this]() {
        if (syncPanel_->isVisible()) {
            updateSyncPreview();
        }
    });
    connect(modifiedTimeToleranceSpin_, &QSpinBox::valueChanged, this, [this]() {
        model_->setTimestampToleranceMs(syncToleranceMs());
        if (syncPanel_->isVisible()) {
            updateSyncPreview();
        }
        emit inputsChanged();
    });
    connect(filterBar_, &FolderFilterBar::filterTextChanged, this, [this](const QString& pattern) {
        model_->setQuickFilter(pattern);
        pairedResults_->refreshNavigation();
        if (!entries_.isEmpty()) {
            statusLabel_->setText(text("当前显示 %1 / %2 个结果。")
                                      .arg(model_->visibleFileCount()).arg(entries_.size()));
        }
    });
    connect(filterBar_, &FolderFilterBar::excludePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        excludeEdit_->setText(preset);
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
            startCompare();
        }
    });
    connect(filterBar_, &FolderFilterBar::includePresetRequested, this, [this](const QString& preset) {
        if (busy()) return;
        includeEdit_->setText(preset);
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
            startCompare();
        }
    });
    connect(filterBar_, &FolderFilterBar::clearRulesRequested, this, [this]() {
        if (busy()) return;
        includeEdit_->setText(text("*"));
        excludeEdit_->clear();
        if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
            startCompare();
        }
    });
    connect(touchButton_, &QPushButton::clicked, this, &FolderCompareDialog::touchSelected);

    connect(leftButton_, &QPushButton::clicked, this, &FolderCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &FolderCompareDialog::browseRight);
    for (QLineEdit* edit : {leftEdit_, rightEdit_}) {
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(startButton_, &QPushButton::clicked, recompareAction_, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, cancelAction_, &QAction::trigger);
    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FolderCompareDialog::applyFilter);
    connect(structureButton_, &QPushButton::toggled, this, [this](bool checked) {
        model_->setStructured(checked);
        pairedResults_->refreshNavigation();
    });
    connect(filtersButton_, &QPushButton::clicked, advancedButton_, &QToolButton::click);
    connect(expandButton_, &QPushButton::clicked, this, [this]() {
        model_->expandAll();
        pairedResults_->refreshNavigation();
    });
    connect(collapseButton_, &QPushButton::clicked, this, [this]() {
        model_->collapseAll();
        pairedResults_->refreshNavigation();
    });
    connect(refreshButton_, &QPushButton::clicked, this, &FolderCompareDialog::startCompare);
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& index) {
        if (model_->toggleDirectory(index.row())) {
            pairedResults_->refreshNavigation();
        }
    });
    connect(pairedResults_->rightView(), &QTableView::clicked, this, [this](const QModelIndex& index) {
        if (model_->toggleDirectory(index.row())) {
            pairedResults_->refreshNavigation();
        }
    });
    connect(exportButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::exportReport);
    connect(copyToLeftButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::copyLeftSide);
    connect(copyToRightButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::copyRightSide);
    connect(moveToLeftButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::moveLeftSide);
    connect(moveToRightButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::moveRightSide);
    connect(deleteLeftButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::deleteSelectedLeft);
    connect(deleteRightButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::deleteSelectedRight);
    connect(renameLeftButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::renameSelectedLeft);
    connect(renameRightButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::renameSelectedRight);
    connect(pauseOperationsButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::togglePause);
    connect(retryOperationsButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::retryOperations);
    connect(resumeOperationsButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::resumeOperations);
    connect(discardRecoveryButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::discardOperationRecovery);
    connect(syncButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::syncSuggested);
    connect(syncOperationCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FolderCompareDialog::updateSyncPreview);
    connect(syncAcceptButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::acceptSyncPreview);
    connect(syncCancelPreviewButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::cancelSyncPreview);
    connect(syncNowButton_, &QPushButton::clicked,
            this, &FolderCompareDialog::executeSyncPreview);
    connect(advancedButton_, &QToolButton::toggled, this, [this](bool checked) {
        advancedWidget_->setVisible(checked);
        if (QWidget* advancedRow = advancedWidget_->parentWidget()) {
            advancedRow->setVisible(checked);
        }
        advancedButton_->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(table_->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &FolderCompareDialog::updateCopyButtons);
    connect(pairedResults_, &PairedResultView::rowActivated,
            this, &FolderCompareDialog::openSelectedFile);
    pairedResults_->setMenuHook([this](QMenu& menu, int row, int viewSide) {
        const QModelIndex idx = model_->index(row, 0);
        const int entryIndex = idx.isValid() ? idx.data(Qt::UserRole).toInt() : -1;
        if (entryIndex < 0) {
            const QString dirRel = idx.isValid() ? idx.data(Qt::UserRole + 2).toString() : QString();
            if (dirRel.isEmpty()) {
                return;
            }
            const QVector<int> dirEntries = indicesUnderDir(dirRel);
            int leftCount = 0;
            int rightCount = 0;
            for (int ei : dirEntries) {
                if (!entries_.at(ei).leftPath.isEmpty()) ++leftCount;
                if (!entries_.at(ei).rightPath.isEmpty()) ++rightCount;
            }
            QAction* toRightAct = menu.addAction(text("复制目录到右侧"));
            toRightAct->setEnabled(!busy() && leftCount > 0);
            connect(toRightAct, &QAction::triggered, this, [this, row]() {
                pairedResults_->selectRow(row);
                copyLeftSide();
            });
            QAction* toLeftAct = menu.addAction(text("复制目录到左侧"));
            toLeftAct->setEnabled(!busy() && rightCount > 0);
            connect(toLeftAct, &QAction::triggered, this, [this, row]() {
                pairedResults_->selectRow(row);
                copyRightSide();
            });
            menu.addSeparator();
            QAction* renLeftAct = menu.addAction(text("批量重命名左侧目录文件..."));
            renLeftAct->setEnabled(!busy() && leftCount > 0);
            connect(renLeftAct, &QAction::triggered, this, [this, row]() {
                pairedResults_->selectRow(row);
                renameSelectedLeft();
            });
            QAction* renRightAct = menu.addAction(text("批量重命名右侧目录文件..."));
            renRightAct->setEnabled(!busy() && rightCount > 0);
            connect(renRightAct, &QAction::triggered, this, [this, row]() {
                pairedResults_->selectRow(row);
                renameSelectedRight();
            });
            const QString leftDir = QDir(leftRoot_).filePath(dirRel);
            const QString rightDir = QDir(rightRoot_).filePath(dirRel);
            const QString revealDir = (viewSide == 2 && QFileInfo::exists(rightDir))
                ? rightDir
                : (QFileInfo::exists(leftDir) ? leftDir : rightDir);
            QAction* revealAct = menu.addAction(text("在资源管理器中显示"));
            revealAct->setEnabled(!revealDir.isEmpty() && QFileInfo::exists(revealDir));
            connect(revealAct, &QAction::triggered, this, [revealDir]() {
                QProcess::startDetached(QStringLiteral("explorer.exe"),
                                        {QDir::toNativeSeparators(revealDir)});
            });
            return;
        }
        if (entryIndex >= entries_.size()) {
            return;
        }
        const foldercompare::FolderEntry entry = entries_.at(entryIndex);
        if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) {
            return;
        }
        QAction* openAct = menu.addAction(text("打开比较 / 查看内容"));
        connect(openAct, &QAction::triggered, this, [this, row]() {
            openSelectedFile(row, 1);
        });
        QAction* openTextAct = menu.addAction(text("以文本方式打开"));
        connect(openTextAct, &QAction::triggered, this, [this, entry]() {
            emit openAsTextRequested(entry.leftPath, entry.rightPath);
        });
        menu.addSeparator();
        QAction* toRightAct = menu.addAction(text("复制到右侧"));
        toRightAct->setEnabled(!busy() && !entry.leftPath.isEmpty());
        connect(toRightAct, &QAction::triggered, this, [this, row]() {
            pairedResults_->selectRow(row);
            copyLeftSide();
        });
        QAction* toLeftAct = menu.addAction(text("复制到左侧"));
        toLeftAct->setEnabled(!busy() && !entry.rightPath.isEmpty());
        connect(toLeftAct, &QAction::triggered, this, [this, row]() {
            pairedResults_->selectRow(row);
            copyRightSide();
        });
        QAction* renAct = menu.addAction(viewSide == 2 ? text("重命名右侧...") : text("重命名左侧..."));
        renAct->setEnabled(!busy() && (viewSide == 2 ? !entry.rightPath.isEmpty() : !entry.leftPath.isEmpty()));
        connect(renAct, &QAction::triggered, this, [this, row, viewSide]() {
            pairedResults_->selectRow(row);
            renameSelected(viewSide == 2);
        });
        QAction* touchAct = menu.addAction(text("修改时间 (Touch)..."));
        touchAct->setEnabled(!busy());
        connect(touchAct, &QAction::triggered, this, [this, row]() {
            pairedResults_->selectRow(row);
            touchSelected();
        });
        const QString revealPath = (viewSide == 2 && !entry.rightPath.isEmpty())
            ? entry.rightPath
            : (!entry.leftPath.isEmpty() ? entry.leftPath : entry.rightPath);
        QAction* revealAct = menu.addAction(text("在资源管理器中显示"));
        revealAct->setEnabled(!revealPath.isEmpty());
        connect(revealAct, &QAction::triggered, this, [revealPath]() {
            const QString native = QDir::toNativeSeparators(revealPath);
            QProcess::startDetached(QStringLiteral("explorer.exe"),
                                    {QStringLiteral("/select,") + native});
        });
    });
    workflowux::configureExport(exportButton_, text("当前筛选后可见的文件夹结果"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_);
    workflowux::installLinkedFontZoom(this, {pairedResults_->leftView(), pairedResults_->rightView()});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                startButton_, cancelButton_, advancedButton_, filterCombo_,
                                exportButton_, pairedResults_->leftView()});
    setRunning(false);
}

FolderCompareDialog::~FolderCompareDialog()
{
    if (snapshotTaskHost_) {
        snapshotTaskHost_->cancelAndWait();
    }
    if (compareTaskHost_) {
        compareTaskHost_->cancelAndWait();
    }
    if (operationPause_) {
        operationPause_->cancel();
    }
    if (operationTaskHost_) {
        operationTaskHost_->cancelAndWait();
    }
}

void FolderCompareDialog::browseLeft()
{
    const QString path = QFileDialog::getExistingDirectory(this, text("选择左侧文件夹 A"));
    if (!path.isEmpty() && !busy()) {
        setInputPath(false, path);
        if (!rightEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void FolderCompareDialog::browseRight()
{
    const QString path = QFileDialog::getExistingDirectory(this, text("选择右侧文件夹 B"));
    if (!path.isEmpty() && !busy()) {
        setInputPath(true, path);
        if (!leftEdit_->text().trimmed().isEmpty()) startCompare();
    }
}

void FolderCompareDialog::startCompare()
{
    if (busy()) {
        return;
    }
    syncPanel_->setVisible(false);
    syncPreviewPlan_ = folderoperation::Plan();
    syncPreviewAccepted_ = false;
    const QString left = leftEdit_->text().trimmed();
    const QString right = rightEdit_->text().trimmed();
    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件夹"), text("请选择左右两个文件夹。"));
        return;
    }

    foldercompare::FolderCompareOptions options;
    options.compareContent = exactCheck_->isChecked();
    options.includeHidden = hiddenCheck_->isChecked();
    options.compareEmptyDirs = emptyDirsCheck_->isChecked();
    options.compareModifiedTimes = modifiedTimeCheck_->isChecked();
    options.ignoreDstHour = ignoreDstCheck_->isChecked();
    options.compareRules = rulesCompareCheck_->isChecked();
    options.rulesIgnoreWhitespace = rulesIgnoreWsCheck_->isChecked();
    options.rulesIgnoreCase = rulesIgnoreCaseCheck_->isChecked();
    options.rulesIgnoreEol = rulesIgnoreEolCheck_->isChecked();
    options.rulesIgnoreComments = rulesIgnoreCommentsCheck_->isChecked();
    options.expandArchives = expandArchivesCheck_->isChecked();
    options.modifiedTimeToleranceSeconds = modifiedTimeToleranceSpin_->value();
    model_->setTimestampToleranceMs(syncToleranceMs());
    options.includePatterns = splitPatterns(includeEdit_->text());
    options.excludePatterns = splitPatterns(excludeEdit_->text());
    if (options.includePatterns.isEmpty()) {
        options.includePatterns << text("*");
    }
    leftRoot_ = left;
    rightRoot_ = right;
    model_->replaceEntries({});
    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在枚举文件夹..."));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("开始比较：") + left + text(" ↔ ") + right);
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    auto resultBox = std::make_shared<foldercompare::FolderCompareResult>();
    compareTaskHost_->start(
        [this, left, right, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            *resultBox = foldercompare::compareFolders(
                left, right, options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [this, &canceled](const foldercompare::FolderProgress& p) {
                    if (canceled.load(std::memory_order_acquire)) return;
                    QMetaObject::invokeMethod(
                        this,
                        [this, p]() {
                            if (compareTaskHost_ && compareTaskHost_->isRunning()
                                && !compareTaskHost_->isCancelRequested()) {
                                updateProgress(p.enumerating, p.filesTotal, p.filesProcessed,
                                               p.bytesTotal, p.bytesCompared);
                            }
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成文件夹比较。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                comparisonCanceled();
            } else if (!out.ok || !resultBox->ok) {
                model_->replaceEntries(resultBox->entries);
                refreshTable();
                comparisonFailed(out.error);
                if (syncPanel_->isVisible()) {
                    updateSyncPreview();
                }
                emit resultsReset();
            } else {
                comparisonCompleted(resultBox->entries);
            }
            setRunning(false);
            updateRecoveryButtons();
        });
    setRunning(true);
}

void FolderCompareDialog::cancelCompare()
{
    if (snapshotTaskHost_ && snapshotTaskHost_->isRunning()) {
        snapshotTaskHost_->requestCancel();
        cancelAction_->setEnabled(false);
        statusLabel_->setText(text("正在取消生成目录快照..."));
        return;
    }
    const bool opRunning = operationTaskHost_ && operationTaskHost_->isRunning();
    if (compareTaskHost_ && compareTaskHost_->isRunning()) {
        compareTaskHost_->requestCancel();
    } else if (opRunning) {
        if (operationPause_) operationPause_->cancel();
        operationTaskHost_->requestCancel();
    } else {
        return;
    }
    cancelAction_->setEnabled(false);
    statusLabel_->setText(opRunning
                              ? text("正在取消文件操作...")
                              : text("正在取消文件夹比较..."));
}

void FolderCompareDialog::updateProgress(bool enumerating,
                                         quint64 filesTotal,
                                         quint64 filesProcessed,
                                         quint64 bytesTotal,
                                         quint64 bytesCompared)
{
    if (enumerating) {
        progressBar_->setRange(0, 0);
        statusLabel_->setText(text("正在枚举，已发现 ")
                              + QString::number(filesProcessed)
                              + text(" 个文件..."));
        return;
    }

    progressBar_->setRange(0, 1000);
    quint64 value = filesTotal == 0 ? 1000 : filesProcessed * 1000 / filesTotal;
    if (bytesTotal > 0 && bytesCompared > 0) {
        value = qMax(value, qMin<quint64>(1000, bytesCompared * 1000 / bytesTotal));
    }
    progressBar_->setValue(static_cast<int>(qMin<quint64>(1000, value)));
    statusLabel_->setText(text("正在比较：")
                          + QString::number(filesProcessed)
                          + text(" / ")
                          + QString::number(filesTotal)
                          + text(" 个文件，已流式读取 ")
                          + formatSize(static_cast<qint64>(bytesCompared)));
}

void FolderCompareDialog::comparisonCompleted(
    const QVector<foldercompare::FolderEntry>& entries)
{
    model_->replaceEntries(entries);
    int equalCount = 0;
    int differenceCount = 0;
    for (int i = 0; i < entries_.size(); ++i) {
        const foldercompare::FolderEntry& entry = entries_.at(i);
        if (entry.status == foldercompare::Equal) {
            ++equalCount;
        } else {
            ++differenceCount;
        }
    }
    refreshTable();
    pairedResults_->selectFirstDifference();
    progressBar_->setRange(0, 1000);
    if (syncFocusedMode_ && !entries_.isEmpty()) {
        syncSuggested();
    }
    progressBar_->setValue(1000);
    const QString summary = text("文件夹比较完成：相同 ")
        + QString::number(equalCount)
        + text("，不同或单侧 ")
        + QString::number(differenceCount)
        + text("。");
    if (!pendingPostRefreshStatus_.isEmpty()) {
        statusLabel_->setText(pendingPostRefreshStatus_ + text(" | ") + summary);
        pendingPostRefreshStatus_.clear();
    } else {
        statusLabel_->setText(summary);
    }
    pairedResults_->setToolTip(
        text("双击文件可打开子会话查看内容或差异（支持在子会话内按 Ctrl+M 连续切换）。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("比较完成：相同 %1，不同或单侧 %2。")
                                    .arg(equalCount).arg(differenceCount));
    if (syncPanel_->isVisible()) {
        updateSyncPreview();
    }
    emit resultsReset();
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

void FolderCompareDialog::exportReport()
{
    if (entries_.isEmpty()) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this,
                                                       text("导出文件夹比较报告"),
                                                       text("folder-comparison.html"),
                                                       text("HTML 报告 (*.html);;CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }

    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) {
            filtered.append(entries_.at(i));
        }
    }
    QString error;
    const QString lowerPath = path.toLower();
    const bool isHtml = lowerPath.endsWith(QLatin1String(".html"))
        || lowerPath.endsWith(QLatin1String(".htm"));
    const bool ok = isHtml
        ? foldercompare::saveFolderReportHtml(path, leftRoot_, rightRoot_, filtered, &error)
        : foldercompare::saveFolderReportCsv(path, leftRoot_, rightRoot_, filtered, &error);
    if (!ok) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("已导出 ")
                          + QString::number(filtered.size())
                          + text(" 个文件夹比较结果：")
                          + path);
}

bool FolderCompareDialog::canPrint() const
{
    return !busy() && !entries_.isEmpty();
}

bool FolderCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的文件夹比较结果。");
        return false;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) {
            filtered.append(entries_.at(i));
        }
    }
    printbus::PrintJob job;
    job.title = text("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot_, rightRoot_, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    return printbus::exportPdf(job, path, error);
}

void FolderCompareDialog::printPreview()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文件夹比较再进行打印预览。"));
        return;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) {
            filtered.append(entries_.at(i));
        }
    }
    printbus::PrintJob job;
    job.title = text("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot_, rightRoot_, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    printbus::preview(this, job);
}

void FolderCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        statusLabel_->setText(text("请先完成文件夹比较再导出 PDF。"));
        return;
    }
    QVector<foldercompare::FolderEntry> filtered;
    for (int i = 0; i < entries_.size(); ++i) {
        if (model_->matchesEntry(entries_.at(i))) {
            filtered.append(entries_.at(i));
        }
    }
    printbus::PrintJob job;
    job.title = text("文件夹比较报告");
    job.html = foldercompare::buildFolderReportHtml(leftRoot_, rightRoot_, filtered);
    job.suggestedPdfName = QStringLiteral("Compare_Folder_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        statusLabel_->setText(text("文件夹比较 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
    }
}

void FolderCompareDialog::comparisonCanceled()
{
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("文件夹比较已取消。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件夹比较已取消。"));
}

void FolderCompareDialog::comparisonFailed(const QString& error)
{
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("文件夹比较失败：") + error);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("比较失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
}

void FolderCompareDialog::copyLeftSide()
{
    startCopy(false);
}

void FolderCompareDialog::copyRightSide()
{
    startCopy(true);
}

void FolderCompareDialog::syncSuggested()
{
    if (busy() || entries_.isEmpty()) {
        return;
    }
    syncOverrides_.clear();
    syncPanel_->setVisible(true);
    syncPreviewAccepted_ = false;
    syncNowButton_->setEnabled(false);
    updateSyncPreview();
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("已生成文件夹同步预览。"));
}

void FolderCompareDialog::updateSyncPreview()
{
    const foldersync::SyncMode mode = static_cast<foldersync::SyncMode>(
        syncOperationCombo_->currentIndex());
    const foldersync::OperationPlan plan = foldersync::buildOperationPlan(
        entries_, leftRoot_, rightRoot_, mode, syncToleranceMs(), syncOverrides_, true);
    syncPreviewPlan_ = plan.plan;
    syncPreviewAccepted_ = false;
    syncNowButton_->setEnabled(false);

    // Populate conflict decision tree for any items whose default action is Conflict
    syncDecisionTree_->clear();
    int conflictItemsCount = 0;
    for (const foldersync::SyncDecisionItem& item : plan.items) {
        if (item.defaultAction != foldersync::Conflict) {
            continue;
        }
        ++conflictItemsCount;
        auto* row = new QTreeWidgetItem(syncDecisionTree_);
        row->setText(0, item.relativePath);
        row->setText(1, foldercompare::statusName(item.status));
        auto* combo = new QComboBox(syncDecisionTree_);
        combo->addItem(text("跳过"), static_cast<int>(foldersync::NoAction));
        combo->addItem(text("采用左侧 (A → B)"), static_cast<int>(foldersync::CopyLeftToRight));
        combo->addItem(text("采用右侧 (B → A)"), static_cast<int>(foldersync::CopyRightToLeft));
        const int targetVal = item.overridden
            ? static_cast<int>(item.effectiveAction)
            : static_cast<int>(foldersync::NoAction);
        const int idx = combo->findData(targetVal);
        combo->setCurrentIndex(idx >= 0 ? idx : 0);
        const QString key = item.relativePath.toCaseFolded();
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, combo, key](int) {
            const auto chosen = static_cast<foldersync::SyncAction>(combo->currentData().toInt());
            syncOverrides_.insert(key, chosen);
            // Defer tree rebuild out of combo's signal stack to avoid destroying combo in-place.
            QMetaObject::invokeMethod(this, &FolderCompareDialog::updateSyncPreview, Qt::QueuedConnection);
        });
        syncDecisionTree_->setItemWidget(row, 2, combo);
    }
    syncConflictBar_->setVisible(conflictItemsCount > 0);
    syncDecisionTree_->setVisible(conflictItemsCount > 0);

    syncPreviewPlan_.backupBeforeOverwrite = syncBackupCheck_->isChecked();
    QString error;
    if (!syncPreviewPlan_.operations.isEmpty()
        && !folderoperation::preparePlan(&syncPreviewPlan_, &error)) {
        syncPreviewPlan_.operations.clear();
        syncAcceptButton_->setEnabled(false);
        syncSummaryLabel_->setText(error);
        return;
    }
    syncAcceptButton_->setEnabled(!syncPreviewPlan_.operations.isEmpty());
    syncSummaryLabel_->setText(
        text("预览：A → B %1 个，B → A %2 个，删除 A %3 个，删除 B %4 个；"
             "当前将执行 %5 个，待裁决冲突 %6 个、跳过 %7 个。"
             "复制会安全写入目标文件；删除仅尝试移入系统回收站。")
            .arg(plan.leftToRightCount)
            .arg(plan.rightToLeftCount)
            .arg(plan.deleteLeftCount)
            .arg(plan.deleteRightCount)
            .arg(syncPreviewPlan_.operations.size())
            .arg(plan.conflictCount)
            .arg(plan.skippedCount));
}

void FolderCompareDialog::acceptSyncPreview()
{
    if (syncPreviewPlan_.operations.isEmpty()) {
        return;
    }
    syncPreviewAccepted_ = true;
    syncNowButton_->setEnabled(true);
    syncSummaryLabel_->setText(syncSummaryLabel_->text() + text(" 预览已接受，可立即同步。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("已接受同步预览：%1 个文件。")
                                    .arg(syncPreviewPlan_.operations.size()));
}

void FolderCompareDialog::setSyncFocusedMode(bool enabled)
{
    syncFocusedMode_ = enabled;
    if (enabled) {
        setWindowTitle(text("文件夹同步"));
        syncBackupCheck_->setChecked(true);
        statusLabel_->setText(text("请选择左右两个文件夹，比对后自动打开同步预览与覆盖前版本备份。"));
    }
}

void FolderCompareDialog::saveSnapshot(bool rightSide)
{
    if (busy()) {
        return;
    }
    const QString root = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    if (root.isEmpty() || !QFileInfo(root).isDir()) {
        QMessageBox::warning(this, text("无法生成快照"),
                             text("请先在%1选择一个有效的本地文件夹。").arg(rightSide ? text("右侧") : text("左侧")));
        return;
    }
    const QString defaultName = QDir(root).dirName() + QStringLiteral(".bfcsnap");
    const QString outPath = QFileDialog::getSaveFileName(
        this, text("保存目录快照"), defaultName, text("目录快照 (*.bfcsnap);;所有文件 (*.*)"));
    if (outPath.isEmpty()) {
        return;
    }
    foldercompare::FolderCompareOptions opts;
    opts.includeHidden = hiddenCheck_->isChecked();
    opts.compareEmptyDirs = emptyDirsCheck_->isChecked();
    opts.includePatterns = splitPatterns(includeEdit_->text());
    opts.excludePatterns = splitPatterns(excludeEdit_->text());
    if (opts.includePatterns.isEmpty()) opts.includePatterns << text("*");

    progressBar_->setRange(0, 0);
    statusLabel_->setText(text("正在后台生成目录快照（含 CRC32）..."));
    setRunning(true);
    snapshotTaskHost_->start(
        [root, outPath, opts](const std::atomic_bool& canceled,
                              const comparetask::AsyncTaskHost::ProgressReporter&) -> comparetask::AsyncTaskOutcome {
            QString err;
            const bool ok = foldercompare::saveFolderSnapshot(
                root, outPath, opts, &err,
                [&canceled]() { return canceled.load(std::memory_order_relaxed); });
            if (canceled.load(std::memory_order_relaxed)) {
                return {false, true, QString()};
            }
            return {ok, false, err};
        },
        [this, outPath](const comparetask::AsyncTaskOutcome& outcome) {
            progressBar_->setRange(0, 1000);
            progressBar_->setValue(outcome.ok ? 1000 : 0);
            setRunning(false);
            if (outcome.canceled) {
                statusLabel_->setText(text("生成目录快照已取消。"));
                return;
            }
            if (!outcome.ok) {
                statusLabel_->setText(text("保存目录快照失败：") + outcome.error);
                QMessageBox::warning(this, text("保存快照失败"), outcome.error);
                return;
            }
            statusLabel_->setText(text("已保存目录快照（含 CRC32）：") + outPath);
        });
}

void FolderCompareDialog::loadSnapshot(bool rightSide)
{
    if (busy()) {
        return;
    }
    const QString snapPath = QFileDialog::getOpenFileName(
        this, text("选择目录快照 (.bfcsnap)"), QString(), text("目录快照 (*.bfcsnap);;所有文件 (*.*)"));
    if (snapPath.isEmpty()) {
        return;
    }
    setInputPath(rightSide, snapPath);
    if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
        startCompare();
    }
}

void FolderCompareDialog::cancelSyncPreview()
{
    syncPreviewPlan_ = folderoperation::Plan();
    syncPreviewAccepted_ = false;
    syncNowButton_->setEnabled(false);
    syncPanel_->setVisible(false);
    statusLabel_->setText(text("同步预览已取消，未修改任何文件。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("同步预览已取消。"));
}

void FolderCompareDialog::executeSyncPreview()
{
    if (!syncPreviewAccepted_ || syncPreviewPlan_.operations.isEmpty()
        || busy()) {
        return;
    }
    const folderoperation::Plan plan = syncPreviewPlan_;
    syncPanel_->setVisible(false);
    syncPreviewPlan_ = folderoperation::Plan();
    syncPreviewAccepted_ = false;
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("开始执行同步预览：%1 个文件。")
                                    .arg(plan.operations.size()));
    startOperationPlan(plan, QString(), false, true);
}

QVector<int> FolderCompareDialog::indicesUnderDir(const QString& dirRel) const
{
    QVector<int> matched;
    const QString norm = QDir::fromNativeSeparators(dirRel.trimmed());
    if (norm.isEmpty()) {
        return matched;
    }
    const QString prefix = norm.endsWith(QLatin1Char('/')) ? norm : (norm + QLatin1Char('/'));
    for (int i = 0; i < entries_.size(); ++i) {
        const foldercompare::FolderEntry& entry = entries_.at(i);
        if (entry.isDirectory || !model_->matchesEntry(entry)) {
            continue;
        }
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
    if (!table_->selectionModel()) {
        return result;
    }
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

void FolderCompareDialog::startCopy(bool toRight)
{
    if (busy()) {
        return;
    }
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
        if (entry.isDirectory) {
            continue;
        }
        const QString source = toRight ? entry.leftPath : entry.rightPath;
        if (source.isEmpty()) {
            continue;
        }
        folderoperation::Operation operation;
        operation.type = folderoperation::CopyFile;
        operation.sourcePath = source;
        operation.destinationPath = QDir(toRight ? rightRoot_ : leftRoot_)
                                        .filePath(entry.relativePath);
        operation.relativePath = entry.relativePath;
        operation.expectedSize = toRight ? entry.leftSize : entry.rightSize;
        operation.expectedModifiedMs = toRight ? entry.leftModifiedMs : entry.rightModifiedMs;
        if (toRight) {
            operation.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
            operation.targetModifiedMs = entry.rightModifiedMs;
        } else {
            operation.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
            operation.targetModifiedMs = entry.leftModifiedMs;
        }
        plan.operations.append(operation);
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(this,
                                 text("没有可复制文件"),
                                 text("所选结果在该方向没有可用的源文件。"));
        return;
    }

    startOperationPlan(
        plan,
        text("将安全复制 ")
            + QString::number(plan.operations.size())
            + (toRight ? text(" 个文件到右侧。") : text(" 个文件到左侧。"))
            + text("\n已存在的目标文件会被替换。是否继续？"),
        true,
        true);
}

void FolderCompareDialog::startCopyOperations(
    const QVector<foldercopy::CopyOperation>& operations,
    const QString& confirmationText,
    bool askConfirmation)
{
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    for (const foldercopy::CopyOperation& copy : operations) {
        folderoperation::Operation operation;
        operation.type = folderoperation::CopyFile;
        operation.sourcePath = copy.sourcePath;
        operation.destinationPath = copy.destinationPath;
        operation.relativePath = copy.relativePath;
        plan.operations.append(operation);
    }
    startOperationPlan(plan, confirmationText, askConfirmation, true);
}

void FolderCompareDialog::startSelectedOperations(folderoperation::OperationType type,
                                                  bool onRight)
{
    if (busy() || !table_->selectionModel()) {
        return;
    }
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
        if (entry.isDirectory) {
            continue;
        }
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) {
            continue;
        }
        folderoperation::Operation operation;
        operation.type = type;
        operation.sourcePath = source;
        operation.relativePath = entry.relativePath;
        operation.expectedSize = onRight ? entry.rightSize : entry.leftSize;
        operation.expectedModifiedMs = onRight ? entry.rightModifiedMs : entry.leftModifiedMs;
        if (type == folderoperation::MoveFile) {
            operation.destinationPath = QDir(onRight ? leftRoot_ : rightRoot_)
                .filePath(entry.relativePath);
            if (onRight) {
                operation.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
                operation.targetModifiedMs = entry.leftModifiedMs;
            } else {
                operation.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
                operation.targetModifiedMs = entry.rightModifiedMs;
            }
        }
        plan.operations.append(operation);
    }
    if (plan.operations.isEmpty()) {
        QMessageBox::information(this,
                                 text("没有可操作文件"),
                                 text("所选结果在指定侧没有普通文件。"));
        return;
    }
    QStringList preview;
    const int previewCount = qMin(8, plan.operations.size());
    for (int i = 0; i < previewCount; ++i) {
        preview.append(text("• ") + plan.operations.at(i).relativePath);
    }
    if (plan.operations.size() > previewCount) {
        preview.append(text("• 其余 %1 个文件").arg(plan.operations.size() - previewCount));
    }
    const QString side = onRight ? text("右侧 B") : text("左侧 A");
    const QString boundary = type == folderoperation::DeleteFile
        ? text("删除只尝试移入系统回收站；失败时停止，不会永久删除。")
        : text("目标侧同名文件会先安全复制替换，确认完成后才删除源文件。");
    startOperationPlan(
        plan,
        text("将对 %1 的 %2 个文件执行“%3”：\n%4\n\n%5\n是否继续？")
            .arg(side)
            .arg(plan.operations.size())
            .arg(folderoperation::operationName(type))
            .arg(preview.join(QLatin1Char('\n')))
            .arg(boundary),
        true,
        true);
}

void FolderCompareDialog::moveLeftSide()
{
    startSelectedOperations(folderoperation::MoveFile, true);
}

void FolderCompareDialog::moveRightSide()
{
    startSelectedOperations(folderoperation::MoveFile, false);
}

void FolderCompareDialog::deleteSelectedLeft()
{
    startSelectedOperations(folderoperation::DeleteFile, false);
}

void FolderCompareDialog::deleteSelectedRight()
{
    startSelectedOperations(folderoperation::DeleteFile, true);
}

void FolderCompareDialog::renameSelectedLeft()
{
    renameSelected(false);
}

void FolderCompareDialog::renameSelectedRight()
{
    renameSelected(true);
}

void FolderCompareDialog::touchSelected()
{
    if (busy()) return;
    const QVector<int> indices = selectedIndices();
    if (indices.isEmpty()) {
        QMessageBox::information(this, text("修改时间"), text("请先选择至少一个文件。"));
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(text("修改文件时间戳 (Touch)"));
    auto* lay = new QVBoxLayout(&dlg);
    auto* infoLbl = new QLabel(text("已选 %1 个条目，请选择修改方式：").arg(indices.size()), &dlg);
    auto* rbNow = new QRadioButton(text("设为当前时间（双侧存在的文件）"), &dlg);
    auto* rbCopyL2R = new QRadioButton(text("复制左侧时间到右侧 (A → B)"), &dlg);
    auto* rbCopyR2L = new QRadioButton(text("复制右侧时间到左侧 (B → A)"), &dlg);
    auto* rbCustom = new QRadioButton(text("设为指定时间："), &dlg);
    auto* dtEdit = new QDateTimeEdit(QDateTime::currentDateTime(), &dlg);
    dtEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    dtEdit->setCalendarPopup(true);
    dtEdit->setEnabled(false);
    rbNow->setChecked(true);
    connect(rbCustom, &QRadioButton::toggled, dtEdit, &QDateTimeEdit::setEnabled);

    lay->addWidget(infoLbl);
    lay->addWidget(rbNow);
    lay->addWidget(rbCopyL2R);
    lay->addWidget(rbCopyR2L);
    auto* customRow = new QHBoxLayout;
    customRow->addWidget(rbCustom);
    customRow->addWidget(dtEdit, 1);
    lay->addLayout(customRow);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* okBtn = new QPushButton(text("应用"), &dlg);
    auto* cancelBtn = new QPushButton(text("取消"), &dlg);
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    lay->addLayout(btnRow);

    if (dlg.exec() != QDialog::Accepted) return;

    int updated = 0;
    QStringList errors;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 customMs = dtEdit->dateTime().toMSecsSinceEpoch();
    for (int idx : indices) {
        if (idx < 0 || idx >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(idx);
        if (e.isDirectory) continue;
        QString err;
        if (rbCopyL2R->isChecked()) {
            if (!e.leftPath.isEmpty() && !e.rightPath.isEmpty() && e.leftModifiedMs >= 0) {
                if (foldercompare::touchFile(e.rightPath, e.leftModifiedMs, &err)) ++updated;
                else errors << err;
            }
        } else if (rbCopyR2L->isChecked()) {
            if (!e.leftPath.isEmpty() && !e.rightPath.isEmpty() && e.rightModifiedMs >= 0) {
                if (foldercompare::touchFile(e.leftPath, e.rightModifiedMs, &err)) ++updated;
                else errors << err;
            }
        } else {
            const qint64 targetMs = rbCustom->isChecked() ? customMs : nowMs;
            if (!e.leftPath.isEmpty()) {
                if (foldercompare::touchFile(e.leftPath, targetMs, &err)) ++updated;
                else errors << err;
            }
            if (!e.rightPath.isEmpty()) {
                if (foldercompare::touchFile(e.rightPath, targetMs, &err)) ++updated;
                else errors << err;
            }
        }
    }
    if (!errors.isEmpty()) {
        QMessageBox::warning(this, text("部分时间修改失败"), errors.mid(0, 5).join(QLatin1Char('\n')));
    }
    if (updated > 0) {
        pendingPostRefreshStatus_ = text("已修改 %1 个文件的时间戳").arg(updated);
        startCompare();
    }
}

void FolderCompareDialog::renameSelected(bool onRight)
{
    if (busy() || !table_->selectionModel()) {
        return;
    }
    QVector<foldercompare::FolderEntry> targets;
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (!source.isEmpty()) {
            targets.append(entry);
        }
    }
    if (targets.isEmpty()) {
        QMessageBox::information(this,
                                 text("没有可重命名文件"),
                                 text("所选结果在指定侧没有普通文件。"));
        return;
    }
    if (targets.size() > 1) {
        BatchRenameDialog dialog(targets, onRight, leftRoot_, rightRoot_, this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        startOperationPlan(dialog.plan(), QString(), false, true);
        return;
    }
    const foldercompare::FolderEntry& entry = targets.first();
    const QString source = onRight ? entry.rightPath : entry.leftPath;
    bool accepted = false;
    const QString currentName = QFileInfo(source).fileName();
    const QString newName = QInputDialog::getText(
        this,
        onRight ? text("重命名右侧文件") : text("重命名左侧文件"),
        text("新文件名："),
        QLineEdit::Normal,
        currentName,
        &accepted).trimmed();
    if (!accepted) {
        return;
    }
    QString nameError;
    if (!folderrename::isValidName(newName, &nameError)) {
        QMessageBox::warning(this,
                             text("文件名无效"),
                             nameError);
        return;
    }
    if (newName == currentName) {
        QMessageBox::information(this,
                                 text("文件名未变化"),
                                 text("新文件名与当前文件名相同。"));
        return;
    }
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    folderoperation::Operation operation;
    operation.type = folderoperation::RenameFile;
    operation.sourcePath = source;
    operation.destinationPath = QFileInfo(source).dir().filePath(newName);
    operation.relativePath = entry.relativePath;
    plan.operations.append(operation);
    startOperationPlan(plan,
                       text("将“%1”重命名为“%2”。\n目标已存在时会停止，不会覆盖。是否继续？")
                           .arg(currentName, newName),
                       true,
                       true);
}

void FolderCompareDialog::startOperationPlan(folderoperation::Plan plan,
                                             const QString& confirmationText,
                                             bool askConfirmation,
                                             bool prepareNewPlan)
{
    if (busy()) {
        return;
    }
    const QString path = folderoperation::journalPath(plan.leftRoot, plan.rightRoot);
    if (prepareNewPlan && QFileInfo::exists(path)) {
        QMessageBox::warning(this,
                             text("存在未完成任务"),
                             text("当前文件夹仍有未完成的文件操作。请先恢复、重试或放弃该任务。"));
        updateRecoveryButtons();
        return;
    }
    QString error;
    if (prepareNewPlan && !folderoperation::preparePlan(&plan, &error)) {
        QMessageBox::warning(this, text("文件操作计划无效"), error);
        return;
    }
    if (askConfirmation) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this,
            text("确认文件操作"),
            confirmationText,
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (answer != QMessageBox::Yes || busy()) {
            return;
        }
    }
    if (!folderoperation::savePlan(path, plan, &error)) {
        QMessageBox::warning(this, text("无法保存恢复记录"), error);
        return;
    }

    refreshAfterOperation_ = false;
    pendingPostRefreshStatus_.clear();
    operationPaused_ = false;
    pauseOperationsButton_->setText(text("暂停操作"));
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    statusLabel_->setText(text("正在准备文件操作..."));
    logView_->appendPlainText(
        QDateTime::currentDateTime().toString(text("HH:mm:ss "))
        + text("开始文件操作计划：%1 个待处理项，恢复记录 %2。")
              .arg(folderoperation::pendingOperationCount(plan))
              .arg(path));
    int loggedItems = 0;
    int suppressedItems = 0;
    for (const folderoperation::Operation& operation : plan.operations) {
        if (operation.state != folderoperation::Completed) {
            if (loggedItems < 50) {
                logView_->appendPlainText(text("  %1：%2")
                                              .arg(folderoperation::operationName(operation.type),
                                                   operation.relativePath));
                ++loggedItems;
            } else {
                ++suppressedItems;
            }
        }
    }
    if (suppressedItems > 0) {
        logView_->appendPlainText(text("  ... 其余 %1 项已省略显示").arg(suppressedItems));
    }
    auto pauseGate = std::make_shared<OperationPauseGate>();
    operationPause_ = pauseGate;
    auto planBox = std::make_shared<folderoperation::Plan>(plan);
    auto resultBox = std::make_shared<folderoperation::Result>();
    operationTaskHost_->start(
        [this, planBox, path, pauseGate, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const auto isCanceled = [&canceled, pauseGate]() {
                return canceled.load(std::memory_order_acquire)
                    || pauseGate->canceled.load(std::memory_order_acquire);
            };
            *resultBox = folderoperation::executePlan(
                planBox.get(),
                path,
                8ll * 1024ll * 1024ll,
                [this, pauseGate, &isCanceled]() {
                    QMutexLocker locker(&pauseGate->mutex);
                    if (!pauseGate->paused.load(std::memory_order_acquire)) {
                        return !isCanceled();
                    }
                    locker.unlock();
                    QMetaObject::invokeMethod(
                        this,
                        [this]() { operationPauseChanged(true); },
                        Qt::QueuedConnection);
                    locker.relock();
                    while (pauseGate->paused.load(std::memory_order_acquire) && !isCanceled()) {
                        pauseGate->cv.wait(&pauseGate->mutex);
                    }
                    const bool shouldContinue = !isCanceled();
                    locker.unlock();
                    QMetaObject::invokeMethod(
                        this,
                        [this]() { operationPauseChanged(false); },
                        Qt::QueuedConnection);
                    return shouldContinue;
                },
                isCanceled,
                [this, &isCanceled](const folderoperation::Progress& progress) {
                    if (isCanceled()) return;
                    QMetaObject::invokeMethod(
                        this,
                        [this, progress]() {
                            if (operationTaskHost_ && operationTaskHost_->isRunning()) {
                                updateOperationProgress(progress.operationsTotal,
                                                        progress.operationsCompleted,
                                                        progress.bytesTotal,
                                                        progress.bytesCompleted,
                                                        progress.currentPath,
                                                        progress.currentAction);
                            }
                        },
                        Qt::QueuedConnection);
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || isCanceled();
            out.error = resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            operationPause_.reset();
            operationPaused_ = false;
            pauseOperationsButton_->setText(text("暂停操作"));
            if (out.canceled || resultBox->canceled) {
                operationsCanceled();
            } else if (!out.ok || !resultBox->ok) {
                operationsFailed(out.error);
            } else {
                operationsCompleted();
            }
            setRunning(false);
            updateRecoveryButtons();
            if (refreshAfterOperation_) {
                refreshAfterOperation_ = false;
                startCompare();
            }
        });
    setRunning(true);
}

void FolderCompareDialog::togglePause()
{
    if (!operationTaskHost_ || !operationTaskHost_->isRunning() || !operationPause_) {
        return;
    }
    if (operationPaused_) {
        operationPause_->resume();
        pauseOperationsButton_->setEnabled(false);
        statusLabel_->setText(text("正在继续文件操作..."));
    } else {
        operationPause_->requestPause();
        pauseOperationsButton_->setEnabled(false);
        statusLabel_->setText(text("将在当前文件提交后暂停..."));
    }
}

void FolderCompareDialog::operationPauseChanged(bool paused)
{
    operationPaused_ = paused;
    pauseOperationsButton_->setText(paused ? text("继续操作") : text("暂停操作"));
    pauseOperationsButton_->setEnabled(operationTaskHost_ && operationTaskHost_->isRunning());
    statusLabel_->setText(paused
                              ? text("文件操作已在文件边界暂停。")
                              : text("文件操作已继续。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + (paused ? text("文件操作已暂停。")
                                        : text("文件操作已继续。")));
}

void FolderCompareDialog::updateOperationProgress(quint64 operationsTotal,
                                                  quint64 operationsCompleted,
                                                  quint64 bytesTotal,
                                                  quint64 bytesCompleted,
                                                  const QString& currentPath,
                                                  const QString& currentAction)
{
    const quint64 value = bytesTotal == 0
        ? (operationsTotal == 0 ? 0 : operationsCompleted * 1000 / operationsTotal)
        : qMin<quint64>(1000, bytesCompleted * 1000 / bytesTotal);
    progressBar_->setValue(static_cast<int>(value));
    statusLabel_->setText(text("正在%1：%2；已完成 %3 / %4 项，%5 / %6")
                              .arg(currentAction,
                                   currentPath,
                                   QString::number(operationsCompleted),
                                   QString::number(operationsTotal),
                                   formatSize(static_cast<qint64>(bytesCompleted)),
                                   formatSize(static_cast<qint64>(bytesTotal))));
}

void FolderCompareDialog::operationsCompleted()
{
    refreshAfterOperation_ = true;
    statusLabel_->setText(text("文件操作完成，正在刷新比较结果..."));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件操作计划全部完成，恢复记录已清除。"));
}

void FolderCompareDialog::operationsCanceled()
{
    refreshAfterOperation_ = true;
    const QString msg = text("文件操作已取消；已提交项保留，未完成项可恢复。");
    pendingPostRefreshStatus_ = msg;
    statusLabel_->setText(msg);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件操作已取消，恢复记录已保留。"));
}

void FolderCompareDialog::operationsFailed(const QString& error)
{
    refreshAfterOperation_ = true;
    const QString msg = text("文件操作失败：") + error + text("；失败项可重试。");
    pendingPostRefreshStatus_ = msg;
    statusLabel_->setText(msg);
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("文件操作失败：") + error);
}

void FolderCompareDialog::resumeOperations()
{
    if (busy() || leftRoot_.isEmpty() || rightRoot_.isEmpty()) {
        return;
    }
    folderoperation::Plan plan;
    QString error;
    const QString path = folderoperation::journalPath(leftRoot_, rightRoot_);
    if (!folderoperation::loadPlan(path, &plan, &error)) {
        QMessageBox::warning(this, text("无法恢复文件操作"), error);
        updateRecoveryButtons();
        return;
    }
    startOperationPlan(plan, QString(), false, false);
}

void FolderCompareDialog::retryOperations()
{
    resumeOperations();
}

void FolderCompareDialog::discardOperationRecovery()
{
    if (busy() || leftRoot_.isEmpty() || rightRoot_.isEmpty()) {
        return;
    }
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        text("放弃恢复"),
        text("只会删除未完成任务的恢复记录，不会回滚或删除已提交文件。是否继续？"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!folderoperation::discardPlan(folderoperation::journalPath(leftRoot_, rightRoot_),
                                      &error)) {
        QMessageBox::warning(this, text("无法放弃恢复"), error);
        return;
    }
    statusLabel_->setText(text("已放弃未完成任务的恢复记录；已提交文件保持不变。"));
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + text("已放弃文件操作恢复记录。"));
    updateRecoveryButtons();
}

void FolderCompareDialog::updateRecoveryButtons()
{
    const bool available = !busy()
        && !leftRoot_.isEmpty() && !rightRoot_.isEmpty()
        && QFileInfo::exists(folderoperation::journalPath(leftRoot_, rightRoot_));
    bool hasFailure = false;
    if (available) {
        folderoperation::Plan plan;
        QString error;
        if (folderoperation::loadPlan(folderoperation::journalPath(leftRoot_, rightRoot_),
                                      &plan,
                                      &error)) {
            for (const folderoperation::Operation& operation : plan.operations) {
                hasFailure = hasFailure || operation.state == folderoperation::Failed;
            }
        }
    }
    resumeOperationsButton_->setEnabled(available);
    retryOperationsButton_->setEnabled(available && hasFailure);
    discardRecoveryButton_->setEnabled(available);
}

void FolderCompareDialog::updateCopyButtons()
{
    int selectedLeft = 0;
    int selectedRight = 0;
    if (!busy() && table_->selectionModel()) {
        for (int entryIndex : selectedIndices()) {
            const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
            if (!entry.leftPath.isEmpty()) ++selectedLeft;
            if (!entry.rightPath.isEmpty()) ++selectedRight;
        }
    }
    copyToLeftButton_->setEnabled(selectedRight > 0);
    copyToRightButton_->setEnabled(selectedLeft > 0);
    moveToLeftButton_->setEnabled(selectedRight > 0);
    moveToRightButton_->setEnabled(selectedLeft > 0);
    deleteLeftButton_->setEnabled(selectedLeft > 0);
    deleteRightButton_->setEnabled(selectedRight > 0);
    renameLeftButton_->setEnabled(selectedLeft > 0);
    renameRightButton_->setEnabled(selectedRight > 0);
    updateSyncButton();
}

void FolderCompareDialog::updateSyncButton()
{
    bool hasSuggestion = false;
    if (!busy()) {
        for (int i = 0; i < entries_.size(); ++i) {
            const foldercompare::EntryStatus status = entries_.at(i).status;
            if (status != foldercompare::Equal && status != foldercompare::ReadError) {
                hasSuggestion = true;
                break;
            }
        }
    }
    syncButton_->setEnabled(hasSuggestion);
}

QString FolderCompareDialog::resolveVirtualPath(const QString& rawPath,
                                                bool* isSnapshotOut,
                                                QString* error)
{
    if (isSnapshotOut) *isSnapshotOut = false;
    if (rawPath.isEmpty()) return QString();

    const int hashPos = rawPath.indexOf(QLatin1Char('#'));
    if (hashPos > 0) {
        const QString snapPrefix = rawPath.left(hashPos);
        if (foldercompare::isSnapshotPath(snapPrefix)) {
            if (isSnapshotOut) *isSnapshotOut = true;
            return QString();
        }
    }

    const int bangPos = rawPath.indexOf(QLatin1Char('!'));
    if (bangPos > 0) {
        const QString archivePath = rawPath.left(bangPos);
        const QString innerPath = rawPath.mid(bangPos + 1);
        if (archivecompare::isSupportedArchivePath(archivePath) && !innerPath.isEmpty()) {
            if (!virtualExtractDir_ || !virtualExtractDir_->isValid()) {
                virtualExtractDir_ = std::make_unique<QTemporaryDir>(
                    QDir::tempPath() + QStringLiteral("/Compare_folder_arch_XXXXXX"));
            }
            if (!virtualExtractDir_->isValid()) {
                if (error) *error = text("无法创建归档预览临时目录。");
                return QString();
            }
            static quint64 extractCounter = 0;
            const QString leafName = QFileInfo(innerPath).fileName();
            const QString subDir = virtualExtractDir_->filePath(
                QStringLiteral("item_%1").arg(++extractCounter));
            QDir().mkpath(subDir);
            const QString outFile = QDir(subDir).filePath(
                leafName.isEmpty() ? QStringLiteral("entry.bin") : leafName);
            constexpr quint64 kMaxExtractBytes = 64ull * 1024ull * 1024ull;
            if (!archivecompare::extractEntry(archivePath, innerPath, outFile, kMaxExtractBytes, error)) {
                return QString();
            }
            QFile::setPermissions(outFile, QFileDevice::ReadOwner | QFileDevice::ReadUser);
            return outFile;
        }
    }
    return rawPath;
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

void FolderCompareDialog::openSelectedFile(int row, int)
{
    const QModelIndex index = model_->index(row, 0);
    const int entryIndex = index.isValid() ? index.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0 || entryIndex >= entries_.size()) {
        return;
    }
    const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) {
        return;
    }
    bool leftSnap = false;
    bool rightSnap = false;
    QString err;
    const QString resolvedLeft = resolveVirtualPath(entry.leftPath, &leftSnap, &err);
    if (!err.isEmpty()) {
        statusLabel_->setText(text("无法提取左侧归档条目：") + err);
        QMessageBox::warning(this, text("无法打开归档文件"), err);
        return;
    }
    const QString resolvedRight = resolveVirtualPath(entry.rightPath, &rightSnap, &err);
    if (!err.isEmpty()) {
        statusLabel_->setText(text("无法提取右侧归档条目：") + err);
        QMessageBox::warning(this, text("无法打开归档文件"), err);
        return;
    }
    if (resolvedLeft.isEmpty() && resolvedRight.isEmpty()) {
        statusLabel_->setText(
            (leftSnap || rightSnap)
                ? text("目录快照仅保存元数据与 CRC32 校验和，无法直接查看文件内容。")
                : text("当前条目无可打开的本地文件内容。"));
        return;
    }
    emit openFilesRequested(resolvedLeft, resolvedRight);
}

FolderCompareDialog::FileItem FolderCompareDialog::findFile(const QString& leftPath,
                                                            const QString& rightPath) const
{
    const QString normLeft = QDir::fromNativeSeparators(leftPath.trimmed());
    const QString normRight = QDir::fromNativeSeparators(rightPath.trimmed());
    for (const foldercompare::FolderEntry& entry : entries_) {
        if (entry.isDirectory) {
            continue;
        }
        const QString eLeft = QDir::fromNativeSeparators(entry.leftPath.trimmed());
        const QString eRight = QDir::fromNativeSeparators(entry.rightPath.trimmed());
        if (QString::compare(eLeft, normLeft, Qt::CaseInsensitive) == 0
            && QString::compare(eRight, normRight, Qt::CaseInsensitive) == 0) {
            return {QDir::fromNativeSeparators(entry.relativePath),
                    entry.leftPath, entry.rightPath, entry.status};
        }
    }
    return {};
}

FolderCompareDialog::FileItem FolderCompareDialog::findByRel(const QString& relPath) const
{
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    if (normRel.isEmpty()) {
        return {};
    }
    for (const foldercompare::FolderEntry& entry : entries_) {
        if (entry.isDirectory) {
            continue;
        }
        if (QString::compare(QDir::fromNativeSeparators(entry.relativePath),
                             normRel, Qt::CaseInsensitive) == 0) {
            return {QDir::fromNativeSeparators(entry.relativePath),
                    entry.leftPath, entry.rightPath, entry.status};
        }
    }
    return {};
}

FolderCompareDialog::FileItem FolderCompareDialog::stepDiffFile(const QString& currentRel,
                                                                int dir) const
{
    if (!model_ || dir == 0) {
        return {};
    }
    const QString normCur = QDir::fromNativeSeparators(currentRel.trimmed());
    int curRow = -1;
    QVector<QPair<int, FileItem>> diffs;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (entryIndex < 0 || entryIndex >= entries_.size()) {
            continue;
        }
        const foldercompare::FolderEntry& e = entries_.at(entryIndex);
        if (e.isDirectory || (e.leftPath.isEmpty() && e.rightPath.isEmpty())) {
            continue;
        }
        const QString eRel = QDir::fromNativeSeparators(e.relativePath);
        if (!normCur.isEmpty()
            && QString::compare(eRel, normCur, Qt::CaseInsensitive) == 0) {
            curRow = r;
        }
        if (e.status != foldercompare::Equal) {
            diffs.append({r, {eRel, e.leftPath, e.rightPath, e.status}});
        }
    }
    if (diffs.isEmpty()) {
        return {};
    }
    if (curRow < 0) {
        return dir > 0 ? diffs.first().second : diffs.last().second;
    }
    if (dir > 0) {
        for (const auto& pair : diffs) {
            if (pair.first > curRow) {
                return pair.second;
            }
        }
        return {};
    }
    for (int i = diffs.size() - 1; i >= 0; --i) {
        if (diffs.at(i).first < curRow) {
            return diffs.at(i).second;
        }
    }
    return {};
}

bool FolderCompareDialog::selectRel(const QString& relPath)
{
    if (!model_ || !pairedResults_) {
        return false;
    }
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    if (normRel.isEmpty()) {
        return false;
    }
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (entryIndex < 0 || entryIndex >= entries_.size()) {
            continue;
        }
        const foldercompare::FolderEntry& e = entries_.at(entryIndex);
        if (!e.isDirectory
            && QString::compare(QDir::fromNativeSeparators(e.relativePath),
                                normRel, Qt::CaseInsensitive) == 0) {
            return pairedResults_->selectRow(r);
        }
    }
    return false;
}

void FolderCompareDialog::diffPos(const QString& currentRel, int* pos, int* total) const
{
    int p = 0;
    int t = 0;
    const QString normCur = QDir::fromNativeSeparators(currentRel.trimmed());
    if (model_) {
        for (int r = 0; r < model_->rowCount(); ++r) {
            const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
            if (entryIndex < 0 || entryIndex >= entries_.size()) {
                continue;
            }
            const foldercompare::FolderEntry& e = entries_.at(entryIndex);
            if (e.isDirectory || e.status == foldercompare::Equal
                || (e.leftPath.isEmpty() && e.rightPath.isEmpty())) {
                continue;
            }
            ++t;
            if (!normCur.isEmpty()
                && QString::compare(QDir::fromNativeSeparators(e.relativePath),
                                    normCur, Qt::CaseInsensitive) == 0) {
                p = t;
            }
        }
    }
    if (pos) *pos = p;
    if (total) *total = t;
}

bool FolderCompareDialog::copyRel(const QString& relPath, bool toRight, QString* error)
{
    if (busy()) {
        if (error) *error = text("父文件夹正在运行任务，请稍后再试。");
        return false;
    }
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    int entryIndex = -1;
    for (int i = 0; i < entries_.size(); ++i) {
        if (!entries_.at(i).isDirectory
            && QString::compare(QDir::fromNativeSeparators(entries_.at(i).relativePath),
                                normRel, Qt::CaseInsensitive) == 0) {
            entryIndex = i;
            break;
        }
    }
    if (entryIndex < 0) {
        if (error) *error = text("未在当前文件夹结果中找到目标文件。");
        return false;
    }
    foldercompare::FolderEntry& entry = entries_[entryIndex];
    const QString source = toRight ? entry.leftPath : entry.rightPath;
    if (source.isEmpty()) {
        if (error) {
            *error = toRight ? text("左侧不存在该文件，无法复制到右侧。")
                             : text("右侧不存在该文件，无法复制到左侧。");
        }
        return false;
    }
    const QString dest = QDir(toRight ? rightRoot_ : leftRoot_).filePath(entry.relativePath);
    folderoperation::Plan plan;
    plan.leftRoot = leftRoot_;
    plan.rightRoot = rightRoot_;
    folderoperation::Operation op;
    op.type = folderoperation::CopyFile;
    op.sourcePath = source;
    op.destinationPath = dest;
    op.relativePath = entry.relativePath;
    op.expectedSize = toRight ? entry.leftSize : entry.rightSize;
    op.expectedModifiedMs = toRight ? entry.leftModifiedMs : entry.rightModifiedMs;
    if (toRight) {
        op.targetSize = entry.rightPath.isEmpty() ? -1 : entry.rightSize;
        op.targetModifiedMs = entry.rightModifiedMs;
    } else {
        op.targetSize = entry.leftPath.isEmpty() ? -1 : entry.leftSize;
        op.targetModifiedMs = entry.leftModifiedMs;
    }
    plan.operations.append(op);
    QString planError;
    if (!folderoperation::preparePlan(&plan, &planError)) {
        if (error) *error = planError;
        return false;
    }
    const folderoperation::Result res = folderoperation::executePlan(&plan, QString(), 1024 * 1024);
    if (!res.ok) {
        if (error) *error = res.error.isEmpty() ? text("复制失败。") : res.error;
        return false;
    }
    const QFileInfo dstInfo(dest);
    if (toRight) {
        entry.rightPath = dest;
        entry.rightSize = dstInfo.size();
        entry.rightModifiedMs = dstInfo.lastModified().toMSecsSinceEpoch();
    } else {
        entry.leftPath = dest;
        entry.leftSize = dstInfo.size();
        entry.leftModifiedMs = dstInfo.lastModified().toMSecsSinceEpoch();
    }
    entry.status = foldercompare::Equal;
    entry.detail.clear();
    model_->refreshModel();
    refreshTable();
    logView_->appendPlainText(QDateTime::currentDateTime().toString(text("HH:mm:ss "))
                              + (toRight ? text("子会话已复制到右侧：") : text("子会话已复制到左侧："))
                              + entry.relativePath);
    return true;
}

void FolderCompareDialog::setRunning(bool running)
{
    leftEdit_->setEnabled(!running);
    rightEdit_->setEnabled(!running);
    leftButton_->setEnabled(!running);
    rightButton_->setEnabled(!running);
    includeEdit_->setEnabled(!running);
    excludeEdit_->setEnabled(!running);
    exactCheck_->setEnabled(!running);
    hiddenCheck_->setEnabled(!running);
    emptyDirsCheck_->setEnabled(!running);
    modifiedTimeCheck_->setEnabled(!running);
    ignoreDstCheck_->setEnabled(!running);
    rulesCompareCheck_->setEnabled(!running);
    const bool enableRulesSub = !running && rulesCompareCheck_->isChecked();
    for (QCheckBox* sub : {rulesIgnoreWsCheck_, rulesIgnoreCaseCheck_,
                           rulesIgnoreEolCheck_, rulesIgnoreCommentsCheck_}) {
        if (sub) sub->setEnabled(enableRulesSub);
    }
    expandArchivesCheck_->setEnabled(!running);
    if (syncBackupCheck_) syncBackupCheck_->setEnabled(!running);
    if (filterBar_) filterBar_->setControlsEnabled(!running);
    if (touchButton_) touchButton_->setEnabled(!running && !entries_.isEmpty());
    modifiedTimeToleranceSpin_->setEnabled(!running);
    recompareAction_->setEnabled(!running);
    cancelAction_->setEnabled(running);
    filterCombo_->setEnabled(!running && !entries_.isEmpty());
    for (QAction* action : filterActions_) action->setEnabled(!running && !entries_.isEmpty());
    for (QPushButton* button : {structureButton_, filtersButton_, expandButton_,
                                collapseButton_, refreshButton_}) {
        button->setEnabled(!running && (button == filtersButton_
                                        || button == structureButton_
                                        || !entries_.isEmpty()));
    }
    exportButton_->setEnabled(!running && !entries_.isEmpty());
    if (printPreviewAction_) printPreviewAction_->setEnabled(canPrint());
    if (exportPdfAction_) exportPdfAction_->setEnabled(canPrint());
    syncOperationCombo_->setEnabled(!running);
    syncAcceptButton_->setEnabled(!running && !syncPreviewPlan_.operations.isEmpty());
    syncCancelPreviewButton_->setEnabled(!running);
    syncNowButton_->setEnabled(!running && syncPreviewAccepted_
                               && !syncPreviewPlan_.operations.isEmpty());
    pauseOperationsButton_->setEnabled(running && operationTaskHost_ && operationTaskHost_->isRunning());
    retryOperationsButton_->setEnabled(false);
    resumeOperationsButton_->setEnabled(false);
    discardRecoveryButton_->setEnabled(false);
    if (running) {
        for (QPushButton* button : {copyToLeftButton_, copyToRightButton_,
                                    moveToLeftButton_, moveToRightButton_,
                                    deleteLeftButton_, deleteRightButton_,
                                    renameLeftButton_, renameRightButton_}) {
            button->setEnabled(false);
        }
        syncButton_->setEnabled(false);
    } else {
        updateCopyButtons();
    }
    emit busyChanged();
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
