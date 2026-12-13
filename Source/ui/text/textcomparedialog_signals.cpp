#include "textcomparedialog_internal.h"

using namespace textcomparedialog_detail;

void TextCompareDialog::connectDialogSignals(const TextCompareUiCtx& ctx)
{
    const auto setTopHeight = ctx.setTopHeight;

    connect(leftButton_, &QPushButton::clicked, this, &TextCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TextCompareDialog::browseRight);
    if (QLineEdit* le = leftEdit_->lineEdit()) {
        connect(le, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    if (QLineEdit* re = rightEdit_->lineEdit()) {
        connect(re, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(homeButton_, &QToolButton::clicked, this, &TextCompareDialog::close);
    connect(startButton_, &QToolButton::clicked, recompareAction_, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, cancelAction_, &QAction::trigger);
    connect(exportButton_, &QPushButton::clicked, this, &TextCompareDialog::exportReport);
    connect(editButton_, &QPushButton::clicked, this, &TextCompareDialog::openEditor);
    connect(leftSaveButton_, &QToolButton::clicked,
            this, &TextCompareDialog::saveInlineLeft);
    connect(rightSaveButton_, &QToolButton::clicked,
            this, &TextCompareDialog::saveInlineRight);
    connect(inlineRecompareTimer_, &QTimer::timeout,
            this, &TextCompareDialog::recompareInlineAsync);
    connect(alignController_, &TextAlignController::statusHint,
            statusLabel_, &QLabel::setText);
    connect(alignController_, &TextAlignController::undoRedoApplied, this, [this](bool) {
        setInlineDirty();
        runInlineRecompare(false, false, true);
    });
    connect(leftPreview_, &QPlainTextEdit::textChanged,
            this, &TextCompareDialog::scheduleInlineRecompare);
    connect(rightPreview_, &QPlainTextEdit::textChanged,
            this, &TextCompareDialog::scheduleInlineRecompare);
    connect(leftPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(rightPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(copyToRightAction_, &QAction::triggered,
            this, [this]() { openSectionEditor(true); });
    connect(copyToLeftAction_, &QAction::triggered,
            this, [this]() { openSectionEditor(false); });
    connect(alignWithAction_, &QAction::triggered,
            this, &TextCompareDialog::beginManualAlignment);
    connect(isolateLinesAction_, &QAction::triggered,
            this, &TextCompareDialog::isolateSelectedLines);
    connect(undoManualAlignmentAction_, &QAction::triggered,
            this, &TextCompareDialog::undoManualAlignment);
    connect(redoManualAlignmentAction_, &QAction::triggered,
            this, &TextCompareDialog::redoManualAlignment);
    connect(clearManualAlignmentsAction_, &QAction::triggered,
            this, &TextCompareDialog::clearAlignAll);
    leftPreview_->setAlignHandler(
        [this](quint64 line) { return completeManualAlignment(true, line); });
    rightPreview_->setAlignHandler(
        [this](quint64 line) { return completeManualAlignment(false, line); });
    connect(previousDifferenceAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        int row = currentDifference_ > 0 ? currentDifference_ - 1 : differences_.size() - 1;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextDifferenceAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        int row = currentDifference_ >= 0 ? currentDifference_ + 1 : 0;
        if (row >= differences_.size()) row = 0;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    leftPreview_->setCopyHandler([this](int row) {
        if (row >= 0 && row < differences_.size()) {
            showDifferencePreview(row);
        }
        openSectionEditor(true);
    });
    rightPreview_->setCopyHandler([this](int row) {
        if (row >= 0 && row < differences_.size()) {
            showDifferencePreview(row);
        }
        openSectionEditor(false);
    });
    connect(swapAction_, &QAction::triggered, this, [this]() {
        if (inlineEditing_) {
            if (isComparisonRunning()) return;
            applyingInlineDocument_ = true;
            const bool leftMod = leftPreview_->document()->isModified();
            const bool rightMod = rightPreview_->document()->isModified();
            std::swap(inlineLeftSnapshot_, inlineRightSnapshot_);
            std::swap(comparedLeftPath_, comparedRightPath_);
            const QString leftPath = pathText(leftEdit_);
            setPathText(leftEdit_, pathText(rightEdit_));
            setPathText(rightEdit_, leftPath);
            alignController_->swapSides(leftMod, rightMod);
            applyingInlineDocument_ = false;
            const QString leftMeta = leftMetadataLabel_->text();
            leftMetadataLabel_->setText(rightMetadataLabel_->text());
            rightMetadataLabel_->setText(leftMeta);
            encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
            runInlineRecompare(true, false, true);
            return;
        }
        const QString leftPath = pathText(leftEdit_);
        setPathText(leftEdit_, pathText(rightEdit_));
        setPathText(rightEdit_, leftPath);
        rememberCurrentPaths();
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
        encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
        if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    const auto sectionStartForRow = [this](int row) {
        row = qBound(0, row, differences_.size() - 1);
        while (row > 0
               && differenceBlockA_.value(row, -1)
                   == differenceBlockA_.value(row - 1, -1) + 1
               && differenceBlockB_.value(row, -1)
                   == differenceBlockB_.value(row - 1, -1) + 1) {
            --row;
        }
        return row;
    };
    connect(previousSectionAction_, &QAction::triggered, this, [this, sectionStartForRow]() {
        if (differences_.isEmpty()) return;
        const QPair<int, int> section = currentDifferenceSection();
        int row = section.first > 0 ? section.first - 1 : differences_.size() - 1;
        row = sectionStartForRow(row);
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextSectionAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        const QPair<int, int> section = currentDifferenceSection();
        int row = section.first < 0 ? 0 : section.first + section.second;
        if (row >= differences_.size()) row = 0;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(differenceListButton_, &QPushButton::toggled, this, [this](bool visible) {
        table_->setVisible(visible);
        differenceListButton_->setText(visible ? text("隐藏差异列表") : text("显示差异列表"));
    });
    connect(advancedButton_, &QToolButton::toggled, this,
            [this, setTopHeight](bool visible) {
        advancedWidget_->setVisible(visible);
        if (QWidget* advancedRow = advancedWidget_->parentWidget()) {
            advancedRow->setVisible(visible);
        }
        setTopHeight();
    });
    connect(leftEdit_->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        rememberPath(leftEdit_, pathText(leftEdit_));
        leftEdit_->lineEdit()->setCursorPosition(0);
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
    });
    connect(rightEdit_->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
    });
    connect(leftEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(leftEdit_, pathText(leftEdit_));
        leftEdit_->lineEdit()->setCursorPosition(0);
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
    });
    connect(rightEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
    });
    connect(leftEdit_, &QComboBox::currentTextChanged, this,
            [this](const QString&) {
        clearTextBookmarks(false);
        clearAlign();
        emit sessionStateChanged();
    });
    connect(rightEdit_, &QComboBox::currentTextChanged, this,
            [this](const QString&) {
        clearTextBookmarks(false);
        clearAlign();
        emit sessionStateChanged();
    });
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(structuredFormatCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
        emit sessionStateChanged();
        if (isComparisonRunning()) return;
        if (inlineEditing_ && !applyingInlineDocument_) {
            recompareInlineText();
        } else if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(alignModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
        const auto mode = static_cast<textcompare::AlignMode>(
            alignModeCombo_->currentData().toInt());
        closenessCheck_->setEnabled(!isComparisonRunning() && mode == textcompare::AlignMode::Standard);
        skewSpin_->setEnabled(!isComparisonRunning() && mode != textcompare::AlignMode::Unaligned);
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(skewSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(closenessCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(neverAlignCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    for (QCheckBox* ruleCheck : {ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_,
                                 compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_}) {
        connect(ruleCheck, &QCheckBox::toggled, this, [this](bool) {
            emit sessionStateChanged();
            if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
        });
    }
    connect(ignoreRegexEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(replacementRulesEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(detectMovedCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(minorDifferencesButton_, &QToolButton::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (isComparisonRunning()) return;
        if (inlineEditing_ && !applyingInlineDocument_) {
            recompareInlineText();
        } else if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(maxDifferencesSpin_, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int) { emit sessionStateChanged(); });
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(leftPreview_, &QPlainTextEdit::cursorPositionChanged,
            this, [this]() {
        syncBookmarks();
        syncAlign();
    });
    connect(rightPreview_, &QPlainTextEdit::cursorPositionChanged,
            this, [this]() {
        syncBookmarks();
        syncAlign();
    });
    const std::function<void(int)> expandFilteredLines = [this](int blockNumber) {
        const bool leftExpanded = leftPreview_->expandFoldAt(blockNumber);
        const bool rightExpanded = rightPreview_->expandFoldAt(blockNumber);
        if (leftExpanded || rightExpanded) {
            gutter_->update();
            updateOverviewViewport();
        }
    };
    leftPreview_->setFoldHandler(expandFilteredLines);
    rightPreview_->setFoldHandler(expandFilteredLines);
    gutter_->setCopyHandler([this](int row, bool leftToRight) {
        if (row >= 0 && row < differences_.size()) {
            table_->selectRow(row);
            showDifferencePreview(row);
        }
        applyHunkInline(row, leftToRight);
    });
    connect(overview_, &DiffOverviewWidget::differenceActivated, this, [this](int row) {
        if (row < 0 || row >= differences_.size()) return;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(overview_, &DiffOverviewWidget::logicalOffsetActivated,
            this, [this](quint64 logicalOffset) {
        if (overviewUsesPreviewLines_ && previewDocumentsLoaded_) {
            const quint64 totalLines = static_cast<quint64>((std::max)(
                leftPreview_->document()->blockCount(),
                rightPreview_->document()->blockCount()));
            if (totalLines == 0) return;
            const int maximum = leftPreview_->verticalScrollBar()->maximum();
            leftPreview_->verticalScrollBar()->setValue(static_cast<int>(
                logicalOffset * static_cast<quint64>(maximum) / totalLines));
            return;
        }
        const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
        const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
        const quint64 totalBytes = static_cast<quint64>((std::max)(leftSize, rightSize));
        if (totalBytes == 0) return;
        const int maximum = leftPreview_->verticalScrollBar()->maximum();
        leftPreview_->verticalScrollBar()->setValue(static_cast<int>(
            logicalOffset * static_cast<quint64>(maximum) / totalBytes));
    });
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
        openSelectedOffset(index.row(), index.column());
    });
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& index) {
        showDifferencePreview(index.row());
    });
    connect(leftPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = leftPreview_->verticalScrollBar()->maximum();
        const int targetMaximum = rightPreview_->verticalScrollBar()->maximum();
        rightPreview_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
    });
    connect(rightPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = rightPreview_->verticalScrollBar()->maximum();
        const int targetMaximum = leftPreview_->verticalScrollBar()->maximum();
        leftPreview_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
    });
    connect(leftPreview_->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = leftPreview_->horizontalScrollBar()->maximum();
        const int targetMaximum = rightPreview_->horizontalScrollBar()->maximum();
        rightPreview_->horizontalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
    });
    connect(rightPreview_->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = rightPreview_->horizontalScrollBar()->maximum();
        const int targetMaximum = leftPreview_->horizontalScrollBar()->maximum();
        leftPreview_->horizontalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
    });
}
