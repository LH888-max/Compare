#include "textcomparedialog_internal.h"
#include "textaligncontroller.h"
#include "textpatch.h"
#include "textpatchdialog.h"
#include "textrulepresets.h"
#include "textrulepresetsdialog.h"

#include <QActionGroup>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>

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
        if (charsRemoved > 0 || charsAdded > 0) {
            scheduleInlineRecompare();
            if (wordWrapAction_ && wordWrapAction_->isChecked()) scheduleWrapHeightSync();
        }
    });
    connect(rightPreview_->document(), &QTextDocument::contentsChange,
            this, [this](int, int charsRemoved, int charsAdded) {
        if (charsRemoved > 0 || charsAdded > 0) {
            scheduleInlineRecompare();
            if (wordWrapAction_ && wordWrapAction_->isChecked()) scheduleWrapHeightSync();
        }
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
        if (isStructuredTreeActive()) {
            structuredTreePanel_->stepDiff(-1);
            return;
        }
        if (inlineRecomparePending_ || differences_.isEmpty()) return;
        int row = currentDifference_ > 0 ? currentDifference_ - 1 : differences_.size() - 1;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextDifferenceAction_, &QAction::triggered, this, [this]() {
        if (isStructuredTreeActive()) {
            structuredTreePanel_->stepDiff(1);
            return;
        }
        if (inlineRecomparePending_ || differences_.isEmpty()) return;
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
            std::swap(leftEncodingOverride_, rightEncodingOverride_);
            const QString leftPath = pathText(leftEdit_);
            setPathText(leftEdit_, pathText(rightEdit_));
            setPathText(rightEdit_, leftPath);
            rememberCurrentPaths();
            alignController_->swapSides(leftMod, rightMod);
            applyingInlineDocument_ = false;
            const QString leftMeta = leftMetadataLabel_->text();
            leftMetadataLabel_->setText(rightMetadataLabel_->text());
            rightMetadataLabel_->setText(leftMeta);
            encodingLabel_->setText(encodingCapsuleText(
                pathText(leftEdit_), pathText(rightEdit_),
                leftEncodingOverride_, rightEncodingOverride_));
            runInlineRecompare(true, false, true);
            return;
        }
        const QString leftPath = pathText(leftEdit_);
        std::swap(leftEncodingOverride_, rightEncodingOverride_);
        setPathText(leftEdit_, pathText(rightEdit_));
        setPathText(rightEdit_, leftPath);
        rememberCurrentPaths();
        refreshEncodingLabels();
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
        if (inlineRecomparePending_ || differences_.isEmpty()) return;
        const QPair<int, int> section = currentDifferenceSection();
        int row = section.first > 0 ? section.first - 1 : differences_.size() - 1;
        row = sectionStartForRow(row);
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextSectionAction_, &QAction::triggered, this, [this]() {
        if (inlineRecomparePending_ || differences_.isEmpty()) return;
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
        refreshEncodingLabels();
    });
    connect(rightEdit_->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        refreshEncodingLabels();
    });
    connect(leftEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(leftEdit_, pathText(leftEdit_));
        leftEdit_->lineEdit()->setCursorPosition(0);
        refreshEncodingLabels();
    });
    connect(rightEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        refreshEncodingLabels();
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
        if (isStructuredTreeActive()) {
            if (structuredTreePanel_->hasDirtySide(false) || structuredTreePanel_->hasDirtySide(true)) {
                const auto choice = QMessageBox::question(
                    this, text("未保存的语义合并"),
                    text("树形语义视图中存在未保存的节点合并修改，切换格式前是否保存？"),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                    QMessageBox::Save);
                if (choice == QMessageBox::Cancel) {
                    return;
                }
                if (choice == QMessageBox::Save) {
                    bool ok = true;
                    if (structuredTreePanel_->hasDirtySide(false)) ok = saveStructuredTreeSide(false) && ok;
                    if (structuredTreePanel_->hasDirtySide(true)) ok = saveStructuredTreeSide(true) && ok;
                    if (!ok) return;
                } else {
                    structuredTreePanel_->clear();
                    emit inlineDirtyChanged(hasUnsavedChanges());
                }
            }
            reloadStructuredTree();
        }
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
            scheduleWrapHeightSync();
            gutter_->refreshLayout();
            updateOverviewViewport();
            refreshViewportHighlights();
        }
    };
    leftPreview_->setFoldHandler(expandFilteredLines);
    rightPreview_->setFoldHandler(expandFilteredLines);
    gutter_->setSelectHandler([this](int row) {
        if (inlineRecomparePending_ || row < 0 || row >= differences_.size()) return;
        table_->selectRow(row);
        showDifferencePreview(row, true);
    });
    const auto onPreviewLayoutChanged = [this]() {
        scheduleWrapHeightSync();
        gutter_->refreshLayout();
        refreshViewportHighlights();
    };
    leftPreview_->setLayoutChangedHandler(onPreviewLayoutChanged);
    rightPreview_->setLayoutChangedHandler(onPreviewLayoutChanged);
    connect(overview_, &DiffOverviewWidget::differenceActivated, this, [this](int row) {
        if (inlineRecomparePending_ || row < 0 || row >= differences_.size()) return;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(overview_, &DiffOverviewWidget::logicalOffsetActivated,
            this, [this](quint64 logicalOffset) {
        if (overviewUsesPreviewLines_ && previewDocumentsLoaded_) {
            const int maximum = leftPreview_->verticalScrollBar()->maximum();
            if (maximum <= 0) return;
            const int targetVal = (wordWrapAction_ && wordWrapAction_->isChecked())
                ? textwrap::scrollValueForBlock(leftPreview_, static_cast<int>(logicalOffset))
                : qBound(0, static_cast<int>(logicalOffset), maximum);
            leftPreview_->verticalScrollBar()->setValue(targetVal);
            return;
        }
        requestLargeFileWindowAtOffset(logicalOffset, logicalOffset, 0, 0, -1);
    });
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
        openSelectedOffset(index.row(), index.column());
    });
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& index) {
        if (inlineRecomparePending_) return;
        showDifferencePreview(index.row());
    });
    connect(leftPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        syncWrappedVerticalScroll(leftPreview_, rightPreview_);
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
        refreshViewportHighlights();
    });
    connect(rightPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        syncWrappedVerticalScroll(rightPreview_, leftPreview_);
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
        refreshViewportHighlights();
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
    if (comparisonAvailable_ && previewDocumentsLoaded_ && !maxDifferencesReached_ && !inlineRecomparePending_) {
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

void TextCompareDialog::setupV63Actions(QMenu* fileMenu,
                                        QMenu* editMenu,
                                        QMenu* searchMenu,
                                        QHBoxLayout* advancedRow3)
{
    if (fileMenu) {
        fileMenu->addSeparator();
        exportPatchAction_ = fileMenu->addAction(text("导出差异补丁 (.patch)..."));
        exportPatchAction_->setObjectName(QStringLiteral("textExportPatchAction"));
        exportPatchAction_->setToolTip(text("将当前左右文本差异生成标准统一差异补丁文件"));
        connect(exportPatchAction_, &QAction::triggered,
                this, &TextCompareDialog::openExportPatchDialog);

        applyPatchAction_ = fileMenu->addAction(text("应用差异补丁 (.patch)..."));
        applyPatchAction_->setObjectName(QStringLiteral("textApplyPatchAction"));
        applyPatchAction_->setToolTip(text("载入或粘贴 .patch 补丁，预览区段匹配状态并安全写入文件"));
        connect(applyPatchAction_, &QAction::triggered,
                this, &TextCompareDialog::openApplyPatchDialog);
    }

    if (editMenu) {
        editMenu->addSeparator();
        rulePresetsAction_ = editMenu->addAction(text("不重要文本规则预设..."));
        rulePresetsAction_->setObjectName(QStringLiteral("textRulePresetsAction"));
        rulePresetsAction_->setToolTip(text("从常用工程正则预设中快速勾选不重要文本忽略规则"));
        connect(rulePresetsAction_, &QAction::triggered,
                this, &TextCompareDialog::openRulePresetsDialog);
    }

    if (advancedRow3) {
        rulePresetsButton_ = new QPushButton(text("预设..."), this);
        rulePresetsButton_->setObjectName(QStringLiteral("textRulePresetsButton"));
        rulePresetsButton_->setProperty("compactAction", true);
        rulePresetsButton_->setToolTip(text("打开不重要文本规则预设管理器"));
        connect(rulePresetsButton_, &QPushButton::clicked,
                this, &TextCompareDialog::openRulePresetsDialog);
        const int regexIdx = advancedRow3->indexOf(ignoreRegexEdit_);
        if (regexIdx >= 0) {
            advancedRow3->insertWidget(regexIdx + 1, rulePresetsButton_);
        } else {
            advancedRow3->addWidget(rulePresetsButton_);
        }
    }

    if (searchMenu) {
        nextBookmarkAction_ = searchMenu->addAction(text("下一个书签"));
        nextBookmarkAction_->setObjectName(QStringLiteral("textNextBookmarkAction"));
        nextBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("F2")));
        nextBookmarkAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        nextBookmarkAction_->setToolTip(text("按行号顺序跳转到下一个已设文本书签"));
        nextBookmarkAction_->setEnabled(false);
        connect(nextBookmarkAction_, &QAction::triggered, this, [this]() {
            stepBookmark(1);
        });

        prevBookmarkAction_ = searchMenu->addAction(text("上一个书签"));
        prevBookmarkAction_->setObjectName(QStringLiteral("textPrevBookmarkAction"));
        prevBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Shift+F2")));
        prevBookmarkAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        prevBookmarkAction_->setToolTip(text("按行号顺序跳转到上一个已设文本书签"));
        prevBookmarkAction_->setEnabled(false);
        connect(prevBookmarkAction_, &QAction::triggered, this, [this]() {
            stepBookmark(-1);
        });
    }
}

bool TextCompareDialog::currentTextPairForPatch(QString* leftTextOut,
                                                QString* rightTextOut,
                                                QString* error) const
{
    if (!leftTextOut || !rightTextOut) return false;
    if (inlineEditing_ && alignController_) {
        *leftTextOut = alignController_->realText(false);
        *rightTextOut = alignController_->realText(true);
        return true;
    }
    const QString leftPath = inputPath(false);
    const QString rightPath = inputPath(true);
    if (!leftPath.isEmpty() || !rightPath.isEmpty()) {
        textedit::TextDocumentSnapshot lSnap;
        textedit::TextDocumentSnapshot rSnap;
        QString ioErr;
        if (!leftPath.isEmpty()) {
            if (!textedit::loadTextDocument(leftPath, 32ull * 1024ull * 1024ull, &lSnap, &ioErr)) {
                if (error) *error = text("无法读取左侧文件：") + ioErr;
                return false;
            }
        }
        if (!rightPath.isEmpty()) {
            if (!textedit::loadTextDocument(rightPath, 32ull * 1024ull * 1024ull, &rSnap, &ioErr)) {
                if (error) *error = text("无法读取右侧文件：") + ioErr;
                return false;
            }
        }
        *leftTextOut = lSnap.text;
        *rightTextOut = rSnap.text;
        return true;
    }
    *leftTextOut = leftPreview_->toPlainText();
    *rightTextOut = rightPreview_->toPlainText();
    return true;
}

bool TextCompareDialog::exportUnifiedPatchTo(const QString& patchPath,
                                             int contextLines,
                                             QString* error) const
{
    QString leftText;
    QString rightText;
    if (!currentTextPairForPatch(&leftText, &rightText, error)) {
        return false;
    }
    textpatch::PatchOptions opts;
    opts.contextLines = contextLines;
    const QString lp = inputPath(false);
    const QString rp = inputPath(true);
    opts.leftLabel = lp.isEmpty()
        ? QStringLiteral("a/left.txt")
        : (QStringLiteral("a/") + QFileInfo(lp).fileName());
    opts.rightLabel = rp.isEmpty()
        ? QStringLiteral("b/right.txt")
        : (QStringLiteral("b/") + QFileInfo(rp).fileName());
    const QString patch = textpatch::buildUnifiedPatchFromText(leftText, rightText, opts);
    if (patch.isEmpty()) {
        if (error) *error = text("左右文本完全一致，没有可导出的差异补丁。");
        return false;
    }
    return textpatch::saveUnifiedPatch(patchPath, patch, error);
}

bool TextCompareDialog::applyUnifiedPatchFromText(const QString& patchText,
                                                  bool targetRightSide,
                                                  bool reverse,
                                                  QString* error)
{
    if (isComparisonRunning()) {
        if (error) *error = text("当前正在比较中，请等待比较完成后再应用补丁。");
        return false;
    }
    const textpatch::ParsedPatch parsed = textpatch::parseUnifiedPatch(patchText);
    if (!parsed.ok || parsed.files.isEmpty()) {
        if (error) *error = parsed.error;
        return false;
    }
    const QString targetPath = inputPath(targetRightSide);
    if (targetPath.isEmpty()) {
        if (error) *error = text("目标侧尚未指定文件路径。");
        return false;
    }
    const textpatch::PatchApplyResult res = textpatch::applyPatchToFile(
        targetPath, parsed.files.first(), reverse, false);
    if (!res.ok) {
        if (error) *error = res.error;
        return false;
    }
    statusLabel_->setText(
        text("已应用补丁到%1（%2 个区段）。")
            .arg(targetRightSide ? text("右侧文件") : text("左侧文件"))
            .arg(res.appliedHunks));
    if (canRecompare()) {
        recompare();
    }
    return true;
}

void TextCompareDialog::openExportPatchDialog()
{
    if (isComparisonRunning()) {
        statusLabel_->setText(text("请等待当前比较完成后再导出补丁。"));
        return;
    }
    QString leftText;
    QString rightText;
    QString err;
    if (!currentTextPairForPatch(&leftText, &rightText, &err)) {
        QMessageBox::warning(this, text("导出补丁失败"), err);
        return;
    }
    TextPatchDialog dlg(TextPatchDialog::Mode::ExportPatch,
                        inputPath(false), inputPath(true),
                        leftText, rightText, this);
    dlg.exec();
}

void TextCompareDialog::openApplyPatchDialog()
{
    if (isComparisonRunning()) {
        statusLabel_->setText(text("请等待当前比较完成后再应用补丁。"));
        return;
    }
    if (hasUnsavedChanges()) {
        QMessageBox::information(this, text("应用差异补丁"),
                                 text("当前存在未保存的编辑内容，请先保存后再应用补丁。"));
        return;
    }
    TextPatchDialog dlg(TextPatchDialog::Mode::ApplyPatch,
                        inputPath(false), inputPath(true),
                        QString(), QString(), this);
    if (dlg.exec() == QDialog::Accepted && dlg.patchApplied()) {
        statusLabel_->setText(text("补丁已安全写入：%1").arg(dlg.appliedTargetPath()));
        if (canRecompare()) {
            recompare();
        }
    }
}

void TextCompareDialog::openRulePresetsDialog()
{
    if (isComparisonRunning()) {
        return;
    }
    TextRulePresetsDialog::GrammarImportanceConfig cfg;
    cfg.ignoreComments = ignoreCommentsCheck_->isChecked();
    cfg.ignoreStrings = ignoreStrings_;
    cfg.ignoreNumbers = ignoreNumbers_;
    cfg.ignoreIdentifiers = ignoreIdentifiers_;
    cfg.ignorePreprocessor = ignorePreprocessor_;
    const QString leftP = pathText(leftEdit_).trimmed();
    const QString rightP = pathText(rightEdit_).trimmed();
    textlexer::Language lang = textlexer::detectLanguage(leftP);
    if (lang == textlexer::Language::Plain) lang = textlexer::detectLanguage(rightP);
    TextRulePresetsDialog dlg(ignoreRegexEdit_->text(), this, cfg, lang);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const QString updated = dlg.resultPatternString();
    const auto nextCfg = dlg.grammarConfig();
    const bool changed = (updated != ignoreRegexEdit_->text())
        || (nextCfg.ignoreComments != ignoreCommentsCheck_->isChecked())
        || (nextCfg.ignoreStrings != ignoreStrings_)
        || (nextCfg.ignoreNumbers != ignoreNumbers_)
        || (nextCfg.ignoreIdentifiers != ignoreIdentifiers_)
        || (nextCfg.ignorePreprocessor != ignorePreprocessor_);
    if (changed) {
        ignoreRegexEdit_->setText(updated);
        ignoreCommentsCheck_->blockSignals(true);
        ignoreCommentsCheck_->setChecked(nextCfg.ignoreComments);
        ignoreCommentsCheck_->blockSignals(false);
        ignoreStrings_ = nextCfg.ignoreStrings;
        ignoreNumbers_ = nextCfg.ignoreNumbers;
        ignoreIdentifiers_ = nextCfg.ignoreIdentifiers;
        ignorePreprocessor_ = nextCfg.ignorePreprocessor;
        emit sessionStateChanged();
        if (inlineEditing_) {
            recompareInlineText();
        } else if (canRecompare()) {
            recompare();
        }
    }
}

void TextCompareDialog::stepBookmark(int delta)
{
    if (isComparisonRunning() || textBookmarks_.isEmpty()) {
        statusLabel_->setText(text("当前没有已设置的文本书签。"));
        return;
    }
    struct Entry {
        quint64 line;
        int number;
    };
    QVector<Entry> ordered;
    ordered.reserve(textBookmarks_.size());
    for (auto it = textBookmarks_.cbegin(); it != textBookmarks_.cend(); ++it) {
        ordered.append({it.value(), it.key()});
    }
    std::sort(ordered.begin(), ordered.end(), [](const Entry& a, const Entry& b) {
        if (a.line != b.line) return a.line < b.line;
        return a.number < b.number;
    });

    const quint64 curLine = currentBookmarkLine();
    int targetIdx = -1;
    if (delta >= 0) {
        for (int i = 0; i < ordered.size(); ++i) {
            if (ordered.at(i).line > curLine) {
                targetIdx = i;
                break;
            }
        }
        if (targetIdx < 0) targetIdx = 0;
    } else {
        for (int i = ordered.size() - 1; i >= 0; --i) {
            if (ordered.at(i).line < curLine) {
                targetIdx = i;
                break;
            }
        }
        if (targetIdx < 0) targetIdx = ordered.size() - 1;
    }
    goToBookmark(ordered.at(targetIdx).number);
}

QVector<TextManualAlignment> TextCompareDialog::manualAlignments() const
{
    return manualAlignments_;
}

void TextCompareDialog::setManualAlignments(const QVector<TextManualAlignment>& alignments)
{
    manualAlignments_ = alignments;
    manualAlignmentUndo_.clear();
    manualAlignmentRedo_.clear();
    manualAlignmentPending_ = false;
    preserveManualAlignmentsOnNextCompare_ = !manualAlignments_.isEmpty();
    if (previewDocumentsLoaded_) {
        buildAlignPreview();
        applyDifferenceHighlights(currentDifference_, false);
    }
    syncAlign();
    emit sessionStateChanged();
}

void TextCompareDialog::saveManualAlignmentsToJson(QJsonObject* state) const
{
    if (!state || manualAlignments_.isEmpty()) return;
    QJsonArray arr;
    for (const TextManualAlignment& a : manualAlignments_) {
        QJsonObject obj;
        const QString kindStr = a.kind == TextManualAlignment::IsolateLeftLines
            ? QStringLiteral("isolate-left")
            : (a.kind == TextManualAlignment::IsolateRightLines
                   ? QStringLiteral("isolate-right")
                   : QStringLiteral("align"));
        obj.insert(QStringLiteral("kind"), kindStr);
        obj.insert(QStringLiteral("firstLineA"), QString::number(a.firstLineA));
        obj.insert(QStringLiteral("lastLineA"), QString::number(a.lastLineA));
        obj.insert(QStringLiteral("firstLineB"), QString::number(a.firstLineB));
        obj.insert(QStringLiteral("lastLineB"), QString::number(a.lastLineB));
        arr.append(obj);
    }
    state->insert(QStringLiteral("textManualAlignments"), arr);
}

void TextCompareDialog::restoreManualAlignmentsFromJson(const QJsonObject& state)
{
    const QJsonArray arr = state.value(QStringLiteral("textManualAlignments")).toArray();
    QVector<TextManualAlignment> restored;
    restored.reserve(arr.size());
    for (const QJsonValue& item : arr) {
        if (!item.isObject()) continue;
        const QJsonObject obj = item.toObject();
        const QString kindStr = obj.value(QStringLiteral("kind")).toString();
        TextManualAlignment a;
        if (kindStr == QLatin1String("align")) {
            a.kind = TextManualAlignment::AlignLines;
        } else if (kindStr == QLatin1String("isolate-left")) {
            a.kind = TextManualAlignment::IsolateLeftLines;
        } else if (kindStr == QLatin1String("isolate-right")) {
            a.kind = TextManualAlignment::IsolateRightLines;
        } else {
            continue;
        }
        bool ok1 = false, ok2 = false, ok3 = false, ok4 = false;
        a.firstLineA = obj.value(QStringLiteral("firstLineA")).toString().toULongLong(&ok1);
        a.lastLineA = obj.value(QStringLiteral("lastLineA")).toString().toULongLong(&ok2);
        a.firstLineB = obj.value(QStringLiteral("firstLineB")).toString().toULongLong(&ok3);
        a.lastLineB = obj.value(QStringLiteral("lastLineB")).toString().toULongLong(&ok4);
        if (ok1 && ok2 && ok3 && ok4) {
            restored.append(a);
        }
    }
    if (!restored.isEmpty()) {
        setManualAlignments(restored);
    }
}

void TextCompareDialog::maybeClearAlignForCompare()
{
    if (!preserveManualAlignmentsOnNextCompare_) {
        clearAlign();
    }
    preserveManualAlignmentsOnNextCompare_ = false;
}

void TextCompareDialog::setupEncodingControls(QMenu* fileMenu,
                                              workflowux::ShellStatus* statusBar)
{
    encodingButton_ = new QToolButton(this);
    encodingButton_->setObjectName(QStringLiteral("textEncodingButton"));
    encodingButton_->setText(text("切换编码"));
    encodingButton_->setAutoRaise(true);
    encodingButton_->setPopupMode(QToolButton::InstantPopup);
    encodingButton_->setProperty("compactAction", true);
    encodingButton_->setToolTip(text("手动指定左侧或右侧文件的解码编码（如 GB18030 / Windows-1252 / UTF-8）"));
    encodingButton_->setAccessibleName(text("切换文本编码"));

    auto* menu = new QMenu(encodingButton_);
    menu->setObjectName(QStringLiteral("textEncodingMenu"));
    struct EncChoice { const char* label; const char* key; const char* tag; };
    static const EncChoice kChoices[] = {
        {"自动检测", "", "Auto"},
        {"UTF-8", "utf-8", "Utf8"},
        {"UTF-8 (BOM)", "utf-8-bom", "Utf8Bom"},
        {"GB18030 / GBK", "gb18030", "Gb18030"},
        {"Windows-1252 (Latin-1)", "windows-1252", "Win1252"},
        {"UTF-16 LE", "utf-16le", "Utf16Le"},
        {"UTF-16 BE", "utf-16be", "Utf16Be"},
    };
    const auto addSideMenu = [&](const char* title, int mask, const char* prefix) {
        QMenu* sub = menu->addMenu(text(title));
        auto* grp = new QActionGroup(sub);
        grp->setExclusive(true);
        for (const EncChoice& c : kChoices) {
            QAction* act = sub->addAction(text(c.label));
            act->setObjectName(QStringLiteral("textEncoding%1%2")
                                   .arg(QString::fromLatin1(prefix), QString::fromLatin1(c.tag)));
            act->setCheckable(true);
            act->setData(QString::fromLatin1(c.key));
            grp->addAction(act);
            connect(act, &QAction::triggered, this, [this, mask, key = QString::fromLatin1(c.key)]() {
                setEncodingOverride(mask, key);
            });
        }
        connect(sub, &QMenu::aboutToShow, this, [this, sub, mask]() {
            const QString cur = (mask == 2) ? rightEncodingOverride_ : leftEncodingOverride_;
            for (QAction* act : sub->actions()) {
                act->setChecked(act->data().toString() == cur);
            }
        });
    };
    addSideMenu("左侧编码", 1, "Left");
    addSideMenu("右侧编码", 2, "Right");
    menu->addSeparator();
    for (const EncChoice& c : {kChoices[0], kChoices[1], kChoices[3], kChoices[4]}) {
        QAction* act = menu->addAction(text("双侧：%1").arg(text(c.label)));
        act->setObjectName(QStringLiteral("textEncodingBoth%1").arg(QString::fromLatin1(c.tag)));
        connect(act, &QAction::triggered, this, [this, key = QString::fromLatin1(c.key)]() {
            setEncodingOverride(3, key);
        });
    }
    encodingButton_->setMenu(menu);
    if (statusBar) statusBar->addIndicator(encodingButton_);
    if (fileMenu) {
        QAction* encMenuAct = fileMenu->addMenu(menu);
        encMenuAct->setText(text("重新解码（切换编码）"));
    }
}

void TextCompareDialog::updateRulerFormatLabels()
{
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftRulerFormatLabel_) {
        leftRulerFormatLabel_->setText(rulerFormatText(leftPath, leftEncodingOverride_));
        leftRulerFormatLabel_->setToolTip(leftRulerFormatLabel_->text());
    }
    if (rightRulerFormatLabel_) {
        rightRulerFormatLabel_->setText(rulerFormatText(rightPath, rightEncodingOverride_));
        rightRulerFormatLabel_->setToolTip(rightRulerFormatLabel_->text());
    }
}

void TextCompareDialog::refreshEncodingLabels()
{
    const QString leftPath = pathText(leftEdit_).trimmed();
    const QString rightPath = pathText(rightEdit_).trimmed();
    if (leftMetadataLabel_) {
        leftMetadataLabel_->setText(fileMetadataText(leftPath, leftEncodingOverride_));
    }
    if (rightMetadataLabel_) {
        rightMetadataLabel_->setText(fileMetadataText(rightPath, rightEncodingOverride_));
    }
    if (encodingLabel_) {
        encodingLabel_->setText(encodingCapsuleText(
            leftPath, rightPath, leftEncodingOverride_, rightEncodingOverride_));
    }
    updateRulerFormatLabels();
}

void TextCompareDialog::setEncodingOverride(int sideMask, const QString& encodingKey)
{
    if (isComparisonRunning()) return;
    if (hasInlineChanges() && !confirmDiscardInlineEdits(text("切换文本编码"))) {
        return;
    }
    if (sideMask & 1) leftEncodingOverride_ = encodingKey;
    if (sideMask & 2) rightEncodingOverride_ = encodingKey;
    refreshEncodingLabels();
    emit sessionStateChanged();
    if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) {
        if (inlineEditing_) leaveInline();
        startCompare();
    } else if (!inputPath(false).isEmpty()) {
        previewSingleSide(false, inputPath(false));
    } else if (!inputPath(true).isEmpty()) {
        previewSingleSide(true, inputPath(true));
    }
}

void TextCompareDialog::syncV63RunningState(bool running)
{
    const bool idle = !running;
    if (exportPatchAction_) exportPatchAction_->setEnabled(idle);
    if (applyPatchAction_) applyPatchAction_->setEnabled(idle);
    if (rulePresetsAction_) rulePresetsAction_->setEnabled(idle);
    if (rulePresetsButton_) rulePresetsButton_->setEnabled(idle);
    if (encodingButton_) encodingButton_->setEnabled(idle);
}
