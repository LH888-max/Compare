#ifndef TEXTMERGEDIALOG_H
#define TEXTMERGEDIALOG_H

#include "textmerger.h"

#include <QDialog>

class QCheckBox;
class QAction;
class QCloseEvent;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QSplitter;
class QSpinBox;
class QTableWidget;
class QToolButton;
class QWidget;
class TextMergeThread;

class TextMergeDialog : public QDialog {
    Q_OBJECT

public:
    TextMergeDialog(const QString& basePath,
                    const QString& leftPath,
                    const QString& rightPath,
                    QWidget* parent = 0);
    ~TextMergeDialog();

    bool hasUnsavedChanges() const;

signals:
    void dirtyChanged(bool dirty);

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void browseBase();
    void browseLeft();
    void browseRight();
    void startMerge();
    void cancelMerge();
    void updateProgress(quint64 totalInputBytes,
                        quint64 inputBytesRead,
                        quint64 conflictsFound);
    void mergeCompleted(bool clean,
                        const QByteArray& mergedText,
                        const QVector<textmerge::TextMergeConflict>& conflicts);
    void mergeCanceled();
    void mergeFailed(const QString& error);
    bool saveResult();
    void jumpToConflict(int row, int column);
    void previousConflict();
    void nextConflict();
    void useBaseConflict();
    void useLeftConflict();
    void useRightConflict();
    void useBothConflict();

private:
    enum ConflictChoice { UseBase, UseLeft, UseRight, UseBoth };

    void setRunning(bool running);
    void loadSourcePreview(const QString& path, QPlainTextEdit* preview);
    void updatePathLayout();
    void rebuildConflictTable();
    void updateConflictControls();
    void selectConflict(int index);
    void applyConflictChoice(ConflictChoice choice);
    void invalidateConflictNavigation();
    void notifyDirty();

    QLineEdit* baseEdit_;
    QLineEdit* leftEdit_;
    QLineEdit* rightEdit_;
    QPushButton* baseButton_;
    QPushButton* leftButton_;
    QPushButton* rightButton_;
    QWidget* basePathField_;
    QWidget* leftPathField_;
    QWidget* rightPathField_;
    QGridLayout* pathLayout_;
    QCheckBox* ignoreWhitespaceCheck_;
    QCheckBox* ignoreCaseCheck_;
    QSpinBox* lookaheadSpin_;
    QToolButton* rulesButton_;
    QWidget* rulesWidget_;
    QPushButton* mergeButton_;
    QPushButton* cancelButton_;
    QPushButton* saveButton_;
    QAction* mergeAction_;
    QAction* cancelAction_;
    QAction* baseBrowseAction_;
    QAction* leftBrowseAction_;
    QAction* rightBrowseAction_;
    QAction* saveAction_;
    QProgressBar* progressBar_;
    QLabel* statusLabel_;
    QWidget* conflictActionsWidget_;
    QPushButton* previousConflictButton_;
    QPushButton* nextConflictButton_;
    QLabel* conflictPositionLabel_;
    QPushButton* useBaseButton_;
    QPushButton* useLeftButton_;
    QPushButton* useRightButton_;
    QPushButton* useBothButton_;
    QTableWidget* conflictTable_;
    QPlainTextEdit* basePreview_;
    QPlainTextEdit* leftPreview_;
    QPlainTextEdit* rightPreview_;
    QPlainTextEdit* outputEdit_;
    QSplitter* contentSplitter_;
    TextMergeThread* thread_;
    QByteArray originalMergedText_;
    QVector<textmerge::TextMergeConflict> conflicts_;
    int currentConflict_;
    bool conflictNavigationValid_;
    bool choicesModified_ = false;
    bool lastDirty_ = false;
    bool updatingOutput_;
};

#endif // TEXTMERGEDIALOG_H
