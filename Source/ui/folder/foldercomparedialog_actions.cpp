#include "foldercomparedialog_internal.h"

using namespace foldercomparedialog_detail;

BatchRenameDialog::BatchRenameDialog(const QVector<foldercompare::FolderEntry>& entries,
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

void BatchRenameDialog::updatePreview()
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

void FolderCompareDialog::renameSelectedLeft()
{
    renameSelected(false);
}

void FolderCompareDialog::renameSelectedRight()
{
    renameSelected(true);
}

void FolderCompareDialog::renameSelected(bool onRight)
{
    if (busy() || !table_->selectionModel()) return;
    QVector<foldercompare::FolderEntry> targets;
    for (int entryIndex : selectedIndices()) {
        const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (!source.isEmpty()) targets.append(entry);
    }
    if (targets.isEmpty()) {
        QMessageBox::information(this,
                                 text("没有可重命名文件"),
                                 text("所选结果在指定侧没有普通文件。"));
        return;
    }
    if (targets.size() > 1) {
        BatchRenameDialog dialog(targets, onRight, leftRoot_, rightRoot_, this);
        if (dialog.exec() != QDialog::Accepted) return;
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
    if (!accepted) return;
    QString nameError;
    if (!folderrename::isValidName(newName, &nameError)) {
        QMessageBox::warning(this, text("文件名无效"), nameError);
        return;
    }
    if (newName == currentName) {
        QMessageBox::information(this, text("文件名未变化"), text("新文件名与当前文件名相同。"));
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

void FolderCompareDialog::saveSnapshot(bool rightSide)
{
    if (busy()) return;
    const QString root = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    if (root.isEmpty() || !QFileInfo(root).isDir()) {
        QMessageBox::warning(this, text("无法生成快照"),
                             text("请先在%1选择一个有效的本地文件夹。").arg(rightSide ? text("右侧") : text("左侧")));
        return;
    }
    const QString defaultName = QDir(root).dirName() + QStringLiteral(".bfcsnap");
    const QString outPath = QFileDialog::getSaveFileName(
        this, text("保存目录快照"), defaultName, text("目录快照 (*.bfcsnap);;所有文件 (*.*)"));
    if (outPath.isEmpty()) return;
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
            if (canceled.load(std::memory_order_relaxed)) return {false, true, QString()};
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
    if (busy()) return;
    const QString snapPath = QFileDialog::getOpenFileName(
        this, text("选择目录快照 (.bfcsnap)"), QString(), text("目录快照 (*.bfcsnap);;所有文件 (*.*)"));
    if (snapPath.isEmpty()) return;
    setInputPath(rightSide, snapPath);
    if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
        startCompare();
    }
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

void FolderCompareDialog::openSelectedFile(int row, int)
{
    const QModelIndex index = model_->index(row, 0);
    const int entryIndex = index.isValid() ? index.data(Qt::UserRole).toInt() : -1;
    if (entryIndex < 0) {
        if (model_->toggleDirectory(row)) {
            pairedResults_->refreshNavigation();
        }
        return;
    }
    if (entryIndex >= entries_.size()) return;
    const foldercompare::FolderEntry& entry = entries_.at(entryIndex);
    if (entry.isDirectory || (entry.leftPath.isEmpty() && entry.rightPath.isEmpty())) return;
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
        if (entry.isDirectory) continue;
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
    if (normRel.isEmpty()) return {};
    for (const foldercompare::FolderEntry& entry : entries_) {
        if (entry.isDirectory) continue;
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
    if (!model_ || dir == 0) return {};
    const QString normCur = QDir::fromNativeSeparators(currentRel.trimmed());
    int curRow = -1;
    QVector<QPair<int, FileItem>> diffs;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (entryIndex < 0 || entryIndex >= entries_.size()) continue;
        const foldercompare::FolderEntry& e = entries_.at(entryIndex);
        if (e.isDirectory || (e.leftPath.isEmpty() && e.rightPath.isEmpty())) continue;
        const QString eRel = QDir::fromNativeSeparators(e.relativePath);
        if (!normCur.isEmpty() && QString::compare(eRel, normCur, Qt::CaseInsensitive) == 0) {
            curRow = r;
        }
        if (e.status != foldercompare::Equal) {
            diffs.append({r, {eRel, e.leftPath, e.rightPath, e.status}});
        }
    }
    if (diffs.isEmpty()) return {};
    if (curRow < 0) return dir > 0 ? diffs.first().second : diffs.last().second;
    if (dir > 0) {
        for (const auto& pair : diffs) {
            if (pair.first > curRow) return pair.second;
        }
        return {};
    }
    for (int i = diffs.size() - 1; i >= 0; --i) {
        if (diffs.at(i).first < curRow) return diffs.at(i).second;
    }
    return {};
}

bool FolderCompareDialog::selectRel(const QString& relPath)
{
    if (!model_ || !pairedResults_) return false;
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    if (normRel.isEmpty()) return false;
    for (int r = 0; r < model_->rowCount(); ++r) {
        const int entryIndex = model_->index(r, 0).data(Qt::UserRole).toInt();
        if (entryIndex < 0 || entryIndex >= entries_.size()) continue;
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
            if (entryIndex < 0 || entryIndex >= entries_.size()) continue;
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
