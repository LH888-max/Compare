#ifndef BFC_TEXTIMPORTANCERULESPANEL_H
#define BFC_TEXTIMPORTANCERULESPANEL_H

#include <QWidget>

class QCheckBox;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

// Shared BC5-style visual importance & replacement rules editor.
// Used by TextComparePage (grammar + unimportant text + replacements),
// FolderComparePage (unimportant text rules), and TextMergePage (unimportant text + replacements).
// Stays bidirectionally synced with hidden backing QLineEdit controls so SessionRulesDialog
// snapshot/cancel and session persistence remain a single source of truth.
class TextImportanceRulesPanel : public QWidget {
    Q_OBJECT

public:
    struct BackingControls {
        QCheckBox* ignoreComments = nullptr;
        QCheckBox* ignoreStrings = nullptr;
        QCheckBox* ignoreNumbers = nullptr;
        QCheckBox* ignoreIdentifiers = nullptr;
        QCheckBox* ignorePreprocessor = nullptr;
        QCheckBox* orphansImportant = nullptr;
        QLineEdit* ignoreRegexBacking = nullptr;
        QLineEdit* replacementBacking = nullptr;
        QPushButton* presetsButton = nullptr;
    };

    explicit TextImportanceRulesPanel(const BackingControls& backing, QWidget* parent = nullptr);

    void setControlsEnabled(bool enabled);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void loadIgnoreFromBacking();
    void flushIgnoreToBacking();
    void loadReplacementsFromBacking();
    void flushReplacementsToBacking();
    void addIgnoreRow(const QString& pattern = QString(), bool checked = true, bool beginEdit = false);
    void removeSelectedIgnoreRows();
    void addReplacementRow(const QString& findText = QString(),
                           const QString& replaceText = QString(),
                           bool checked = true,
                           bool beginEdit = false);
    void removeSelectedReplacementRows();

    BackingControls backing_;
    QTableView* ignoreTable_ = nullptr;
    QStandardItemModel* ignoreModel_ = nullptr;
    QPushButton* addIgnoreBtn_ = nullptr;
    QPushButton* removeIgnoreBtn_ = nullptr;

    QTableView* replaceTable_ = nullptr;
    QStandardItemModel* replaceModel_ = nullptr;
    QPushButton* addReplaceBtn_ = nullptr;
    QPushButton* removeReplaceBtn_ = nullptr;

    bool syncingIgnore_ = false;
    bool syncingReplace_ = false;
};

#endif // BFC_TEXTIMPORTANCERULESPANEL_H
