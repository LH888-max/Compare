#ifndef BFC_FOLDERTOUCHDIALOG_H
#define BFC_FOLDERTOUCHDIALOG_H

#include <QDialog>
#include <QtGlobal>

class QComboBox;
class QDateTimeEdit;
class QRadioButton;

struct FolderTouchOptions {
    enum class SideScope {
        Both = 0,
        LeftOnly = 1,
        RightOnly = 2
    };
    enum class TimeAction {
        Keep = 0,
        SetNow = 1,
        CopyLeftToRight = 2,
        CopyRightToLeft = 3,
        SetCustom = 4
    };
    enum class ReadOnlyAction {
        Keep = 0,
        SetReadOnly = 1,
        ClearReadOnly = 2
    };

    SideScope sideScope = SideScope::Both;
    TimeAction timeAction = TimeAction::SetNow;
    qint64 customMs = 0;
    ReadOnlyAction readOnlyAction = ReadOnlyAction::Keep;
};

class FolderTouchDialog : public QDialog {
    Q_OBJECT

public:
    explicit FolderTouchDialog(int selectedCount, QWidget* parent = nullptr);

    FolderTouchOptions options() const;

private:
    QComboBox* sideCombo_ = nullptr;
    QRadioButton* rbKeepTime_ = nullptr;
    QRadioButton* rbNow_ = nullptr;
    QRadioButton* rbCopyL2R_ = nullptr;
    QRadioButton* rbCopyR2L_ = nullptr;
    QRadioButton* rbCustom_ = nullptr;
    QDateTimeEdit* dtEdit_ = nullptr;
    QComboBox* readOnlyCombo_ = nullptr;
};

#endif // BFC_FOLDERTOUCHDIALOG_H
