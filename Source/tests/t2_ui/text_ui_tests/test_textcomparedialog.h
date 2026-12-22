#ifndef BFC_TEST_TEXTCOMPAREDIALOG_H
#define BFC_TEST_TEXTCOMPAREDIALOG_H

#include "textcomparedialog.h"
#include "structuredtreepanel.h"
#include "textcodec.h"
#include "textpatchdialog.h"
#include "textrulepresets.h"
#include "textrulepresetsdialog.h"
#include "apptheme.h"
#include "bfc_ui_test_support.h"
#include "textfindbar.h"
#include "textsyntax.h"
#include "apptheme.h"
#include "diffoverviewwidget.h"
#include "workflowux.h"

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QProgressBar>
#include <QTreeView>
#include <QSplitter>
#include <QScrollBar>
#include <QScreen>
#include <QStringList>
#include <QSpinBox>
#include <QStyle>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTextEdit>
#include <QTextBlock>
#include <QTextFormat>
#include <QTextLayout>
#include <QTextOption>
#include <QToolButton>

#include <iostream>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace textui_test {

bool require(bool condition, const char* message);
bool writeFile(const QString& path, const QByteArray& data);
QByteArray readFile(const QString& path);
bool isInside(const QWidget& container, const QWidget* child);
int visibleBlockCount(const QPlainTextEdit* editor);
int foldedPlaceholderCount(const QPlainTextEdit* editor);
int exactBlock(const QPlainTextEdit* editor, const QString& text);
QPoint firstFoldPoint(const QPlainTextEdit* editor);
int copyArrowCount(const QWidget& root, const QString& objectNamePrefix);
bool hasFormattedText(const QPlainTextEdit* editor,
                      const QString& needle,
                      const QColor& foreground,
                      int fontWeight = -1);
#ifdef Q_OS_WIN
QRect visibleWindowFrame(QWidget& widget);
bool readDwmColor(QWidget& widget, DWORD attribute, COLORREF* color);
QPixmap grabWindowFrame(QWidget& widget);
#endif
bool saveParityCapture(QApplication& app,
                       QWidget& widget,
                       const QString& stem,
                       bool captureWindowFrame,
                       QToolButton* overflow = nullptr);

struct TextNavContext {
    QApplication& app;
    TextCompareDialog& dialog;
    const QString& leftPath;
    const QString& rightPath;
    const QByteArray& leftTextFixture;
    const QByteArray& rightTextFixture;
    const bool windowFrameCaptureMode;
    QToolButton* advanced;
    QToolButton* start;
    QPushButton* exportButton;
    QPushButton* editButton;
    QLabel* status;
    QLabel* comparisonState;
    QLabel* editMode;
    QLabel* loadTime;
    QMenuBar* menuBar;
    QLabel* position;
    QLabel* detail;
    QToolButton* previousDifference;
    QToolButton* nextDifference;
    QPushButton* differenceList;
    QToolButton* overflow;
    QTableView* table;
    QPlainTextEdit* leftPreview;
    QPlainTextEdit* rightPreview;
    DiffOverviewWidget* overview;
    QWidget* gutter;
    QWidget* leftLineNumbers;
    QWidget* rightLineNumbers;
    QWidget* leftPane;
    QWidget* rightPane;
    QWidget* mainContent;
    QWidget* topArea;
    QWidget* detailArea;
    QWidget* statusBar;
    QToolButton* filterAll;
    QToolButton* filterDifferences;
    QToolButton* filterSame;
    QToolButton* filterContext;
    QToolButton* filterMinor;
    QToolButton* toolbarHome;
    QToolButton* toolbarSessions;
    QToolButton* toolbarSwap;
    QToolButton* toolbarCopy;
    QToolButton* copySectionLeftToRight;
    QToolButton* copySectionRightToLeft;
    QLabel* encodingCapsule;
    QAction* copyRightAction;
    QAction* copyLeftAction;
    QAction* previousDifferenceAction;
    QAction* nextDifferenceAction;
    QAction* hexDetailsAction;
    QAction* alignmentDetailsAction;
    QAction* toggleBookmark3Action;
    QAction* goToBookmark3Action;
    QAction* toggleBookmark4Action;
    QAction* clearBookmarksAction;
    QAction* alignWithAction;
    QAction* isolateLinesAction;
    QAction* undoManualAlignmentAction;
    QAction* redoManualAlignmentAction;
    QAction* clearManualAlignmentsAction;
    QAction* fileInfoAction;
    QAction* thumbnailAction;
    QAction* lineNumbersAction;
    QAction* visibleWhitespaceAction;
    QAction* syntaxHighlightingAction;
    QAction* wordWrapAction;
    QAction* rulerAction;
    QAction* toolbarAction;
    QAction* textDetailsAction;
    QLabel* leftLineDetail;
    QLabel* rightLineDetail;
    QWidget* leftRuler;
    QWidget* rightRuler;
    QLabel* leftRulerPosition;
    QLabel* rightRulerPosition;
    QLabel* leftRulerFormat;
    QLabel* rightRulerFormat;
    QObject* leftSyntaxHighlighter;
    QObject* rightSyntaxHighlighter;
    QVector<int>& beforeRows;
    QVector<int>& afterRows;
};

void runTextNavAndAlignmentTests(TextNavContext& ctx, int& failures);
void runTextEditingAndPatchTests(QApplication& app,
                                 QTemporaryDir& directory,
                                 const QString& leftPath,
                                 const QString& rightPath,
                                 bool windowFrameCaptureMode,
                                 int& failures);
void runTextAdvancedAndSemanticTests(QApplication& app, QTemporaryDir& directory, int& failures);

} // namespace textui_test

#endif // BFC_TEST_TEXTCOMPAREDIALOG_H
