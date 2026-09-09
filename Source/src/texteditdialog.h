#ifndef TEXTEDITDIALOG_H
#define TEXTEDITDIALOG_H

#include "texteditfile.h"
#include "textcomparer.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTimer;

class TextEditDialog : public QDialog {
    Q_OBJECT

public:
    TextEditDialog(const QString& leftPath,
                   const QString& rightPath,
                   const QVector<textcompare::TextDifference>& differences,
                   QWidget* parent = 0);
    void setCompareOptions(const textcompare::TextCompareOptions& options);
    bool copyDifferenceSection(int firstDifference,
                               int differenceCount,
                               bool leftToRight);

signals:
    void filesSaved();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void reloadFiles();
    void saveLeft();
    void saveRight();
    void saveBoth();
    void updateModifiedLabels();
    void previousDifference();
    void nextDifference();
    void copyDifferenceLeftToRight();
    void copyDifferenceRightToLeft();
    void findPrevious();
    void findNext();
    void replaceCurrent();
    void replaceAll();
    void goToLine();
    void updateCursorPosition();
    void undoSelected();
    void redoSelected();
    void updateUndoRedo();
    void recompareEditedText();

private:
    bool loadFiles(bool confirmDiscard);
    bool saveSide(textedit::TextDocumentSnapshot* snapshot,
                  QPlainTextEdit* editor,
                  const QString& sideName);
    bool hasUnsavedChanges() const;
    void setEditorsEnabled(bool enabled);
    void applyDifferenceHighlights();
    void navigateDifference(int delta);
    void invalidateDifferences();
    void scheduleDynamicRecompare();
    bool copyCurrentDifference(bool leftToRight);
    void completeDifferenceMerge(bool leftChanged, quint64 line, int lineDelta);
    QPlainTextEdit* searchEditor() const;
    bool findText(bool backward);

    QString leftPath_;
    QString rightPath_;
    QLabel* leftLabel_;
    QLabel* rightLabel_;
    QPlainTextEdit* leftEditor_;
    QPlainTextEdit* rightEditor_;
    QCheckBox* syncScrollCheck_;
    QPushButton* reloadButton_;
    QPushButton* saveLeftButton_;
    QPushButton* saveRightButton_;
    QPushButton* saveBothButton_;
    QPushButton* previousDifferenceButton_;
    QPushButton* nextDifferenceButton_;
    QPushButton* copyLeftToRightButton_;
    QPushButton* copyRightToLeftButton_;
    QLabel* differenceLabel_;
    QComboBox* searchSideCombo_;
    QSpinBox* goToLineSpin_;
    QPushButton* goToLineButton_;
    QPushButton* undoButton_;
    QPushButton* redoButton_;
    QLabel* cursorPositionLabel_;
    QLineEdit* searchEdit_;
    QLineEdit* replaceEdit_;
    QCheckBox* caseSensitiveCheck_;
    QPushButton* findPreviousButton_;
    QPushButton* findNextButton_;
    QPushButton* replaceButton_;
    QPushButton* replaceAllButton_;
    QLabel* searchStatusLabel_;
    QLabel* statusLabel_;
    QTimer* recompareTimer_;
    textedit::TextDocumentSnapshot leftSnapshot_;
    textedit::TextDocumentSnapshot rightSnapshot_;
    textcompare::TextCompareOptions compareOptions_;
    bool loaded_;
    bool syncingScroll_;
    bool applyingDifference_;
    QVector<textcompare::TextDifference> differences_;
    int currentDifference_;
};

#endif // TEXTEDITDIALOG_H
