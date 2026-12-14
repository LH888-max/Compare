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
    connect(leftPreview_->document(), &QTextDocument::contentsChange,
            this, [this](int, int charsRemoved, int charsAdded) {
        if (charsRemoved > 0 || charsAdded > 0) scheduleInlineRecompare();
    });
    connect(rightPreview_->document(), &QTextDocument::contentsChange,
            this, [this](int, int charsRemoved, int charsAdded) {
        if (charsRemoved > 0 || charsAdded > 0) scheduleInlineRecompare();
    });
    connect(leftPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(rightPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(copyToRightAction_, &QAction::triggered,
            this, [this]() { applyCurrentSectionCopy(true); });
    connect(copyToLeftAction_, &QAction::triggered,
            this, [this]() { applyCurrentSectionCopy(false); });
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
        applyCurrentSectionCopy(true);
    });
    rightPreview_->setCopyHandler([this](int row) {
        if (row >= 0 && row < differences_.size()) {
            showDifferencePreview(row);
        }
        applyCurrentSectionCopy(false);
    });
    leftPreview_->setContextMenuHook([this](QMenu* menu, int blockNumber) {
        populateEditorContextMenu(leftPreview_, menu, blockNumber);
    });
    rightPreview_->setContextMenuHook([this](QMenu* menu, int blockNumber) {
        populateEditorContextMenu(rightPreview_, menu, blockNumber);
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
            rememberCurrentPaths();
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
        recompareIfReady();
    });
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, [this](bool) {
        recompareIfReady();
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
    if (QAbstractItemView* lv = leftEdit_->view()) {
        connect(lv, &QAbstractItemView::clicked, this, [this](const QModelIndex&) {
            QTimer::singleShot(0, this, [this]() {
                if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()
                    && !isComparisonRunning()
                    && confirmDiscardInlineEdits(text("切换左侧文件"))) {
                    leaveInline();
                    startCompare();
                }
            });
        });
    }
    if (QAbstractItemView* rv = rightEdit_->view()) {
        connect(rv, &QAbstractItemView::clicked, this, [this](const QModelIndex&) {
            QTimer::singleShot(0, this, [this]() {
                if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()
                    && !isComparisonRunning()
                    && confirmDiscardInlineEdits(text("切换右侧文件"))) {
                    leaveInline();
                    startCompare();
                }
            });
        });
    }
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
        recompareIfReady();
    });
    connect(skewSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        emit sessionStateChanged();
        recompareIfReady();
    });
    connect(closenessCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        recompareIfReady();
    });
    connect(neverAlignCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        recompareIfReady();
    });
    for (QCheckBox* ruleCheck : {ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_,
                                 compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_}) {
        connect(ruleCheck, &QCheckBox::toggled, this, [this](bool) {
            emit sessionStateChanged();
            recompareIfReady();
        });
    }
    connect(ignoreRegexEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        recompareIfReady();
    });
    connect(replacementRulesEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        recompareIfReady();
    });
    connect(detectMovedCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        recompareIfReady();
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
        syncCursorStatus(leftPreview_);
    });
    connect(rightPreview_, &QPlainTextEdit::cursorPositionChanged,
            this, [this]() {
        syncBookmarks();
        syncAlign();
        syncCursorStatus(rightPreview_);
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
        const int targetMaximum = rightPreview_->horizontalScrollBar()->maximum();
        rightPreview_->horizontalScrollBar()->setValue(qBound(0, value, targetMaximum));
        synchronizingPreviewScroll_ = false;
    });
    connect(rightPreview_->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int targetMaximum = leftPreview_->horizontalScrollBar()->maximum();
        leftPreview_->horizontalScrollBar()->setValue(qBound(0, value, targetMaximum));
        synchronizingPreviewScroll_ = false;
    });
}

void TextCompareDialog::recompareIfReady()
{
    if (isComparisonRunning() || applyingInlineDocument_) return;
    if (inlineEditing_) {
        recompareInlineText();
    } else if (comparisonAvailable_) {
        startCompare();
    }
}

void TextCompareDialog::syncCursorStatus(TextPreviewEdit* editor)
{
    if (!editor || applyingInlineDocument_ || navigatingDifference_) return;
    const QTextCursor c = editor->textCursor();
    const int blockNum = c.blockNumber();
    const quint64 lineNum = editor->sourceLineAt(blockNum);
    const int colNum = c.positionInBlock() + 1;
    QLabel* ruler = (editor == rightPreview_) ? rightRulerLabel_ : leftRulerLabel_;
    if (ruler) {
        ruler->setText(lineNum == 0 ? text("-:-") : text("%1:%2").arg(lineNum).arg(colNum));
    }
    if (!previewDocumentsLoaded_) return;
    const QVector<int>& blocks = (editor == rightPreview_) ? differenceBlockB_ : differenceBlockA_;
    for (int i = 0; i < blocks.size(); ++i) {
        if (blocks.at(i) == blockNum) {
            if (currentDifference_ != i) {
                currentDifference_ = i;
                setLineDetails(i);
            }
            return;
        }
    }
}

void TextCompareDialog::populateEditorContextMenu(TextPreviewEdit* editor, QMenu* menu, int blockNumber)
{
    if (!editor || !menu) return;
    const bool isRight = (editor == rightPreview_);
    QAction* firstAction = menu->actions().isEmpty() ? nullptr : menu->actions().first();
    const auto insertTop = [menu, firstAction](QAction* act) {
        if (firstAction) menu->insertAction(firstAction, act);
        else menu->addAction(act);
    };
    if (comparisonAvailable_ && previewDocumentsLoaded_ && !maxDifferencesReached_) {
        const QVector<int>& blocks = isRight ? differenceBlockB_ : differenceBlockA_;
        int hitRow = -1;
        for (int i = 0; i < blocks.size(); ++i) {
            if (blocks.at(i) == blockNumber) { hitRow = i; break; }
        }
        if (hitRow >= 0) {
            QAction* copyHunk = new QAction(isRight ? text("复制到左侧（当前差异段）")
                                                    : text("复制到右侧（当前差异段）"), menu);
            connect(copyHunk, &QAction::triggered, this, [this, hitRow, isRight]() {
                showDifferencePreview(hitRow, false);
                applyCurrentSectionCopy(!isRight);
            });
            insertTop(copyHunk);
            if (firstAction) menu->insertSeparator(firstAction);
        }
    }
    menu->addSeparator();
    menu->addAction(text("查找 (Ctrl+F)"), this, [this]() { showFindBar(false); });
    menu->addAction(text("查找并替换 (Ctrl+H)"), this, [this]() { showFindBar(true); });
    menu->addAction(text("跳转到行 (Ctrl+G)"), this, &TextCompareDialog::goToLinePrompt);
    menu->addSeparator();
    if (alignWithAction_) menu->addAction(alignWithAction_);
    if (isolateLinesAction_) menu->addAction(isolateLinesAction_);
}

bool TextCompareDialog::confirmDiscardInlineEdits(const QString& actionLabel)
{
    if (!inlineEditing_ || !hasInlineChanges()) return true;
    QMessageBox box(QMessageBox::Question, text("存在未保存的编辑"),
                    text("当前有未保存的文本修改，%1将丢失这些修改。是否先保存？").arg(actionLabel),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    if (auto* b = box.button(QMessageBox::Save)) b->setText(text("保存并继续"));
    if (auto* b = box.button(QMessageBox::Discard)) b->setText(text("放弃修改"));
    if (auto* b = box.button(QMessageBox::Cancel)) b->setText(text("取消"));
    const int chosen = box.exec();
    if (chosen == QMessageBox::Cancel) return false;
    if (chosen == QMessageBox::Save) return saveDirty();
    return true;
}
