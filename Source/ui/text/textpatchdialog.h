#ifndef TEXTPATCHDIALOG_H
#define TEXTPATCHDIALOG_H

#include "textpatch.h"

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

class TextPatchDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        ExportPatch,
        ApplyPatch
    };

    TextPatchDialog(Mode mode,
                    const QString& leftPath,
                    const QString& rightPath,
                    const QString& leftText,
                    const QString& rightText,
                    QWidget* parent = nullptr);

    QString generatedPatch() const;
    bool patchApplied() const { return patchApplied_; }
    QString appliedTargetPath() const { return appliedTargetPath_; }

private slots:
    void rebuildExportPreview();
    void copyPatchToClipboard();
    void saveExportPatch();
    void browsePatchFile();
    void browseTargetFile();
    void parseAndPreviewPatch();
    void applyPatchNow();

private:
    void setupExportUi();
    void setupApplyUi();
    void refreshTargetPathForSelection();
    void updateHunkTable(const textpatch::PatchApplyResult& result);

    Mode mode_;
    QString leftPath_;
    QString rightPath_;
    QString leftText_;
    QString rightText_;
    bool patchApplied_ = false;
    QString appliedTargetPath_;

    // Export mode widgets
    QSpinBox* contextSpin_ = nullptr;
    QLabel* exportSummaryLabel_ = nullptr;
    QPlainTextEdit* exportPreviewEdit_ = nullptr;

    // Apply mode widgets
    QLineEdit* patchFileEdit_ = nullptr;
    QPlainTextEdit* patchInputEdit_ = nullptr;
    QComboBox* patchEntryCombo_ = nullptr;
    QComboBox* targetSideCombo_ = nullptr;
    QLineEdit* targetPathEdit_ = nullptr;
    QPushButton* targetBrowseButton_ = nullptr;
    QCheckBox* reverseCheck_ = nullptr;
    QLabel* applySummaryLabel_ = nullptr;
    QTableWidget* hunkTable_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    textpatch::ParsedPatch parsedPatch_;
};

#endif // TEXTPATCHDIALOG_H
