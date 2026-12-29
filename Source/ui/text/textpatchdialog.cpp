#include "textpatchdialog.h"
#include "apptheme.h"
#include "smoothscroll.h"
#include "texteditfile.h"
#include "toggleswitch.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString patchHunkStatusLabel(textpatch::HunkApplyStatus status)
{
    switch (status) {
    case textpatch::HunkApplyStatus::ExactMatch:
        return text("精确匹配");
    case textpatch::HunkApplyStatus::FuzzyOffset:
        return text("偏移匹配");
    case textpatch::HunkApplyStatus::Conflict:
        return text("冲突");
    }
    return QString();
}

} // namespace

TextPatchDialog::TextPatchDialog(Mode mode,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 const QString& leftText,
                                 const QString& rightText,
                                 QWidget* parent)
    : QDialog(parent),
      mode_(mode),
      leftPath_(leftPath),
      rightPath_(rightPath),
      leftText_(leftText),
      rightText_(rightText)
{
    setObjectName(mode_ == Mode::ExportPatch
                      ? QStringLiteral("textExportPatchDialog")
                      : QStringLiteral("textApplyPatchDialog"));
    resize(820, 560);
    if (mode_ == Mode::ExportPatch) {
        setWindowTitle(text("导出差异补丁 (.patch)"));
        setupExportUi();
        rebuildExportPreview();
    } else {
        setWindowTitle(text("应用差异补丁 (.patch)"));
        setupApplyUi();
    }
}

QString TextPatchDialog::generatedPatch() const
{
    return exportPreviewEdit_ ? exportPreviewEdit_->toPlainText() : QString();
}

void TextPatchDialog::setupExportUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* topCard = new QFrame(this);
    topCard->setProperty("unifiedGroup", true);
    auto* topRow = new QHBoxLayout(topCard);
    topRow->setContentsMargins(12, 8, 12, 8);
    topRow->setSpacing(8);
    topRow->addWidget(new QLabel(text("上下文行数："), topCard));
    contextSpin_ = new QSpinBox(topCard);
    contextSpin_->setObjectName(QStringLiteral("patchContextSpin"));
    contextSpin_->setRange(0, 20);
    contextSpin_->setValue(3);
    connect(contextSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &TextPatchDialog::rebuildExportPreview);
    topRow->addWidget(contextSpin_);

    exportSummaryLabel_ = new QLabel(topCard);
    exportSummaryLabel_->setObjectName(QStringLiteral("patchExportSummaryLabel"));
    exportSummaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    topRow->addWidget(exportSummaryLabel_, 1);
    root->addWidget(topCard);

    exportPreviewEdit_ = new QPlainTextEdit(this);
    exportPreviewEdit_->setObjectName(QStringLiteral("patchExportPreviewEdit"));
    exportPreviewEdit_->setReadOnly(true);
    exportPreviewEdit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    exportPreviewEdit_->setFont(apptheme::monoFont());
    root->addWidget(exportPreviewEdit_, 1);

    auto* bottomRow = new QHBoxLayout;
    auto* copyBtn = new QPushButton(text("复制到剪贴板"), this);
    copyBtn->setObjectName(QStringLiteral("patchCopyClipboardButton"));
    connect(copyBtn, &QPushButton::clicked, this, &TextPatchDialog::copyPatchToClipboard);
    bottomRow->addWidget(copyBtn);

    auto* saveBtn = new QPushButton(text("保存为 .patch 文件..."), this);
    saveBtn->setObjectName(QStringLiteral("patchSaveFileButton"));
    saveBtn->setProperty("primaryAction", true);
    saveBtn->setDefault(true);
    connect(saveBtn, &QPushButton::clicked, this, &TextPatchDialog::saveExportPatch);
    bottomRow->addWidget(saveBtn);

    bottomRow->addStretch(1);
    auto* closeBtn = new QPushButton(text("关闭"), this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomRow->addWidget(closeBtn);
    root->addLayout(bottomRow);
}

void TextPatchDialog::setupApplyUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* configCard = new QFrame(this);
    configCard->setProperty("unifiedGroup", true);
    auto* configLay = new QVBoxLayout(configCard);
    configLay->setContentsMargins(12, 10, 12, 10);
    configLay->setSpacing(8);

    auto* fileRow = new QHBoxLayout;
    fileRow->addWidget(new QLabel(text("补丁文件："), configCard));
    patchFileEdit_ = new QLineEdit(configCard);
    patchFileEdit_->setObjectName(QStringLiteral("patchSourcePathEdit"));
    patchFileEdit_->setPlaceholderText(text("选择 .patch / .diff 文件，或直接在下方粘贴补丁内容"));
    fileRow->addWidget(patchFileEdit_, 1);
    auto* browseBtn = new QPushButton(text("浏览..."), configCard);
    browseBtn->setObjectName(QStringLiteral("patchBrowseSourceButton"));
    connect(browseBtn, &QPushButton::clicked, this, &TextPatchDialog::browsePatchFile);
    fileRow->addWidget(browseBtn);
    configLay->addLayout(fileRow);

    auto* entryRow = new QHBoxLayout;
    entryRow->addWidget(new QLabel(text("补丁条目："), configCard));
    patchEntryCombo_ = new QComboBox(configCard);
    patchEntryCombo_->setObjectName(QStringLiteral("patchEntryCombo"));
    connect(patchEntryCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &TextPatchDialog::parseAndPreviewPatch);
    entryRow->addWidget(patchEntryCombo_, 1);

    reverseCheck_ = new ToggleSwitch(text("反向撤销补丁"), configCard);
    reverseCheck_->setObjectName(QStringLiteral("patchReverseCheck"));
    connect(reverseCheck_, &QCheckBox::toggled, this, &TextPatchDialog::parseAndPreviewPatch);
    entryRow->addWidget(reverseCheck_);
    configLay->addLayout(entryRow);

    auto* targetRow = new QHBoxLayout;
    targetRow->addWidget(new QLabel(text("目标文件："), configCard));
    targetSideCombo_ = new QComboBox(configCard);
    targetSideCombo_->setObjectName(QStringLiteral("patchTargetSideCombo"));
    targetSideCombo_->addItem(text("左侧文件"), QStringLiteral("left"));
    targetSideCombo_->addItem(text("右侧文件"), QStringLiteral("right"));
    targetSideCombo_->addItem(text("自定义路径"), QStringLiteral("custom"));
    connect(targetSideCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &TextPatchDialog::refreshTargetPathForSelection);
    targetRow->addWidget(targetSideCombo_);

    targetPathEdit_ = new QLineEdit(configCard);
    targetPathEdit_->setObjectName(QStringLiteral("patchTargetPathEdit"));
    connect(targetPathEdit_, &QLineEdit::editingFinished,
            this, &TextPatchDialog::parseAndPreviewPatch);
    targetRow->addWidget(targetPathEdit_, 1);

    targetBrowseButton_ = new QPushButton(text("选择..."), configCard);
    targetBrowseButton_->setObjectName(QStringLiteral("patchBrowseTargetButton"));
    connect(targetBrowseButton_, &QPushButton::clicked, this, &TextPatchDialog::browseTargetFile);
    targetRow->addWidget(targetBrowseButton_);
    configLay->addLayout(targetRow);
    root->addWidget(configCard);

    auto* splitter = new QSplitter(Qt::Vertical, this);
    splitter->setHandleWidth(4);
    splitter->setChildrenCollapsible(false);
    patchInputEdit_ = new QPlainTextEdit(this);
    patchInputEdit_->setObjectName(QStringLiteral("patchInputEdit"));
    patchInputEdit_->setPlaceholderText(text("在此粘贴统一差异补丁（包含 --- / +++ / @@ ... @@ 区段）..."));
    patchInputEdit_->setFont(apptheme::monoFont());
    connect(patchInputEdit_, &QPlainTextEdit::textChanged,
            this, &TextPatchDialog::parseAndPreviewPatch);
    splitter->addWidget(patchInputEdit_);

    hunkTable_ = new QTableWidget(0, 4, this);
    hunkTable_->setObjectName(QStringLiteral("patchHunkTable"));
    hunkTable_->setHorizontalHeaderLabels(
        {text("区段"), text("状态"), text("命中行"), text("说明")});
    hunkTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    hunkTable_->setColumnWidth(0, 140);
    hunkTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    hunkTable_->setColumnWidth(1, 88);
    hunkTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    hunkTable_->setColumnWidth(2, 76);
    hunkTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    hunkTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    hunkTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    hunkTable_->setAlternatingRowColors(true);
    hunkTable_->verticalHeader()->setVisible(false);
    hunkTable_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    hunkTable_->verticalHeader()->setDefaultSectionSize(26);
    hunkTable_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    hunkTable_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(hunkTable_);
    splitter->addWidget(hunkTable_);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    root->addWidget(splitter, 1);

    applySummaryLabel_ = new QLabel(text("请载入或粘贴补丁以预览区段匹配状态。"), this);
    applySummaryLabel_->setObjectName(QStringLiteral("patchApplySummaryLabel"));
    applySummaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    root->addWidget(applySummaryLabel_);

    auto* bottomRow = new QHBoxLayout;
    bottomRow->addStretch(1);
    auto* cancelBtn = new QPushButton(text("取消"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomRow->addWidget(cancelBtn);

    applyButton_ = new QPushButton(text("应用并保存"), this);
    applyButton_->setObjectName(QStringLiteral("patchApplyConfirmButton"));
    applyButton_->setProperty("primaryAction", true);
    applyButton_->setEnabled(false);
    connect(applyButton_, &QPushButton::clicked, this, &TextPatchDialog::applyPatchNow);
    bottomRow->addWidget(applyButton_);
    root->addLayout(bottomRow);

    if (leftPath_.isEmpty() && !rightPath_.isEmpty()) {
        targetSideCombo_->setCurrentIndex(1);
    }
    refreshTargetPathForSelection();
}

void TextPatchDialog::rebuildExportPreview()
{
    if (!exportPreviewEdit_ || !contextSpin_) return;
    textpatch::PatchOptions opts;
    opts.contextLines = contextSpin_->value();
    opts.leftLabel = leftPath_.isEmpty()
        ? QStringLiteral("a/left.txt")
        : (QStringLiteral("a/") + QFileInfo(leftPath_).fileName());
    opts.rightLabel = rightPath_.isEmpty()
        ? QStringLiteral("b/right.txt")
        : (QStringLiteral("b/") + QFileInfo(rightPath_).fileName());

    const QString patch = textpatch::buildUnifiedPatchFromText(leftText_, rightText_, opts);
    exportPreviewEdit_->setPlainText(patch);

    if (patch.isEmpty()) {
        exportSummaryLabel_->setText(text("左右文本完全一致，没有可导出的差异补丁。"));
        return;
    }
    const textpatch::ParsedPatch parsed = textpatch::parseUnifiedPatch(patch);
    int hunks = 0;
    int added = 0;
    int removed = 0;
    for (const auto& f : parsed.files) {
        hunks += f.hunks.size();
        for (const auto& h : f.hunks) {
            for (const QString& line : h.lines) {
                if (line.startsWith(QLatin1Char('+'))) ++added;
                else if (line.startsWith(QLatin1Char('-'))) ++removed;
            }
        }
    }
    exportSummaryLabel_->setText(
        text("共 %1 个区段，新增 %2 行，删除 %3 行。")
            .arg(hunks).arg(added).arg(removed));
}

void TextPatchDialog::copyPatchToClipboard()
{
    const QString patch = generatedPatch();
    if (patch.isEmpty()) {
        QMessageBox::information(this, text("复制补丁"), text("当前没有可复制的差异补丁内容。"));
        return;
    }
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(patch);
    }
    if (exportSummaryLabel_) {
        exportSummaryLabel_->setText(text("已将差异补丁复制到剪贴板。"));
    }
}

void TextPatchDialog::saveExportPatch()
{
    const QString patch = generatedPatch();
    if (patch.isEmpty()) {
        QMessageBox::information(this, text("导出补丁"), text("当前没有可导出的差异补丁内容。"));
        return;
    }
    const QString baseName = !leftPath_.isEmpty()
        ? (QFileInfo(leftPath_).completeBaseName() + QStringLiteral(".patch"))
        : QStringLiteral("changes.patch");
    const QString outPath = QFileDialog::getSaveFileName(
        this,
        text("保存差异补丁"),
        baseName,
        text("补丁文件 (*.patch *.diff);;所有文件 (*.*)"));
    if (outPath.isEmpty()) return;

    QString err;
    if (!textpatch::saveUnifiedPatch(outPath, patch, &err)) {
        QMessageBox::warning(this, text("保存补丁失败"), err);
        return;
    }
    QMessageBox::information(this, text("导出成功"),
                             text("已保存差异补丁到：\n%1").arg(outPath));
    accept();
}

void TextPatchDialog::browsePatchFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        text("选择补丁文件"),
        QString(),
        text("补丁文件 (*.patch *.diff);;所有文件 (*.*)"));
    if (path.isEmpty()) return;

    textedit::TextDocumentSnapshot snap;
    QString err;
    if (!textedit::loadTextDocument(path, 32ull * 1024ull * 1024ull, &snap, &err)) {
        QMessageBox::warning(this, text("读取补丁失败"), err);
        return;
    }
    patchFileEdit_->setText(path);
    patchInputEdit_->setPlainText(snap.text);
}

void TextPatchDialog::browseTargetFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("选择目标文本文件"), targetPathEdit_->text());
    if (path.isEmpty()) return;
    targetSideCombo_->setCurrentIndex(2);
    targetPathEdit_->setText(path);
    parseAndPreviewPatch();
}

void TextPatchDialog::refreshTargetPathForSelection()
{
    if (!targetSideCombo_ || !targetPathEdit_) return;
    const QString mode = targetSideCombo_->currentData().toString();
    if (mode == QLatin1String("left")) {
        targetPathEdit_->setText(leftPath_);
        targetPathEdit_->setReadOnly(true);
    } else if (mode == QLatin1String("right")) {
        targetPathEdit_->setText(rightPath_);
        targetPathEdit_->setReadOnly(true);
    } else {
        targetPathEdit_->setReadOnly(false);
    }
    parseAndPreviewPatch();
}

void TextPatchDialog::updateHunkTable(const textpatch::PatchApplyResult& result)
{
    hunkTable_->setRowCount(result.reports.size());
    for (int i = 0; i < result.reports.size(); ++i) {
        const auto& rep = result.reports.at(i);
        hunkTable_->setItem(i, 0, new QTableWidgetItem(QStringLiteral("#%1").arg(rep.hunkIndex)));
        hunkTable_->setItem(i, 1, new QTableWidgetItem(patchHunkStatusLabel(rep.status)));
        hunkTable_->setItem(i, 2, new QTableWidgetItem(
            rep.appliedLine > 0 ? QString::number(rep.appliedLine) : QStringLiteral("-")));
        hunkTable_->setItem(i, 3, new QTableWidgetItem(rep.detail));
    }
    hunkTable_->horizontalHeader()->setStretchLastSection(true);
}

void TextPatchDialog::parseAndPreviewPatch()
{
    if (!patchInputEdit_ || !patchEntryCombo_ || !hunkTable_ || !applyButton_) return;
    const QString raw = patchInputEdit_->toPlainText();
    const int prevIdx = patchEntryCombo_->currentIndex();

    parsedPatch_ = textpatch::parseUnifiedPatch(raw);
    patchEntryCombo_->blockSignals(true);
    patchEntryCombo_->clear();
    if (parsedPatch_.ok) {
        for (int i = 0; i < parsedPatch_.files.size(); ++i) {
            const auto& f = parsedPatch_.files.at(i);
            const QString label = text("%1 -> %2（%3 个区段）")
                                      .arg(f.oldPath, f.newPath)
                                      .arg(f.hunks.size());
            patchEntryCombo_->addItem(label, i);
        }
        const int nextIdx = (prevIdx >= 0 && prevIdx < parsedPatch_.files.size()) ? prevIdx : 0;
        patchEntryCombo_->setCurrentIndex(nextIdx);
    }
    patchEntryCombo_->blockSignals(false);

    if (!parsedPatch_.ok || parsedPatch_.files.isEmpty()) {
        hunkTable_->setRowCount(0);
        applySummaryLabel_->setText(
            raw.trimmed().isEmpty()
                ? text("请载入或粘贴补丁以预览区段匹配状态。")
                : parsedPatch_.error);
        applyButton_->setEnabled(false);
        return;
    }

    const QString targetPath = targetPathEdit_->text().trimmed();
    if (targetPath.isEmpty()) {
        hunkTable_->setRowCount(0);
        applySummaryLabel_->setText(text("请先选择要应用补丁的目标文件。"));
        applyButton_->setEnabled(false);
        return;
    }

    const int entryIdx = qBound(0, patchEntryCombo_->currentIndex(), parsedPatch_.files.size() - 1);
    const textpatch::PatchApplyResult preview = textpatch::applyPatchToFile(
        targetPath,
        parsedPatch_.files.at(entryIdx),
        reverseCheck_->isChecked(),
        true);

    updateHunkTable(preview);
    if (preview.ok) {
        applySummaryLabel_->setText(
            text("预览通过：共 %1 个区段可安全应用（其中偏移匹配 %2 个）。")
                .arg(preview.appliedHunks).arg(preview.offsetHunks));
        applyButton_->setEnabled(true);
    } else {
        applySummaryLabel_->setText(preview.error);
        applyButton_->setEnabled(false);
    }
}

void TextPatchDialog::applyPatchNow()
{
    if (!parsedPatch_.ok || parsedPatch_.files.isEmpty()) return;
    const QString targetPath = targetPathEdit_->text().trimmed();
    const int entryIdx = qBound(0, patchEntryCombo_->currentIndex(), parsedPatch_.files.size() - 1);
    const textpatch::PatchApplyResult res = textpatch::applyPatchToFile(
        targetPath,
        parsedPatch_.files.at(entryIdx),
        reverseCheck_->isChecked(),
        false);
    updateHunkTable(res);
    if (!res.ok) {
        applySummaryLabel_->setText(res.error);
        QMessageBox::warning(this, text("应用补丁失败"), res.error);
        return;
    }
    patchApplied_ = true;
    appliedTargetPath_ = targetPath;
    accept();
}
