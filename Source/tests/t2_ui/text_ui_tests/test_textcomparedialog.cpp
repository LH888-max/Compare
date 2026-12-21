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

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool isInside(const QWidget& container, const QWidget* child)
{
    if (!child || !child->isVisibleTo(&container)) {
        return false;
    }
    const QRect childRect(child->mapTo(&container, QPoint(0, 0)), child->size());
    return container.rect().contains(childRect);
}

int visibleBlockCount(const QPlainTextEdit* editor)
{
    int visible = 0;
    for (QTextBlock block = editor->document()->firstBlock();
         block.isValid(); block = block.next()) {
        if (block.isVisible() && block.userState() < 0) ++visible;
    }
    return visible;
}

int foldedPlaceholderCount(const QPlainTextEdit* editor)
{
    int folded = 0;
    for (QTextBlock block = editor->document()->firstBlock();
         block.isValid(); block = block.next()) {
        if (block.isVisible() && block.userState() > 0) ++folded;
    }
    return folded;
}

int exactBlock(const QPlainTextEdit* editor, const QString& text)
{
    for (QTextBlock block = editor->document()->firstBlock();
         block.isValid(); block = block.next()) {
        if (block.text() == text) return block.blockNumber();
    }
    return -1;
}

QPoint firstFoldPoint(const QPlainTextEdit* editor)
{
    for (QTextBlock block = editor->document()->firstBlock();
         block.isValid(); block = block.next()) {
        if (block.isVisible() && block.userState() > 0) {
            return QPoint(8, editor->cursorRect(QTextCursor(block)).center().y());
        }
    }
    return QPoint(-1, -1);
}

int copyArrowCount(const QWidget& root, const QString& objectNamePrefix)
{
    int count = 0;
    const QList<QToolButton*> buttons = root.findChildren<QToolButton*>();
    for (QToolButton* button : buttons) {
        if (button->objectName().startsWith(objectNamePrefix)
            && button->isVisibleTo(const_cast<QWidget*>(&root))) {
            ++count;
        }
    }
    return count;
}

bool hasFormattedText(const QPlainTextEdit* editor,
                      const QString& needle,
                      const QColor& foreground,
                      int fontWeight = -1)
{
    for (QTextBlock block = editor->document()->firstBlock();
         block.isValid(); block = block.next()) {
        const int index = block.text().indexOf(needle);
        if (index < 0 || !block.layout()) continue;
        const QList<QTextLayout::FormatRange> ranges = block.layout()->formats();
        for (const QTextLayout::FormatRange& range : ranges) {
            if (index >= range.start && index < range.start + range.length
                && range.format.foreground().color() == foreground
                && (fontWeight < 0 || range.format.fontWeight() == fontWeight)) {
                return true;
            }
        }
    }
    return false;
}

#ifdef Q_OS_WIN
QRect visibleWindowFrame(QWidget& widget)
{
    typedef HRESULT (WINAPI *DwmGetWindowAttributeFunction)(
        HWND, DWORD, PVOID, DWORD);
    HMODULE library = LoadLibraryW(L"dwmapi.dll");
    if (!library) return QRect();
    DwmGetWindowAttributeFunction function =
        reinterpret_cast<DwmGetWindowAttributeFunction>(
            GetProcAddress(library, "DwmGetWindowAttribute"));
    RECT bounds = {};
    const HRESULT result = function
        ? function(reinterpret_cast<HWND>(widget.winId()), 9,
                   &bounds, sizeof(bounds))
        : E_FAIL;
    FreeLibrary(library);
    return SUCCEEDED(result)
        ? QRect(bounds.left, bounds.top,
                bounds.right - bounds.left, bounds.bottom - bounds.top)
        : QRect();
}

bool readDwmColor(QWidget& widget, DWORD attribute, COLORREF* color)
{
    if (!color) return false;
    typedef HRESULT (WINAPI *DwmGetWindowAttributeFunction)(
        HWND, DWORD, PVOID, DWORD);
    HMODULE library = LoadLibraryW(L"dwmapi.dll");
    if (!library) return false;
    DwmGetWindowAttributeFunction function =
        reinterpret_cast<DwmGetWindowAttributeFunction>(
            GetProcAddress(library, "DwmGetWindowAttribute"));
    const HRESULT result = function
        ? function(reinterpret_cast<HWND>(widget.winId()), attribute,
                   color, sizeof(*color))
        : E_FAIL;
    FreeLibrary(library);
    return SUCCEEDED(result);
}

QPixmap grabWindowFrame(QWidget& widget)
{
    const HWND window = reinterpret_cast<HWND>(widget.winId());
    RECT windowBounds = {};
    if (!GetWindowRect(window, &windowBounds)) return QPixmap();

    const int width = windowBounds.right - windowBounds.left;
    const int height = windowBounds.bottom - windowBounds.top;
    if (width <= 0 || height <= 0) return QPixmap();

    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = width;
    bitmapInfo.bmiHeader.biHeight = -height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    HDC windowDc = GetWindowDC(window);
    HDC memoryDc = windowDc ? CreateCompatibleDC(windowDc) : nullptr;
    void* pixels = nullptr;
    HBITMAP bitmap = memoryDc
        ? CreateDIBSection(windowDc, &bitmapInfo, DIB_RGB_COLORS,
                           &pixels, nullptr, 0)
        : nullptr;
    HGDIOBJ previous = bitmap ? SelectObject(memoryDc, bitmap) : nullptr;
    const bool printed = bitmap && PrintWindow(window, memoryDc, 0);
    const QImage image = printed
        ? QImage(static_cast<uchar*>(pixels), width, height,
                 QImage::Format_ARGB32).copy()
        : QImage();
    if (previous) SelectObject(memoryDc, previous);
    if (bitmap) DeleteObject(bitmap);
    if (memoryDc) DeleteDC(memoryDc);
    if (windowDc) ReleaseDC(window, windowDc);
    if (image.isNull()) return QPixmap();

    const QRect visibleFrame = visibleWindowFrame(widget);
    const QRect crop = visibleFrame.isValid()
        ? QRect(visibleFrame.x() - windowBounds.left,
                visibleFrame.y() - windowBounds.top,
                visibleFrame.width(), visibleFrame.height())
        : image.rect();
    return QPixmap::fromImage(image.copy(crop.intersected(image.rect())));
}
#endif

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    QApplication& app = testApp.app();
    if (qEnvironmentVariableIsSet("TEXT_UI_CAPTURE_LIGHT")) {
        app.setPalette(app.style()->standardPalette());
    }
    {
        TextCompareDialog contractPage{QString{}, QString{}};
        QString contractError;
        if (!require(bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError),
                     contractError.toUtf8().constData())) {
            return 1;
        }
    }
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }

    const QString leftPath = directory.filePath(QStringLiteral("left.pas"));
    const QString rightPath = directory.filePath(QStringLiteral("right.pas"));
    const QByteArray denseTextTailPrefix =
        "unit CompareTextFixture;\n"
        "interface\n"
        "type\n"
        "  TSessionState = (ssIdle, ssScanning, ssComplete);\n"
        "  TCompareSession = class\n"
        "  private\n"
        "    FLeftPath: string;\n"
        "    FRightPath: string;\n"
        "    FDifferenceCount: Integer;\n";
    const QByteArray denseTextTailSuffix =
        "    procedure SetPaths(const ALeft, ARight: string);\n"
        "    function GetHasDifferences: Boolean;\n"
        "  public\n"
        "    constructor Create(const ALeft, ARight: string);\n"
        "    procedure LoadChunk(const APath: string; AOffset: Int64);\n"
        "    procedure AlignVisibleWindow(AFirstLine, ALastLine: Integer);\n"
        "    procedure CopyCurrentSection(AToRight: Boolean);\n"
        "    property HasDifferences: Boolean read GetHasDifferences;\n"
        "  end;\n"
        "\n"
        "implementation\n"
        "procedure TCompareSession.SetPaths(const ALeft, ARight: string);\n"
        "begin\n"
        "  FLeftPath := ALeft;\n"
        "  FRightPath := ARight;\n"
        "end;\n"
        "\n"
        "function TCompareSession.GetHasDifferences: Boolean;\n"
        "begin\n"
        "  Result := FDifferenceCount > 0;\n"
        "end;\n"
        "\n"
        "end.\n";
    const QByteArray leftTextFixture =
        QByteArray("Alpha\ninserted\nlocal-only diagnostics\nlocal-only checksum\nbeta\n")
        + denseTextTailPrefix
        + QByteArray("    FVisibleSectionCount: Integer; // tracks every visible difference section in the current text session\n")
        + QByteArray("    FVisibleWindowFirstLine: Integer; // anchors the first rendered text row in the synchronized panes\n")
        + QByteArray("    FChunkCacheLimit: Int64; // keeps hundred gigabyte files on the streaming path without full document indexing\n")
        + denseTextTailSuffix;
    const QByteArray rightTextFixture =
        QByteArray("Alpha\nbeta\n") + denseTextTailPrefix
        + QByteArray("    FDisplaySectionCount: Integer; // tracks every displayed difference section in the current text session\n")
        + QByteArray("    FDisplayWindowFirstLine: Integer; // anchors the first visible text row in the synchronized panes\n")
        + QByteArray("    FChunkCacheMaximum: Int64; // keeps hundred gigabyte files on the streaming path without full document indexing\n")
        + denseTextTailSuffix;
    const QByteArray expectedRightPreview =
        QByteArray("Alpha\n\n\n\nbeta\n") + denseTextTailPrefix
        + QByteArray("    FDisplaySectionCount: Integer; // tracks every displayed difference section in the current text session\n")
        + QByteArray("    FDisplayWindowFirstLine: Integer; // anchors the first visible text row in the synchronized panes\n")
        + QByteArray("    FChunkCacheMaximum: Int64; // keeps hundred gigabyte files on the streaming path without full document indexing\n")
        + denseTextTailSuffix;
    if (!require(writeFile(leftPath, leftTextFixture)
                 && writeFile(rightPath, rightTextFixture),
                 "text UI fixtures should be written")) {
        return 1;
    }

    TextCompareDialog dialog(leftPath, rightPath);
    dialog.resize(760, 480);
    dialog.show();
    app.processEvents();
    QComboBox* leftEdit = dialog.findChild<QComboBox*>(QStringLiteral("textLeftPath"));
    QComboBox* rightEdit = dialog.findChild<QComboBox*>(QStringLiteral("textRightPath"));
    QLineEdit* leftPathLine = leftEdit ? leftEdit->lineEdit() : 0;
    QLineEdit* rightPathLine = rightEdit ? rightEdit->lineEdit() : 0;
    QLabel* leftPathSlot = dialog.findChild<QLabel*>(
        QStringLiteral("textLeftPathSideBadge"));
    QLabel* rightPathSlot = dialog.findChild<QLabel*>(
        QStringLiteral("textRightPathSideBadge"));
    QPushButton* leftBrowse = dialog.findChild<QPushButton*>(QStringLiteral("textLeftBrowse"));
    QPushButton* rightBrowse = dialog.findChild<QPushButton*>(QStringLiteral("textRightBrowse"));
    QToolButton* leftPathSave = dialog.findChild<QToolButton*>(
        QStringLiteral("textLeftPathSavePlaceholder"));
    QToolButton* rightPathSave = dialog.findChild<QToolButton*>(
        QStringLiteral("textRightPathSavePlaceholder"));
    QCheckBox* ignoreCase = dialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"));
    QCheckBox* ignoreWhitespace = dialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreWhitespace"));
    QSpinBox* maxDifferences = dialog.findChild<QSpinBox*>(
        QStringLiteral("textMaxDifferences"));
    QCheckBox* stopAtMax = dialog.findChild<QCheckBox*>(
        QStringLiteral("textStopAtMaxDifferences"));
    QToolButton* advanced = dialog.findChild<QToolButton*>(
        QStringLiteral("textAdvancedToggle"));
    QWidget* advancedOptions = dialog.findChild<QWidget*>(
        QStringLiteral("textAdvancedOptions"));
    QWidget* customTitleBar = dialog.findChild<QWidget*>(
        QStringLiteral("textCustomTitleBar"));
    QLabel* customTitle = dialog.findChild<QLabel*>(QStringLiteral("textCustomTitle"));
    QLabel* customTitleIcon = dialog.findChild<QLabel*>(
        QStringLiteral("textCustomTitleIcon"));
    QToolButton* titleMinimize = dialog.findChild<QToolButton*>(
        QStringLiteral("textTitleMinimize"));
    QToolButton* titleMaximize = dialog.findChild<QToolButton*>(
        QStringLiteral("textTitleMaximize"));
    QToolButton* titleClose = dialog.findChild<QToolButton*>(
        QStringLiteral("textTitleClose"));
    QToolButton* start = dialog.findChild<QToolButton*>(QStringLiteral("textStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("textCancelButton"));
    QPushButton* exportButton = dialog.findChild<QPushButton*>(QStringLiteral("textExportButton"));
    QPushButton* editButton = dialog.findChild<QPushButton*>(QStringLiteral("textEditButton"));
    QLabel* statusIcon = dialog.findChild<QLabel*>(QStringLiteral("textStatusIcon"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* comparisonState = dialog.findChild<QLabel*>(
        QStringLiteral("textComparisonState"));
    QLabel* editMode = dialog.findChild<QLabel*>(QStringLiteral("textEditMode"));
    QLabel* loadTime = dialog.findChild<QLabel*>(QStringLiteral("textLoadTime"));
    QMenuBar* menuBar = dialog.findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
    QProgressBar* progress = dialog.findChild<QProgressBar*>(QStringLiteral("textProgress"));
    QLabel* position = dialog.findChild<QLabel*>(QStringLiteral("textDifferencePosition"));
    QLabel* detail = dialog.findChild<QLabel*>(QStringLiteral("textDifferenceDetail"));
    QLabel* leftMetadata = dialog.findChild<QLabel*>(QStringLiteral("textLeftMetadata"));
    QLabel* rightMetadata = dialog.findChild<QLabel*>(QStringLiteral("textRightMetadata"));
    QLabel* leftPaneTitle = dialog.findChild<QLabel*>(QStringLiteral("textLeftPaneTitle"));
    QLabel* rightPaneTitle = dialog.findChild<QLabel*>(QStringLiteral("textRightPaneTitle"));
    QToolButton* previousDifference = dialog.findChild<QToolButton*>(
        QStringLiteral("textPreviousDifference"));
    QToolButton* nextDifference = dialog.findChild<QToolButton*>(
        QStringLiteral("textNextDifference"));
    QPushButton* differenceList = dialog.findChild<QPushButton*>(
        QStringLiteral("textDifferenceListToggle"));
    QToolButton* overflow = dialog.findChild<QToolButton*>(
        QStringLiteral("textCommandBarOverflow"));
    QTableView* table = dialog.findChild<QTableView*>(QStringLiteral("textResults"));
    QVector<int> beforeRows, afterRows;
    QObject resetObserver;
    if (table) {
        auto* model = table->model();
        QObject::connect(model, &QAbstractItemModel::modelAboutToBeReset, &resetObserver,
                         [&, model] { beforeRows.append(model->rowCount()); });
        QObject::connect(model, &QAbstractItemModel::modelReset, &resetObserver,
                         [&, model] { afterRows.append(model->rowCount()); });
    }
    QPlainTextEdit* leftPreview = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textLeftPreview"));
    QPlainTextEdit* rightPreview = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textRightPreview"));
    DiffOverviewWidget* overview = dialog.findChild<DiffOverviewWidget*>(
        QStringLiteral("textDifferenceOverview"));
    QWidget* gutter = dialog.findChild<QWidget*>(QStringLiteral("textCenterGutter"));
    QWidget* leftLineNumbers = dialog.findChild<QWidget*>(
        QStringLiteral("textLeftLineNumbers"));
    QWidget* rightLineNumbers = dialog.findChild<QWidget*>(
        QStringLiteral("textRightLineNumbers"));
    QWidget* leftPane = dialog.findChild<QWidget*>(QStringLiteral("textLeftPane"));
    QWidget* rightPane = dialog.findChild<QWidget*>(QStringLiteral("textRightPane"));
    QWidget* mainContent = dialog.findChild<QWidget*>(QStringLiteral("textMainContent"));
    QWidget* topArea = dialog.findChild<QWidget*>(QStringLiteral("sessionHeader"));
    if (!dynamic_cast<workflowux::CompareShellHeader*>(topArea)
        || !dynamic_cast<workflowux::CompareShell*>(topArea->parentWidget())
        || topArea->parentWidget()->parentWidget() != &dialog) {
        qWarning("Text header must belong to the session CompareShell");
        return 1;
    }
    QWidget* commandBar = dialog.findChild<QWidget*>(QStringLiteral("textCommandBar"));
    QWidget* detailArea = dialog.findChild<QWidget*>(QStringLiteral("textDetailArea"));
    QWidget* statusBar = dialog.findChild<QWidget*>(QStringLiteral("sessionStatusBar"));
    QToolButton* filterAll = dialog.findChild<QToolButton*>(QStringLiteral("textFilterAll"));
    QToolButton* filterDifferences = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterDifferences"));
    QToolButton* filterSame = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterSame"));
    QToolButton* filterContext = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterContext"));
    QToolButton* toolbarHome = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarHome"));
    QToolButton* toolbarSessions = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarSessions"));
    QToolButton* filterMinor = dialog.findChild<QToolButton*>(
        QStringLiteral("textFilterMinor"));
    QLabel* encodingCapsule = dialog.findChild<QLabel*>(
        QStringLiteral("textEncodingCapsule"));
    QToolButton* toolbarCopy = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarCopy"));
    QToolButton* copySectionLeftToRight = dialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionLeftToRight"));
    QToolButton* copySectionRightToLeft = dialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionRightToLeft"));
    QAction* copyRightAction = dialog.findChild<QAction*>(
        QStringLiteral("textCopySectionToRightAction"));
    QAction* copyLeftAction = dialog.findChild<QAction*>(
        QStringLiteral("textCopySectionToLeftAction"));
    QAction* previousDifferenceAction = dialog.findChild<QAction*>(
        QStringLiteral("textPreviousDifferenceAction"));
    QAction* nextDifferenceAction = dialog.findChild<QAction*>(
        QStringLiteral("textNextDifferenceAction"));
    QAction* hexDetailsAction = dialog.findChild<QAction*>(
        QStringLiteral("textHexDetailsAction"));
    QAction* alignmentDetailsAction = dialog.findChild<QAction*>(
        QStringLiteral("textAlignmentDetailsAction"));
    QAction* toggleBookmark3Action = dialog.findChild<QAction*>(
        QStringLiteral("textToggleBookmark3Action"));
    QAction* goToBookmark3Action = dialog.findChild<QAction*>(
        QStringLiteral("textGoToBookmark3Action"));
    QAction* toggleBookmark4Action = dialog.findChild<QAction*>(
        QStringLiteral("textToggleBookmark4Action"));
    QAction* clearBookmarksAction = dialog.findChild<QAction*>(
        QStringLiteral("textClearBookmarksAction"));
    QAction* alignWithAction = dialog.findChild<QAction*>(
        QStringLiteral("textAlignWithAction"));
    QAction* isolateLinesAction = dialog.findChild<QAction*>(
        QStringLiteral("textIsolateLinesAction"));
    QAction* undoManualAlignmentAction = dialog.findChild<QAction*>(
        QStringLiteral("textUndoManualAlignmentAction"));
    QAction* redoManualAlignmentAction = dialog.findChild<QAction*>(
        QStringLiteral("textRedoManualAlignmentAction"));
    QAction* clearManualAlignmentsAction = dialog.findChild<QAction*>(
        QStringLiteral("textClearManualAlignmentsAction"));
    QAction* fileInfoAction = dialog.findChild<QAction*>(
        QStringLiteral("textFileInfoAction"));
    QAction* thumbnailAction = dialog.findChild<QAction*>(
        QStringLiteral("textThumbnailAction"));
    QAction* lineNumbersAction = dialog.findChild<QAction*>(
        QStringLiteral("textLineNumbersAction"));
    QAction* visibleWhitespaceAction = dialog.findChild<QAction*>(
        QStringLiteral("textVisibleWhitespaceAction"));
    QAction* syntaxHighlightingAction = dialog.findChild<QAction*>(
        QStringLiteral("textSyntaxHighlightingAction"));
    QAction* wordWrapAction = dialog.findChild<QAction*>(
        QStringLiteral("textWordWrapAction"));
    QAction* rulerAction = dialog.findChild<QAction*>(
        QStringLiteral("textRulerAction"));
    QAction* toolbarAction = dialog.findChild<QAction*>(
        QStringLiteral("textToolbarAction"));
    QAction* textDetailsAction = dialog.findChild<QAction*>(
        QStringLiteral("textDetailsAction"));
    QWidget* fileInfoPanel = dialog.findChild<QWidget*>(
        QStringLiteral("textFileInfoPanel"));
    QToolButton* toolbarSwap = dialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarSwap"));
    QLabel* leftLineDetail = dialog.findChild<QLabel*>(QStringLiteral("textLeftLineDetail"));
    QLabel* rightLineDetail = dialog.findChild<QLabel*>(QStringLiteral("textRightLineDetail"));
    QWidget* leftRuler = dialog.findChild<QWidget*>(QStringLiteral("textLeftRuler"));
    QWidget* rightRuler = dialog.findChild<QWidget*>(QStringLiteral("textRightRuler"));
    QLabel* leftRulerPosition = dialog.findChild<QLabel*>(
        QStringLiteral("textLeftRulerPosition"));
    QLabel* rightRulerPosition = dialog.findChild<QLabel*>(
        QStringLiteral("textRightRulerPosition"));
    QLabel* leftRulerFormat = dialog.findChild<QLabel*>(
        QStringLiteral("textLeftRulerFormat"));
    QLabel* rightRulerFormat = dialog.findChild<QLabel*>(
        QStringLiteral("textRightRulerFormat"));
    QObject* leftSyntaxHighlighter = dialog.findChild<QObject*>(
        QStringLiteral("textLeftSyntaxHighlighter"));
    QObject* rightSyntaxHighlighter = dialog.findChild<QObject*>(
        QStringLiteral("textRightSyntaxHighlighter"));
    if (!require(leftEdit && rightEdit && leftPathLine && rightPathLine
                 && leftPathSlot && rightPathSlot
                 && leftBrowse && rightBrowse && leftPathSave && rightPathSave
                 && ignoreCase && ignoreWhitespace && maxDifferences && stopAtMax
                 && advanced && advancedOptions
                 && customTitleBar && customTitle && customTitleIcon
                 && titleMinimize && titleMaximize && titleClose
                 && start && cancel && exportButton && editButton
                  && statusIcon && status && comparisonState && editMode && loadTime
                  && menuBar && progress && position && detail && leftMetadata && rightMetadata
                 && leftPaneTitle && rightPaneTitle
                 && previousDifference && nextDifference && differenceList
                 && overflow
                 && table && leftPreview && rightPreview
                 && overview && gutter && leftLineNumbers && rightLineNumbers
                 && lineNumbersAction && visibleWhitespaceAction
                 && syntaxHighlightingAction && wordWrapAction
                 && rulerAction
                 && leftPane && rightPane && mainContent && topArea && commandBar
                 && detailArea && statusBar
                  && filterAll && filterDifferences && filterSame && filterContext
                  && toolbarHome && toolbarSessions && filterMinor
                  && encodingCapsule && toolbarCopy && toolbarSwap
                  && copySectionLeftToRight && copySectionRightToLeft
                  && copyRightAction && copyLeftAction
                  && previousDifferenceAction && nextDifferenceAction
                  && hexDetailsAction && alignmentDetailsAction
                  && toggleBookmark3Action && goToBookmark3Action
                  && toggleBookmark4Action && clearBookmarksAction
                  && alignWithAction && isolateLinesAction
                  && undoManualAlignmentAction && redoManualAlignmentAction
                  && clearManualAlignmentsAction
                  && fileInfoAction && thumbnailAction && toolbarAction
                  && textDetailsAction && fileInfoPanel
                  && leftLineDetail && rightLineDetail
                  && leftRuler && rightRuler
                  && leftRulerPosition && rightRulerPosition
                  && leftRulerFormat && rightRulerFormat
                  && leftSyntaxHighlighter && rightSyntaxHighlighter,
                  "text dialog controls should be discoverable")) {
        return 1;
    }

    TextCompareDialog contractDialog(leftPath, rightPath);
    QCheckBox* contractIgnoreWhitespace = contractDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreWhitespace"));
    QCheckBox* contractIgnoreCase = contractDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreCase"));
    QSpinBox* contractMaxDifferences = contractDialog.findChild<QSpinBox*>(
        QStringLiteral("textMaxDifferences"));
    QCheckBox* contractStopAtMax = contractDialog.findChild<QCheckBox*>(
        QStringLiteral("textStopAtMaxDifferences"));
    if (!require(contractIgnoreWhitespace && contractIgnoreCase
                     && contractMaxDifferences && contractStopAtMax,
                 "text typed session controls should be available on a fresh page")) {
        return 1;
    }
    contractIgnoreWhitespace->setChecked(true);
    contractIgnoreCase->setChecked(true);
    contractMaxDifferences->setValue(1234);
    contractStopAtMax->setChecked(true);
    contractDialog.setTextBookmarks({qMakePair(3, quint64(2))});
    const texttask::TextSessionState snapshot = contractDialog.sessionState();
    if (!require(snapshot.leftPath == leftPath
                     && snapshot.rightPath == rightPath
                     && snapshot.options.ignoreWhitespace
                     && snapshot.options.ignoreCase
                     && snapshot.options.maxDifferences == 1234
                     && snapshot.options.stopAfterMaxDifferences
                     && snapshot.bookmarks == QVector<QPair<int, quint64> >{
                            qMakePair(3, quint64(2))}
                     && !snapshot.dirty
                     && snapshot.generation == 0
                     && snapshot.leftInputOrigin == texttask::TextInputOrigin::DirectPage
                     && snapshot.rightInputOrigin == texttask::TextInputOrigin::DirectPage
                     && snapshot.sessionOrigin == texttask::TextSessionOrigin::Live,
                 "text typed session snapshot should retain paths, options and bookmarks")) {
        return 1;
    }
    contractIgnoreWhitespace->setChecked(false);
    contractIgnoreCase->setChecked(false);
    contractMaxDifferences->setValue(1);
    contractStopAtMax->setChecked(false);
    contractDialog.setTextBookmarks({});
    QString restoreError;
    if (!require(contractDialog.restoreSessionState(snapshot, &restoreError),
                 "text typed session snapshot should restore through the page contract")) {
        return 1;
    }
    if (!require(contractIgnoreWhitespace->isChecked()
                     && contractIgnoreCase->isChecked()
                     && contractMaxDifferences->value() == 1234
                     && contractStopAtMax->isChecked()
                     && contractDialog.textBookmarks() == snapshot.bookmarks,
                 "text typed session restore should update the real page controls")) {
        return 1;
    }
    texttask::TextSessionState invalidSnapshot = snapshot;
    invalidSnapshot.options.maxDifferences = 0;
    restoreError.clear();
    if (!require(!contractDialog.restoreSessionState(invalidSnapshot, &restoreError)
                     && restoreError.contains(QString::fromUtf8("最大差异数")),
                 "invalid text typed session state should return a Chinese error")) {
        return 1;
    }

    TextCompareDialog routingDialog(leftPath, rightPath);
    routingDialog.setSession(QStringLiteral("session-current"));
    QLabel* routingStatus = routingDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    if (!require(routingStatus != 0,
                 "text task routing test should find the page status label")) {
        return 1;
    }
    qRegisterMetaType<texttask::TextTaskResult>();
    auto waitForDialogIdle = [](TextCompareDialog& dlg, int timeoutMs = 5000) {
        QElapsedTimer timer;
        timer.start();
        while (dlg.isComparisonRunning() && timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        QCoreApplication::processEvents();
        return !dlg.isComparisonRunning();
    };
    routingDialog.recompare();
    if (!require(routingDialog.isComparisonRunning(),
                 "text task routing test should expose the active typed task")) {
        return 1;
    }
    const texttask::TextTaskRequest activeRequest = routingDialog.activeTaskRequest();
    texttask::TextTaskResult staleResult;
    staleResult.taskId = QStringLiteral("task-wrong");
    staleResult.sessionId = activeRequest.sessionId;
    staleResult.generation = activeRequest.generation;
    staleResult.comparison.ok = true;
    staleResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, staleResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "text result with a wrong task id should be discarded")) {
        return 1;
    }
    staleResult.taskId = activeRequest.taskId;
    staleResult.sessionId = QStringLiteral("session-wrong");
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, staleResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "text result with a wrong session id should be discarded")) {
        return 1;
    }
    staleResult.sessionId = activeRequest.sessionId;
    staleResult.generation = activeRequest.generation + 1;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, staleResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "text result with a wrong generation should be discarded")) {
        return 1;
    }
    if (!require(waitForDialogIdle(routingDialog),
                 "active typed text task should finish during routing test")) {
        return 1;
    }
    if (!require(routingStatus->text().contains(QString::fromUtf8("差异段")),
                 "current typed text task result should reach the page")) {
        return 1;
    }
    const texttask::TextSessionState firstTaskState = routingDialog.sessionState();
    if (!require(firstTaskState.generation == 1 && !firstTaskState.dirty,
                 "text typed session snapshot should expose the first task generation")) {
        return 1;
    }

    routingDialog.recompare();
    if (!require(routingDialog.isComparisonRunning(),
                 "second typed text task should expose a running generation")) {
        return 1;
    }
    const texttask::TextTaskRequest secondRequest = routingDialog.activeTaskRequest();
    texttask::TextTaskResult oldGenerationResult;
    oldGenerationResult.taskId = secondRequest.taskId;
    oldGenerationResult.sessionId = secondRequest.sessionId;
    oldGenerationResult.generation = activeRequest.generation;
    oldGenerationResult.comparison.ok = true;
    oldGenerationResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, oldGenerationResult))
                     && routingStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "a previous generation result should be discarded after recompare")) {
        return 1;
    }
    if (!require(waitForDialogIdle(routingDialog),
                 "second typed text task should finish during generation test")) {
        return 1;
    }
    const QString completedRoutingStatus = routingStatus->text();
    texttask::TextTaskResult duplicateResult;
    duplicateResult.taskId = secondRequest.taskId;
    duplicateResult.sessionId = secondRequest.sessionId;
    duplicateResult.generation = secondRequest.generation;
    duplicateResult.taskSummary.state = comparetask::TaskState::Completed;
    duplicateResult.comparison.ok = true;
    duplicateResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &routingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, duplicateResult))
                     && routingStatus->text() == completedRoutingStatus,
                 "a duplicate terminal text result should not overwrite the page")) {
        return 1;
    }
    const texttask::TextSessionState secondTaskState = routingDialog.sessionState();
    if (!require(secondTaskState.generation == 2 && !secondTaskState.dirty,
                 "text typed session snapshot should advance its task generation")) {
        return 1;
    }

    TextCompareDialog standaloneRoutingDialog(leftPath, rightPath);
    QLabel* standaloneStatus = standaloneRoutingDialog.findChild<QLabel*>(
        QStringLiteral("textStatus"));
    if (!require(standaloneStatus != 0,
                 "standalone text task routing should find the page status label")) {
        return 1;
    }
    standaloneRoutingDialog.recompare();
    if (!require(standaloneRoutingDialog.isComparisonRunning(),
                 "standalone text task routing should expose the active typed task")) {
        return 1;
    }
    const texttask::TextTaskRequest standaloneRequest = standaloneRoutingDialog.activeTaskRequest();
    texttask::TextTaskResult standaloneStaleResult;
    standaloneStaleResult.taskId = standaloneRequest.taskId;
    standaloneStaleResult.sessionId = QStringLiteral("session-wrong-standalone");
    standaloneStaleResult.generation = standaloneRequest.generation;
    standaloneStaleResult.comparison.ok = true;
    standaloneStaleResult.comparison.equal = true;
    if (!require(QMetaObject::invokeMethod(
                     &standaloneRoutingDialog, "handleTaskResult", Qt::DirectConnection,
                     Q_ARG(texttask::TextTaskResult, standaloneStaleResult))
                     && standaloneStatus->text() == QString::fromUtf8("正在流式比较文本..."),
                 "standalone text result with a wrong session id should be discarded")) {
        return 1;
    }
    if (!require(waitForDialogIdle(standaloneRoutingDialog),
                 "standalone typed text task should finish during routing test")) {
        return 1;
    }
    if (!require(standaloneStatus->text().contains(QString::fromUtf8("差异段")),
                 "standalone current typed text task result should reach the page")) {
        return 1;
    }

    TextCompareDialog fallbackDialog(leftPath, rightPath);
    QLabel* fallbackStatus = fallbackDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    texttask::TextTaskResult fallbackResult;
    fallbackDialog.recompare();
    if (!require(fallbackDialog.isComparisonRunning(), "fallback error should use a live task identity")) return 1;
    const auto fallbackId = fallbackDialog.activeTaskRequest();
    fallbackResult.taskId = fallbackId.taskId;
    fallbackResult.sessionId = fallbackId.sessionId;
    fallbackResult.generation = fallbackId.generation;
    fallbackResult.taskSummary.state = comparetask::TaskState::Failed;
    fallbackResult.taskSummary.error = QStringLiteral("后台任务未返回文本错误。");
    fallbackResult.comparison.ok = false;
    if (!require(fallbackStatus != 0
                     && QMetaObject::invokeMethod(
                            &fallbackDialog, "handleTaskResult", Qt::DirectConnection,
                            Q_ARG(texttask::TextTaskResult, fallbackResult))
                     && fallbackStatus->text().contains(
                            QStringLiteral("后台任务未返回文本错误。")),
                 "text task summary error should reach the page when comparison error is empty")) {
        return 1;
    }
    waitForDialogIdle(fallbackDialog);

    const QString missingTextPath = directory.filePath(QStringLiteral("missing-text-input.txt"));
    QFile::remove(missingTextPath);
    TextCompareDialog missingInputDialog(missingTextPath, rightPath);
    QLabel* missingStatus = missingInputDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* missingState = missingInputDialog.findChild<QLabel*>(
        QStringLiteral("textComparisonState"));
    QLabel* missingPosition = missingInputDialog.findChild<QLabel*>(
        QStringLiteral("textDifferencePosition"));
    QToolButton* missingStart = missingInputDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    missingInputDialog.recompare();
    if (!require(!QFileInfo(missingTextPath).exists()
                     && missingInputDialog.isComparisonRunning()
                     && missingStatus != 0
                     && missingState != 0
                     && missingPosition != 0
                     && missingStart != 0,
                 "missing text input should start a real typed task with discoverable controls")) {
        return 1;
    }
    if (!require(waitForDialogIdle(missingInputDialog),
                 "missing text input task should finish without hanging")) {
        return 1;
    }
    if (!require(missingInputDialog.taskState() == comparetask::TaskState::Failed
                     && !missingInputDialog.isComparisonRunning()
                     && missingStart->isEnabled()
                     && missingStatus->text()
                            == QString::fromUtf8("文本比较失败：左右输入必须是存在的普通文本文件。")
                     && missingState->text() == QString::fromUtf8("失败")
                     && missingPosition->text() == QString::fromUtf8("比较失败"),
                 "missing text input should expose a Chinese failure diagnostic and restore retry")) {
        return 1;
    }

#ifdef Q_OS_WIN
    const QString lockedTextPath = directory.filePath(QStringLiteral("locked-text-input.txt"));
    if (!require(writeFile(lockedTextPath, QByteArray("locked input\n")),
                 "locked text fixture should be written")) {
        return 1;
    }
    const HANDLE lockHandle = CreateFileW(
        reinterpret_cast<LPCWSTR>(lockedTextPath.utf16()),
        GENERIC_READ,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (!require(lockHandle != INVALID_HANDLE_VALUE,
                 "locked text fixture should acquire an exclusive Windows handle")) {
        return 1;
    }
    TextCompareDialog lockedInputDialog(lockedTextPath, rightPath);
    QLabel* lockedStatus = lockedInputDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* lockedState = lockedInputDialog.findChild<QLabel*>(
        QStringLiteral("textComparisonState"));
    QToolButton* lockedStart = lockedInputDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    lockedInputDialog.recompare();
    const bool lockedFinished = waitForDialogIdle(lockedInputDialog);
    CloseHandle(lockHandle);
    if (!require(lockedFinished
                     && lockedStatus != 0
                     && lockedState != 0
                     && lockedStart != 0
                     && lockedInputDialog.taskState() == comparetask::TaskState::Failed
                     && !lockedInputDialog.isComparisonRunning()
                     && lockedStart->isEnabled()
                     && lockedStatus->text().startsWith(
                            QString::fromUtf8("文本比较失败：无法打开文本内容："))
                     && lockedState->text() == QString::fromUtf8("失败"),
                 "an exclusively locked text input should expose a Chinese open failure and restore retry")) {
        return 1;
    }
#endif

    const QStringList expectedMenuTitles = {
        QString::fromUtf8("会话(S)"),
        QString::fromUtf8("文件(F)"),
        QString::fromUtf8("编辑(E)"),
        QString::fromUtf8("搜索(R)"),
        QString::fromUtf8("视图(V)"),
        QString::fromUtf8("工具(T)"),
        QString::fromUtf8("帮助(H)")
    };
    QStringList actualMenuTitles;
    for (QAction* menuAction : menuBar->actions()) {
        actualMenuTitles.append(menuAction->text());
    }
    if (!require(actualMenuTitles == expectedMenuTitles,
                 "text session shell should keep the fixed menu titles and order")) {
        return 1;
    }
    QMenu* editMenu = 0;
    for (QAction* menuAction : menuBar->actions()) {
        if (menuAction->text() == QString::fromUtf8("编辑(E)")) {
            editMenu = menuAction->menu();
            break;
        }
    }
    const QList<QAction*> editActions = editMenu ? editMenu->actions() : QList<QAction*>();
    if (!require(editMenu
                     && alignWithAction->text() == QString::fromUtf8("与另一侧对齐...")
                     && isolateLinesAction->text() == QString::fromUtf8("隔离选中行")
                     && editActions.contains(alignWithAction)
                     && editActions.contains(isolateLinesAction)
                     && editActions.contains(undoManualAlignmentAction)
                     && editActions.contains(redoManualAlignmentAction)
                     && editActions.contains(clearManualAlignmentsAction)
                     && editActions.indexOf(alignWithAction)
                            < editActions.indexOf(isolateLinesAction)
                     && editActions.indexOf(isolateLinesAction)
                            < editActions.indexOf(undoManualAlignmentAction)
                     && editActions.indexOf(undoManualAlignmentAction)
                            < editActions.indexOf(redoManualAlignmentAction)
                     && editActions.indexOf(redoManualAlignmentAction)
                            < editActions.indexOf(clearManualAlignmentsAction),
                 "manual alignment commands should use Chinese labels and the expected Edit menu order")) {
        return 1;
    }
    if (!require(syntaxHighlightingAction->isCheckable()
                     && syntaxHighlightingAction->isChecked()
                     && leftSyntaxHighlighter->property("syntaxHighlightingEnabled").toBool()
                     && rightSyntaxHighlighter->property("syntaxHighlightingEnabled").toBool(),
                 "Syntax Highlighting should be visible and enabled by default")) {
        return 1;
    }
    if (!require(dialog.findChild<QTableWidget*>() == 0
                     && table->model()->objectName() == QStringLiteral("textResultsModel"),
                 "text results should use the virtual table model")) {
        return 1;
    }
    if (!require(position->text() == QString::fromUtf8("尚未比较"),
                 "text difference position should distinguish the not-started state")) {
        return 1;
    }
    const apptheme::Tokens lightTk = apptheme::tokens(false);
    const QColor winColor = dialog.palette().color(QPalette::Window);
    const QColor editorBase = leftPreview->palette().color(QPalette::Base);
    if (!require((winColor == lightTk.canvas || winColor == QColor(240, 240, 240))
                     && (editorBase == lightTk.surface || editorBase == QColor(Qt::white)),
                 "text dialog should use the active Fluent Light or neutral palette")) {
        return 1;
    }
    const int defaultHeaderHeight = menuBar->height() + topArea->height() + 2;
    if (!require(fileInfoAction->isCheckable() && fileInfoAction->isChecked()
                     && fileInfoPanel->isVisible()
                     && defaultHeaderHeight == 128,
                 "File Info should default visible like the official Text Compare header")) {
        std::cerr << "  checked=" << fileInfoAction->isChecked()
                  << " fileInfoVisible=" << fileInfoPanel->isVisible()
                  << " menuBarHeight=" << menuBar->height()
                  << " topAreaHeight=" << topArea->height()
                  << " headerHeight=" << defaultHeaderHeight << std::endl;
        return 1;
    }
    fileInfoAction->setChecked(false);
    app.processEvents();
    if (!require(!fileInfoAction->isChecked() && !fileInfoPanel->isVisible()
                     && menuBar->height() + topArea->height() + 2 == 110,
                 "File Info should return its height to the text workspace when hidden")) {
        return 1;
    }
    fileInfoAction->setChecked(true);
    app.processEvents();
    if (!require(fileInfoAction->isChecked() && fileInfoPanel->isVisible()
                     && menuBar->height() + topArea->height() + 2 == 128,
                 "File Info should restore after optional review")) {
        return 1;
    }
    if (!require(textDetailsAction->isCheckable() && textDetailsAction->isChecked()
                     && detailArea->isVisible() && detailArea->height() >= 50
                     && dialog.findChild<QPlainTextEdit*>(QStringLiteral("textDetailAlignView")) != nullptr,
                 "Text Details should default visible with aligned char-diff bar")) {
        return 1;
    }
    textDetailsAction->setChecked(false);
    app.processEvents();
    if (!require(!textDetailsAction->isChecked() && !detailArea->isVisible(),
                 "Text Details should hide when toggled off")) {
        return 1;
    }
    textDetailsAction->setChecked(true);
    app.processEvents();
    if (!require(textDetailsAction->isChecked() && detailArea->isVisible(),
                 "Text Details should restore when toggled back on")) {
        return 1;
    }
    const int paneWidthWithThumbnail = leftPane->width() + rightPane->width();
    thumbnailAction->setChecked(false);
    app.processEvents();
    if (!require(thumbnailAction->isCheckable() && !thumbnailAction->isChecked()
                     && !overview->isVisible()
                     && leftPane->width() + rightPane->width()
                         >= paneWidthWithThumbnail + 40,
                 "Thumbnail should hide the 40 px overview and return its width to the text panes")) {
        return 1;
    }
    thumbnailAction->setChecked(true);
    app.processEvents();
    if (!require(thumbnailAction->isChecked() && overview->isVisible()
                     && overview->width() == 40
                     && leftPane->width() + rightPane->width() == paneWidthWithThumbnail,
                 "Thumbnail should restore the measured default overview width")) {
        return 1;
    }
    const int viewportWidth = leftPreview->viewport()->width()
        + rightPreview->viewport()->width();
    const int lineWidth = leftLineNumbers->width()
        + rightLineNumbers->width();
    lineNumbersAction->setChecked(false);
    app.processEvents();
    const int compactMarkerAreaWidth = leftLineNumbers->width()
        + rightLineNumbers->width();
    if (!require(lineNumbersAction->isCheckable() && !lineNumbersAction->isChecked()
                     && !leftLineNumbers->property("lineNumbersVisible").toBool()
                     && !rightLineNumbers->property("lineNumbersVisible").toBool()
                     && compactMarkerAreaWidth < lineWidth
                     && leftPreview->viewport()->width()
                            + rightPreview->viewport()->width()
                         >= viewportWidth
                             + lineWidth - compactMarkerAreaWidth,
                 "Line Numbers should hide both number columns and return their width while preserving the copy-marker strip")) {
        return 1;
    }
    lineNumbersAction->setChecked(true);
    app.processEvents();
    if (!require(lineNumbersAction->isChecked()
                     && leftLineNumbers->property("lineNumbersVisible").toBool()
                     && rightLineNumbers->property("lineNumbersVisible").toBool()
                     && leftLineNumbers->width() + rightLineNumbers->width()
                         == lineWidth
                     && leftPreview->viewport()->width()
                            + rightPreview->viewport()->width()
                         == viewportWidth,
                 "Line Numbers should restore both number columns and the original viewport geometry")) {
        return 1;
    }
    if (!require(visibleWhitespaceAction->isCheckable()
                     && !visibleWhitespaceAction->isChecked()
                     && !leftPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces)
                     && !rightPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces),
                 "Visible Whitespace should be off by default on both text panes")) {
        return 1;
    }
    visibleWhitespaceAction->setChecked(true);
    app.processEvents();
    if (!require(leftPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces)
                     && rightPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces),
                 "Visible Whitespace should show spaces and tabs on both text panes")) {
        return 1;
    }
    visibleWhitespaceAction->setChecked(false);
    app.processEvents();
    if (!require(!leftPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces)
                     && !rightPreview->document()->defaultTextOption().flags().testFlag(
                         QTextOption::ShowTabsAndSpaces),
                 "Visible Whitespace should restore both text panes when disabled")) {
        return 1;
    }
    if (!require(wordWrapAction->isCheckable() && !wordWrapAction->isChecked()
                     && leftPreview->lineWrapMode() == QPlainTextEdit::NoWrap
                     && rightPreview->lineWrapMode() == QPlainTextEdit::NoWrap,
                 "Word Wrap should be off by default on both text panes")) {
        return 1;
    }
    wordWrapAction->setChecked(true);
    app.processEvents();
    if (!require(leftPreview->lineWrapMode() == QPlainTextEdit::WidgetWidth
                     && rightPreview->lineWrapMode() == QPlainTextEdit::WidgetWidth,
                 "Word Wrap should wrap long lines in both text panes")) {
        return 1;
    }
    wordWrapAction->setChecked(false);
    app.processEvents();
    if (!require(leftPreview->lineWrapMode() == QPlainTextEdit::NoWrap
                     && rightPreview->lineWrapMode() == QPlainTextEdit::NoWrap,
                 "Word Wrap should restore both text panes when disabled")) {
        return 1;
    }
    const int leftPreviewHeight = leftPreview->height();
    const int rightPreviewHeight = rightPreview->height();
    rulerAction->setChecked(false);
    app.processEvents();
    if (!require(rulerAction->isCheckable() && !rulerAction->isChecked()
                     && !leftRuler->isVisible() && !rightRuler->isVisible()
                     && leftPreview->height() >= leftPreviewHeight + 18
                     && rightPreview->height() >= rightPreviewHeight + 18,
                 "Ruler should hide both line detail strips and return their height to the text panes")) {
        return 1;
    }
    rulerAction->setChecked(true);
    app.processEvents();
    if (!require(rulerAction->isChecked()
                     && leftRuler->isVisible() && rightRuler->isVisible()
                     && leftRuler->height() == 18 && rightRuler->height() == 18
                     && leftPreview->height() == leftPreviewHeight
                     && rightPreview->height() == rightPreviewHeight,
                 "Ruler should restore the measured default line detail strips")) {
        return 1;
    }
    const int measuredToolbarHeight = commandBar->sizeHint().height();
    toolbarAction->setChecked(false);
    app.processEvents();
    if (!require(toolbarAction->isCheckable() && !toolbarAction->isChecked()
                     && !commandBar->isVisible() && measuredToolbarHeight > 0
                     && menuBar->height() + topArea->height() + 2
                         == 128 - measuredToolbarHeight,
                 "Toolbar should hide the command bar and return its measured height to the text workspace")) {
        return 1;
    }
    fileInfoAction->setChecked(false);
    app.processEvents();
    if (!require(menuBar->height() + topArea->height() + 2
                     == 110 - measuredToolbarHeight,
                 "hidden Toolbar and File Info should compose without reserving either row")) {
        return 1;
    }
    fileInfoAction->setChecked(true);
    app.processEvents();
    toolbarAction->setChecked(true);
    app.processEvents();
    if (!require(toolbarAction->isChecked() && commandBar->isVisible()
                     && menuBar->height() + topArea->height() + 2 == 128,
                 "Toolbar should restore the measured default command area")) {
        return 1;
    }
    ignoreCase->setChecked(true);
    if (!require(!advancedOptions->isVisible() && !maxDifferences->isVisible()
                     && !stopAtMax->isChecked()
                     && !copySectionLeftToRight->isVisible()
                     && !copySectionRightToLeft->isVisible()
                     && !toolbarCopy->isEnabled(),
                 "automatic text mode should hide limits and scan fully by default")) {
        return 1;
    }
    advanced->click();
    app.processEvents();
    if (!require(advancedOptions->isVisible() && maxDifferences->isVisible(),
                 "text retention and early-stop controls should remain available in advanced rules")) {
        return 1;
    }
    advanced->click();
    app.processEvents();
    int failures = 0;
    failures += !require(start->text() == QString::fromUtf8("重新比较"),
                         "text compare should expose the unified Recompare action");
    failures += !require(toolbarHome->toolButtonStyle() == Qt::ToolButtonTextBesideIcon
                              && toolbarSessions->toolButtonStyle() == Qt::ToolButtonTextBesideIcon
                              && toolbarSwap->toolButtonStyle() == Qt::ToolButtonTextBesideIcon,
                          "text toolbar should use the horizontal Beyond Compare button layout");
    failures += !require(toggleBookmark3Action->shortcut()
                             == QKeySequence(QStringLiteral("Ctrl+Shift+3"))
                         && goToBookmark3Action->shortcut()
                             == QKeySequence(QStringLiteral("Ctrl+3"))
                         && !toggleBookmark3Action->isEnabled()
                         && !goToBookmark3Action->isEnabled()
                         && !clearBookmarksAction->isEnabled()
                         && !alignWithAction->isEnabled()
                         && !isolateLinesAction->isEnabled()
                         && !undoManualAlignmentAction->isEnabled()
                         && !redoManualAlignmentAction->isEnabled()
                         && !clearManualAlignmentsAction->isEnabled(),
                         "numbered bookmarks and manual alignment actions should stay disabled before a document is loaded");
    const QString leftHistoryPath = directory.filePath(QStringLiteral("left_history.txt"));
    const QString rightHistoryPath = directory.filePath(QStringLiteral("right_history.txt"));
    failures += !require(writeFile(leftHistoryPath, QByteArray("Alpha\nhistory\nbeta\n"))
                         && writeFile(rightHistoryPath, QByteArray("alpha\nhistory\nbeta\n")),
                         "path history fixtures should be written");
    leftEdit->setEditText(leftHistoryPath);
    QMetaObject::invokeMethod(leftPathLine, "editingFinished", Qt::DirectConnection);
    rightEdit->setEditText(rightHistoryPath);
    QMetaObject::invokeMethod(rightPathLine, "editingFinished", Qt::DirectConnection);
    failures += !require(leftEdit->itemText(0) == leftHistoryPath
                         && rightEdit->itemText(0) == rightHistoryPath
                         && leftEdit->findText(leftPath, Qt::MatchFixedString) >= 0
                         && rightEdit->findText(rightPath, Qt::MatchFixedString) >= 0
                         && leftPathLine->cursorPosition() == 0
                         && rightPathLine->cursorPosition() == 0,
                         "manual edits should enter the bounded in-window path history");
    leftEdit->setEditText(leftPath);
    QMetaObject::invokeMethod(leftPathLine, "editingFinished", Qt::DirectConnection);
    rightEdit->setEditText(rightPath);
    QMetaObject::invokeMethod(rightPathLine, "editingFinished", Qt::DirectConnection);
    toolbarSwap->click();
    app.processEvents();
    failures += !require(leftEdit->currentText() == rightPath
                         && rightEdit->currentText() == leftPath
                         && leftEdit->findText(rightPath, Qt::MatchFixedString) >= 0
                         && rightEdit->findText(leftPath, Qt::MatchFixedString) >= 0
                         && dialog.windowTitle().startsWith(QStringLiteral("right.pas - ")),
                         "Swap Sides should update both editable path histories");
    toolbarSwap->click();
    app.processEvents();
    failures += !require(leftEdit->currentText() == leftPath
                         && rightEdit->currentText() == rightPath
                         && dialog.windowTitle().startsWith(QStringLiteral("left.pas - ")),
                         "second Swap Sides should restore the original text fixtures");
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "text comparison should start through the dialog")) {
        return 1;
    }
    failures += !require(position->text() == QString::fromUtf8("正在比较"),
                         "text difference position should distinguish the running state");
    QMetaObject::invokeMethod(overflow->parent(), "syncOverflowActions", Qt::DirectConnection);
    bool hasRulesAction = false;
    bool hasCopyAction = false;
    for (QAction* action : overflow->menu()->actions()) {
        hasRulesAction = hasRulesAction
            || (action->isVisible() && action->text().contains(QString::fromUtf8("规则")));
        hasCopyAction = hasCopyAction
            || (action->isVisible() && action->text().contains(QString::fromUtf8("复制")));
    }
    const bool windowFrameCaptureMode = qEnvironmentVariableIsSet(
        "TEXT_UI_CAPTURE_WINDOW_FRAME");
    if (!windowFrameCaptureMode
        && (dialog.width() != 760 || dialog.height() != 480)) {
        std::cerr << "size: " << dialog.width() << "x" << dialog.height() << std::endl;
    }
    if (!windowFrameCaptureMode) {
        failures += !require(dialog.width() == 760 && dialog.height() == 480,
                              "text dialog should retain the requested 760x480 size");
    }
    failures += !require(dialog.windowTitle().startsWith(QStringLiteral("left.pas - "))
                          && dialog.windowTitle().contains(QString::fromUtf8("文本比较"))
                          && dialog.windowTitle().contains(QStringLiteral("Compare"))
                          && !dialog.windowTitle().contains(QStringLiteral("Beyond Compare")),
                          "text dialog title should identify the left file and Compare view without copying Beyond Compare branding");
    failures += !require(!dialog.windowIcon().isNull(),
                          "text dialog title bar should reuse the Compare application icon");
    failures += !require(dialog.windowFlags().testFlag(Qt::FramelessWindowHint)
                          && customTitleBar->height() == 30
                          && customTitleBar->geometry().top() == 0
                          && customTitle->text() == dialog.windowTitle()
                          && customTitle->toolTip() == dialog.windowTitle()
                          && !customTitleIcon->pixmap().isNull()
                          && titleMinimize->text() == QString::fromUtf8("─")
                          && !titleClose->icon().isNull()
                          && titleMinimize->size() == QSize(46, 30)
                          && titleMaximize->size() == QSize(46, 30)
                          && titleClose->size() == QSize(46, 30)
                          && titleMinimize->geometry().left()
                              < titleMaximize->geometry().left()
                          && titleMaximize->geometry().left()
                              < titleClose->geometry().left()
                          && customTitleBar->styleSheet().isEmpty(),
                          "text dialog should replace the blue native caption with a themed custom title bar");
#ifdef Q_OS_WIN
    COLORREF captionColor = 0;
    COLORREF titleTextColor = 0;
    if (!dialog.windowFlags().testFlag(Qt::FramelessWindowHint)
        && readDwmColor(dialog, 35, &captionColor)
        && readDwmColor(dialog, 36, &titleTextColor)) {
        failures += !require(captionColor == RGB(240, 240, 240)
                              && titleTextColor == RGB(0, 0, 0),
                              "text dialog title bar should request the measured light native caption colors");
    }
#endif
    failures += !require(isInside(dialog, start) && isInside(dialog, overflow),
                          "760px text toolbar should keep Reload and overflow inside the dialog");
    failures += !require(!ignoreCase->isVisible(),
                          "760px text toolbar should keep advanced rules collapsed");
    failures += !require(leftBrowse->text().isEmpty() && rightBrowse->text().isEmpty()
                         && !leftBrowse->icon().isNull() && !rightBrowse->icon().isNull()
                         && leftBrowse->size() == QSize(24, 22)
                         && rightBrowse->size() == QSize(24, 22)
                         && leftPathSave->size() == QSize(20, 22)
                         && rightPathSave->size() == QSize(20, 22)
                         && !leftPathSave->isEnabled()
                         && !rightPathSave->isEnabled()
                         && !leftPathSave->icon().isNull()
                         && !rightPathSave->icon().isNull()
                         && leftPathSave->toolTip().contains(QString::fromUtf8("保存"))
                         && rightPathSave->toolTip().contains(QString::fromUtf8("保存"))
                         && leftPathSlot->text() == QStringLiteral("A")
                         && rightPathSlot->text() == QStringLiteral("B")
                         && leftPathSlot->width() >= 22 && leftPathSlot->width() <= 24
                         && rightPathSlot->width() >= 22 && rightPathSlot->width() <= 24
                         && leftEdit->height() >= 22 && leftEdit->height() <= 28
                         && rightEdit->height() >= 22 && rightEdit->height() <= 28
                         && leftEdit->isEditable()
                         && rightEdit->isEditable()
                         && leftEdit->count() >= 1
                         && rightEdit->count() >= 1
                         && leftEdit->itemText(0) == leftPath
                         && rightEdit->itemText(0) == rightPath
                         && leftEdit->maxCount() == 12
                         && rightEdit->maxCount() == 12
                         && leftEdit->styleSheet().contains(QStringLiteral("#b6c7d8"))
                         && rightEdit->styleSheet().contains(QStringLiteral("#b6c7d8"))
                         && leftPathLine->cursorPosition() == 0
                         && rightPathLine->cursorPosition() == 0
                         && leftMetadata->text().contains(QStringLiteral("Pascal Source"))
                         && rightMetadata->text().contains(QStringLiteral("Pascal Source"))
                         && leftMetadata->text().contains(QStringLiteral("· UTF-8 ·"))
                         && rightMetadata->text().contains(QStringLiteral("· UTF-8 ·"))
                         && leftMetadata->text().endsWith(QStringLiteral("· Unix"))
                         && rightMetadata->text().endsWith(QStringLiteral("· Unix"))
                         && leftPaneTitle->isHidden() && rightPaneTitle->isHidden(),
                         "text file headers should expose Beyond Compare style path slots and bounded file info");
    failures += !require(!editButton->isVisible(),
                          "760px text toolbar should keep legacy Edit outside the toolbar");
    failures += !require(hasRulesAction && hasCopyAction,
                          "collapsed Rules and Copy commands should remain in overflow");
    failures += !require(!leftEdit->isEnabled() && !rightEdit->isEnabled()
                         && !start->isEnabled() && cancel->isEnabled()
                         && !exportButton->isEnabled() && !editButton->isEnabled()
                         && progress->isVisible(),
                         "text inputs should lock while the worker is running");

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        if (table->model()->rowCount() == 6 && start->isEnabled()) {
            loop.quit();
        }
    });
    timeout.start();
    poll.start();
    loop.exec();

    failures += !require(table->model()->rowCount() == 6 && start->isEnabled(),
                         "background text result should reach the table");
    failures += !require(!beforeRows.isEmpty() && beforeRows.size() == afterRows.size()
                         && beforeRows.last() == 0 && afterRows.last() == 6,
                         "model reset must expose old rows before installing comparison results");
    failures += !require(!progress->isVisible()
                         && statusIcon->isVisible()
                         && statusIcon->text() == QString::fromUtf8("≠")
                         && status->text() == QString::fromUtf8("2 个差异段")
                         && comparisonState->text() == QString::fromUtf8("差异")
                         && editMode->text() == QString::fromUtf8("实时编辑")
                         && loadTime->text().startsWith(QString::fromUtf8("用时 "))
                         && loadTime->text().endsWith(QString::fromUtf8(" 秒"))
                         && isInside(*statusBar, statusIcon)
                         && isInside(*statusBar, status)
                         && isInside(*statusBar, comparisonState)
                         && isInside(*statusBar, editMode)
                         && isInside(*statusBar, loadTime)
                         && statusIcon->geometry().right() < status->geometry().left()
                         && status->fontMetrics().horizontalAdvance(status->text())
                             <= status->contentsRect().width()
                         && comparisonState->fontMetrics().horizontalAdvance(
                                comparisonState->text())
                             <= comparisonState->contentsRect().width()
                         && editMode->fontMetrics().horizontalAdvance(editMode->text())
                             <= editMode->contentsRect().width()
                         && loadTime->fontMetrics().horizontalAdvance(loadTime->text())
                             <= loadTime->contentsRect().width()
                         && status->toolTip().contains(QString::fromUtf8("左右文本存在差异"))
                         && statusIcon->toolTip() == status->toolTip()
                         && statusIcon->accessibleDescription() == status->toolTip()
                         && status->accessibleDescription() == status->toolTip(),
                         "completed text status should use honest Beyond Compare style segments while preserving the full explanation");
    const QImage statusIconImage = statusIcon->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int statusIconRedPixels = 0;
    for (int y = 0; y < statusIconImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            statusIconImage.constScanLine(y));
        for (int x = 0; x < statusIconImage.width(); ++x) {
            const QColor pixelColor(pixels[x]);
            if (pixelColor.red() >= 180
                && pixelColor.green() <= 80
                && pixelColor.blue() <= 80) {
                ++statusIconRedPixels;
            }
        }
    }
    failures += !require(statusIconRedPixels > 0,
                          "text status should expose a red difference marker before the section count");
    const QImage statusImage = statusBar->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int statusBackgroundPixels = 0;
    for (int y = 0; y < statusImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            statusImage.constScanLine(y));
        for (int x = 0; x < statusImage.width(); ++x) {
            if (pixels[x] == lightTk.elevated.rgb() || pixels[x] == qRgb(240, 240, 240)) {
                ++statusBackgroundPixels;
            }
        }
    }
    failures += !require(statusBackgroundPixels
                              > statusImage.width() * statusImage.height() / 2,
                          "text status bar should use the measured light-gray segmented background");
    const bool darkMainPalette = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor expectedDiffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, darkMainPalette);
    const QColor expectedDiffFg = darkMainPalette ? QColor(255, 138, 138) : QColor(185, 28, 28);
    bool leftDifferenceFullWidth = false;
    for (const QTextEdit::ExtraSelection& selection : leftPreview->extraSelections()) {
        leftDifferenceFullWidth = leftDifferenceFullWidth
            || (selection.cursor.blockNumber() == 1
                && selection.format.property(QTextFormat::FullWidthSelection).toBool()
                && selection.format.background().color() == expectedDiffBg
                && selection.format.foreground().color() == expectedDiffFg);
    }
    bool rightMissingHatched = false;
    for (const QTextEdit::ExtraSelection& selection : rightPreview->extraSelections()) {
        rightMissingHatched = rightMissingHatched
            || (selection.cursor.blockNumber() == 1
                && selection.format.property(QTextFormat::FullWidthSelection).toBool()
                && selection.format.background().style() == Qt::BDiagPattern);
    }
    failures += !require(!leftPreview->isReadOnly() && !rightPreview->isReadOnly()
                         && leftPreview->toPlainText() == QString::fromUtf8(leftTextFixture)
                         && rightPreview->toPlainText() == QString::fromUtf8(expectedRightPreview)
                         && !leftPreview->extraSelections().isEmpty()
                         && !rightPreview->extraSelections().isEmpty()
                         && leftDifferenceFullWidth && rightMissingHatched
                         && leftPreview->textCursor().blockNumber() == 1
                         && position->text().contains(QString::fromUtf8("差异 1 / 6")),
                         "main text workspace should enter live-edit mode with full-width differences and hatched missing-side row");
    const int markedBlock = 10;
    filterAll->click();
    app.processEvents();
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(markedBlock)));
    leftPreview->centerCursor();
    app.processEvents();
    toggleBookmark3Action->trigger();
    app.processEvents();
    const QVector<QPair<int, quint64> > numberedBookmarks = dialog.textBookmarks();
    const QImage bookmarkImage = leftLineNumbers->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int purpleBookmarkPixels = 0;
    for (int y = 0; y < bookmarkImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            bookmarkImage.constScanLine(y));
        for (int x = 0; x < bookmarkImage.width(); ++x) {
            if (pixels[x] == qRgb(125, 91, 182)) ++purpleBookmarkPixels;
        }
    }
    failures += !require(numberedBookmarks.size() == 1
                         && numberedBookmarks.constFirst().first == 3
                         && numberedBookmarks.constFirst().second
                                == static_cast<quint64>(markedBlock + 1)
                         && goToBookmark3Action->isEnabled()
                         && clearBookmarksAction->isEnabled()
                         && purpleBookmarkPixels > 0
                         && status->text().contains(QString::fromUtf8("已添加文本书签 3")),
                         "Text bookmark 3 should bind to the current comparison line and paint a numbered purple marker");
    filterDifferences->click();
    app.processEvents();
    leftPreview->setTextCursor(QTextCursor(leftPreview->document()->firstBlock()));
    goToBookmark3Action->trigger();
    app.processEvents();
    failures += !require(leftPreview->textCursor().blockNumber() == markedBlock
                         && filterAll->isChecked()
                         && status->text().contains(QString::fromUtf8("文本书签 3")),
                         "Go To Text bookmark should reveal a filtered line and restore its cursor");
    toggleBookmark4Action->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 1
                         && dialog.textBookmarks().constFirst().first == 4
                         && !goToBookmark3Action->isEnabled(),
                         "a comparison line should carry only one numbered Text bookmark");
    clearBookmarksAction->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().isEmpty()
                         && !clearBookmarksAction->isEnabled()
                         && status->text() == QString::fromUtf8("已清空全部文本书签。"),
                         "Clear Text Bookmarks should remove every marker with Chinese feedback");
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(4)));
    toggleBookmark3Action->trigger();
    rightPreview->setFocus();
    rightPreview->setTextCursor(QTextCursor(
        rightPreview->document()->findBlockByNumber(4)));
    toggleBookmark4Action->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 2
                         && dialog.textBookmarks().at(0).first == 3
                         && dialog.textBookmarks().at(0).second == quint64(5)
                         && dialog.textBookmarks().at(1).first == 4
                         && dialog.textBookmarks().at(1).second == quint64(2),
                         "bookmarks should record true file line numbers even across alignment placeholders");
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(4)));
    toggleBookmark4Action->trigger();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 1
                         && dialog.textBookmarks().constFirst().first == 4
                         && dialog.textBookmarks().constFirst().second == quint64(5),
                         "toggling a new bookmark on the same true file line should replace the existing one");
    clearBookmarksAction->trigger();
    app.processEvents();
    filterAll->click();
    app.processEvents();
    QTextBlock manualSourceFirst = leftPreview->document()->findBlockByNumber(5);
    QTextBlock manualSourceLast = leftPreview->document()->findBlockByNumber(6);
    const QString manualSourceFirstText = manualSourceFirst.text();
    const QString manualSourceLastText = manualSourceLast.text();
    QTextCursor manualSourceCursor(manualSourceFirst);
    manualSourceCursor.setPosition(manualSourceLast.position()
                                       + manualSourceLast.length() - 1,
                                   QTextCursor::KeepAnchor);
    leftPreview->setFocus();
    leftPreview->setTextCursor(manualSourceCursor);
    alignWithAction->trigger();
    app.processEvents();
    failures += !require(dialog.property("textManualAlignmentPending").toBool()
                         && dialog.manualAlignmentCount() == 0
                         && status->text().contains(QString::fromUtf8("请单击右侧目标行")),
                         "Align With should enter a Chinese two-step target mode for a multi-line selection");
    QTextBlock manualTargetBlock = rightPreview->document()->findBlockByNumber(8);
    const QString manualTargetFirstText = manualTargetBlock.text();
    const QString manualTargetSecondText = manualTargetBlock.next().text();
    rightPreview->setTextCursor(QTextCursor(manualTargetBlock));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(manualTargetBlock)).center());
    app.processEvents();
    const int remappedBlock = exactBlock(leftPreview, manualSourceFirstText);
    if (remappedBlock >= 0) {
        leftPreview->setTextCursor(QTextCursor(
            leftPreview->document()->findBlockByNumber(remappedBlock)));
        leftPreview->centerCursor();
        app.processEvents();
    }
    const QImage leftManualMarkerImage = leftLineNumbers->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    const QImage rightManualMarkerImage = rightLineNumbers->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int tealManualMarkerPixels = 0;
    for (const QImage& image : {leftManualMarkerImage, rightManualMarkerImage}) {
        for (int y = 0; y < image.height(); ++y) {
            const QRgb* pixels = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                if (pixels[x] == qRgb(0, 137, 123)) ++tealManualMarkerPixels;
            }
        }
    }
    failures += !require(dialog.manualAlignmentCount() == 1
                          && !dialog.property("textManualAlignmentPending").toBool()
                          && undoManualAlignmentAction->isEnabled()
                          && clearManualAlignmentsAction->isEnabled()
                          && leftPreview->document()->blockCount()
                                 == rightPreview->document()->blockCount()
                          && exactBlock(leftPreview, manualSourceFirstText)
                                 == exactBlock(rightPreview, manualTargetFirstText)
                          && exactBlock(leftPreview, manualSourceLastText)
                                 == exactBlock(rightPreview, manualTargetSecondText)
                          && readFile(leftPath) == leftTextFixture
                          && readFile(rightPath) == rightTextFixture
                          && tealManualMarkerPixels > 0
                          && status->text().contains(QString::fromUtf8("已手工对齐"))
                          && status->text().contains(QString::fromUtf8("文件内容未修改")),
                          "manual alignment should remap the bounded preview and paint teal source-line markers");
    const int alignedSourceBlock = exactBlock(leftPreview, manualSourceFirstText);
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(alignedSourceBlock)));
    toggleBookmark3Action->trigger();
    filterDifferences->click();
    nextDifference->click();
    app.processEvents();
    failures += !require(dialog.textBookmarks().size() == 1
                          && dialog.textBookmarks().constFirst().second == quint64(6)
                          && filterDifferences->isChecked()
                          && visibleBlockCount(leftPreview) == visibleBlockCount(rightPreview)
                          && position->text().contains(QString::fromUtf8("差异"))
                          && (copyRightAction->isEnabled()
                              || copyLeftAction->isEnabled()),
                          "manual alignment should preserve bookmarks, filtering, difference navigation, and copy actions");
    clearBookmarksAction->trigger();
    filterAll->click();
    app.processEvents();
    undoManualAlignmentAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && redoManualAlignmentAction->isEnabled()
                         && status->text().contains(QString::fromUtf8("已撤销")),
                         "manual alignment undo should restore the previous preview rule set");
    redoManualAlignmentAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && status->text().contains(QString::fromUtf8("已重做")),
                          "manual alignment redo should restore the rule");
    const int overlappingSourceBlock = exactBlock(
        leftPreview, manualSourceFirstText);
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(overlappingSourceBlock)));
    alignWithAction->trigger();
    rightPreview->setTextCursor(QTextCursor(rightPreview->document()->firstBlock()));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(
                          rightPreview->document()->firstBlock())).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && dialog.property("textManualAlignmentPending").toBool()
                          && status->text().contains(QString::fromUtf8("交叉或重叠")),
                          "overlapping manual alignment rules should be rejected in Chinese");
    const int laterLeftBlock = exactBlock(
        leftPreview, QStringLiteral("implementation"));
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(laterLeftBlock)));
    alignWithAction->trigger();
    rightPreview->setTextCursor(QTextCursor(rightPreview->document()->firstBlock()));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(
                          rightPreview->document()->firstBlock())).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && dialog.property("textManualAlignmentPending").toBool()
                          && status->text().contains(QString::fromUtf8("交叉或重叠")),
                          "crossing manual alignment rules should be rejected in Chinese");
    clearManualAlignmentsAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && undoManualAlignmentAction->isEnabled()
                         && status->text().contains(QString::fromUtf8("已清空全部手工对齐")),
                         "Clear Manual Alignments should be undoable and use Chinese feedback");

    QTextCursor isolateCursor(rightPreview->document()->findBlockByNumber(4));
    rightPreview->setFocus();
    rightPreview->setTextCursor(isolateCursor);
    isolateLinesAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                         && status->text().contains(QString::fromUtf8("已隔离右侧"))
                          && status->text().contains(QString::fromUtf8("文件内容未修改")),
                          "Isolate should create a right-side standalone display group without editing text");
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(
        leftPreview->document()->findBlockByNumber(4)));
    alignWithAction->trigger();
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && !dialog.property("textManualAlignmentPending").toBool()
                          && status->text().contains(QString::fromUtf8("占位行")),
                          "manual alignment should reject an isolation placeholder in Chinese");
    clearManualAlignmentsAction->trigger();
    app.processEvents();

    QTextBlock reverseRightFirst = rightPreview->document()->findBlockByNumber(8);
    QTextBlock reverseRightLast = rightPreview->document()->findBlockByNumber(9);
    QTextCursor reverseRightCursor(reverseRightLast);
    reverseRightCursor.setPosition(reverseRightLast.position()
                                       + reverseRightLast.length() - 1);
    reverseRightCursor.setPosition(reverseRightFirst.position(),
                                   QTextCursor::KeepAnchor);
    rightPreview->setFocus();
    rightPreview->setTextCursor(reverseRightCursor);
    alignWithAction->trigger();
    QTextBlock reverseLeftTarget = leftPreview->document()->findBlockByNumber(11);
    leftPreview->setTextCursor(QTextCursor(reverseLeftTarget));
    leftPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(leftPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      leftPreview->cursorRect(QTextCursor(reverseLeftTarget)).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1
                          && !dialog.property("textManualAlignmentPending").toBool()
                          && status->text().contains(QString::fromUtf8("已手工对齐")),
                          "a reverse selection starting on the right should align to a left target");
    clearManualAlignmentsAction->trigger();
    app.processEvents();

    QTextBlock sameSideBlock = leftPreview->document()->findBlockByNumber(4);
    leftPreview->setFocus();
    leftPreview->setTextCursor(QTextCursor(sameSideBlock));
    alignWithAction->trigger();
    app.processEvents();
    QTest::mouseClick(leftPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      leftPreview->cursorRect(QTextCursor(sameSideBlock)).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && dialog.property("textManualAlignmentPending").toBool()
                         && status->text().contains(QString::fromUtf8("目标必须位于另一侧")),
                         "same-side manual alignment targets should be rejected in Chinese while keeping target mode active");
    QTextBlock validTargetBlock = rightPreview->document()->findBlockByNumber(7);
    rightPreview->setTextCursor(QTextCursor(validTargetBlock));
    rightPreview->centerCursor();
    app.processEvents();
    QTest::mouseClick(rightPreview->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rightPreview->cursorRect(QTextCursor(validTargetBlock)).center());
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 1,
                         "an opposite-side click should complete the pending manual alignment");
    beforeRows.clear();
    afterRows.clear();
    start->click();
    failures += !require(!beforeRows.isEmpty() && !afterRows.isEmpty()
                         && beforeRows.first() == 6 && afterRows.first() == 0,
                         "clearing for reload must notify while old rows are still accessible");
    app.processEvents();
    failures += !require(dialog.manualAlignmentCount() == 0
                         && !dialog.property("textManualAlignmentPending").toBool()
                         && !alignWithAction->isEnabled(),
                         "Reload should synchronously clear manual alignment rules before comparing");
    QEventLoop manualReloadLoop;
    QTimer manualReloadTimeout;
    manualReloadTimeout.setSingleShot(true);
    manualReloadTimeout.setInterval(5000);
    QObject::connect(&manualReloadTimeout, &QTimer::timeout,
                     &manualReloadLoop, &QEventLoop::quit);
    QTimer manualReloadPoll;
    manualReloadPoll.setInterval(20);
    QObject::connect(&manualReloadPoll, &QTimer::timeout, [&]() {
        if (table->model()->rowCount() == 6 && start->isEnabled()) {
            manualReloadLoop.quit();
        }
    });
    manualReloadTimeout.start();
    manualReloadPoll.start();
    manualReloadLoop.exec();
    failures += !require(start->isEnabled() && alignWithAction->isEnabled()
                         && dialog.manualAlignmentCount() == 0,
                         "manual alignment actions should return after Reload without restoring stale rules");
    filterDifferences->click();
    app.processEvents();
    dialog.resize(920, 680);
    app.processEvents();
    const QList<QToolButton*> officialToolbarOrder = {
        toolbarHome, toolbarSessions, filterAll, filterDifferences, filterSame,
        filterContext, filterMinor, advanced, toolbarCopy,
        previousDifference, nextDifference, toolbarSwap, start
    };
    bool toolbarOrderMatches = true;
    int previousToolbarX = -1;
    for (QToolButton* button : officialToolbarOrder) {
        const int x = button->mapTo(&dialog, QPoint(0, 0)).x();
        toolbarOrderMatches = toolbarOrderMatches && button->isVisible()
            && button->toolButtonStyle() == Qt::ToolButtonTextBesideIcon
            && button->height() >= 24 && button->height() <= 44
            && button->width() >= 28
            && !button->icon().isNull() && x > previousToolbarX;
        previousToolbarX = x;
    }
    failures += !require(toolbarOrderMatches
                          && filterMinor->isEnabled()
                          && filterMinor->isCheckable()
                          && encodingCapsule->isVisible()
                          && toolbarCopy->isEnabled()
                          && filterMinor->toolTip().contains(QString::fromUtf8("不重要差异"))
                          && encodingCapsule->text().contains(QStringLiteral("UTF-8"))
                          && toolbarCopy->toolTip().contains(QString::fromUtf8("3 行"))
                          && copyRightAction->isEnabled()
                          && copyLeftAction->isEnabled()
                          && nextDifferenceAction->isEnabled()
                          && previousDifferenceAction->isEnabled(),
                          "920px toolbar should follow the official visible order with real section copy actions");
    const QImage selectedFilterImage = filterDifferences->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int selectedFilterPixels = 0;
    for (int y = 0; y < selectedFilterImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            selectedFilterImage.constScanLine(y));
        for (int x = 0; x < selectedFilterImage.width(); ++x) {
            if (pixels[x] == qRgb(204, 232, 255)) ++selectedFilterPixels;
        }
    }
    failures += !require(selectedFilterPixels
                              > selectedFilterImage.width() * selectedFilterImage.height() / 4
                          && menuBar->styleSheet().contains(QStringLiteral("#ffffff"))
                          && menuBar->styleSheet().contains(QStringLiteral("#cce8ff")),
                         "text toolbar should use the measured light-blue Diffs selection and white menu bar");
    const QImage overviewImage = overview->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    int overviewRedTickPixels = 0;
    for (int y = 0; y < overviewImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            overviewImage.constScanLine(y));
        for (int x = 0; x < overviewImage.width(); ++x) {
            const QColor pixelColor(pixels[x]);
            if (pixelColor.red() >= 230
                && pixelColor.green() <= 160
                && pixelColor.blue() <= 160) {
                ++overviewRedTickPixels;
            }
        }
    }
    const qreal overviewDpr = overviewImage.devicePixelRatio();
    const int minimumOverviewRedPixels = qRound(50 * overviewDpr * overviewDpr);
    const int maximumOverviewRedPixels = qRound(350 * overviewDpr * overviewDpr);
    failures += !require(overview->differenceCount() == 6
                          && overview->selectedIndex() == 0
                          && overview->width() == 40
                          && overview->palette().color(QPalette::Base)
                              == QColor(240, 240, 240)
                          && overview->palette().color(QPalette::AlternateBase)
                              == QColor(252, 252, 252)
                          && overview->differenceColor() == QColor(239, 68, 68)
                          && overview->selectedDifferenceColor() == apptheme::accentColor(false)
                          && overview->currentMarkerVisible()
                          && overview->toolTip().contains(QString::fromUtf8("蓝色小三角"))
                          && overview->property("textOverviewLineBased").toBool()
                          && overview->property("textOverviewUnitCount").toULongLong()
                              == static_cast<qulonglong>(qMax(leftPreview->document()->blockCount(),
                                                              rightPreview->document()->blockCount()))
                          && overview->property("textOverviewUnitCount").toULongLong()
                              > static_cast<qulonglong>(overview->differenceCount())
                          && overviewRedTickPixels >= minimumOverviewRedPixels
                          && overviewRedTickPixels <= maximumOverviewRedPixels
                          && gutter->width() == 18
                         && gutter->property("textDifferenceRowCount").toInt() == 6
                         && gutter->property("textDifferenceSectionCount").toInt() == 2
                         && menuBar->height() + topArea->height() + 2 == 128
                         && detailArea->height() >= 50
                         && statusBar->height() == 26
                         && isInside(*statusBar, status)
                         && isInside(*statusBar, comparisonState)
                         && isInside(*statusBar, editMode)
                         && isInside(*statusBar, loadTime)
                         && status->geometry().right() < comparisonState->geometry().left()
                         && comparisonState->geometry().right() < editMode->geometry().left()
                         && editMode->geometry().right() < loadTime->geometry().left()
                         && qAbs(leftPane->width() - rightPane->width()) <= 2
                         && leftLineNumbers->isVisible() && rightLineNumbers->isVisible()
                         && copySectionLeftToRight->isVisible()
                         && copySectionRightToLeft->isVisible()
                         && copySectionLeftToRight->isEnabled()
                         && copySectionRightToLeft->isEnabled()
                         && isInside(*leftLineNumbers, copySectionLeftToRight)
                         && isInside(*rightLineNumbers, copySectionRightToLeft)
                         && copySectionLeftToRight->accessibleName()
                             == QString::fromUtf8("将当前差异段复制到右侧")
                         && copySectionRightToLeft->accessibleName()
                             == QString::fromUtf8("将当前差异段复制到左侧")
                         && copySectionLeftToRight->toolTip().contains(QString::fromUtf8("就地采纳"))
                         && leftPreview->document()->blockCount()
                             == rightPreview->document()->blockCount()
                         && leftLineDetail->geometry().width()
                             == rightLineDetail->geometry().width()
                         && leftLineDetail->geometry().width()
                             >= detailArea->contentsRect().width() - 12
                         && leftLineDetail->geometry().bottom()
                             < rightLineDetail->geometry().top()
                         && isInside(*detailArea, leftLineDetail)
                         && isInside(*detailArea, rightLineDetail)
                         && !position->isVisible()
                         && !detail->isVisible()
                         && leftLineDetail->text().startsWith(QString::fromUtf8("» "))
                         && rightLineDetail->text().startsWith(QString::fromUtf8("» "))
                         && !leftLineDetail->text().contains(QString::fromUtf8("A 行"))
                         && !rightLineDetail->text().contains(QString::fromUtf8("B 行"))
                         && leftLineDetail->text().contains(QStringLiteral("inserted"))
                         && rightLineDetail->text().contains(QString::fromUtf8("<缺失>"))
                         && leftRulerPosition->text() == QStringLiteral("2:1")
                         && rightRulerPosition->text() == QStringLiteral("-:-")
                         && !leftRulerFormat->text().isEmpty()
                         && leftRulerFormat->text() != QString::fromUtf8("默认文本")
                         && !rightRulerFormat->text().isEmpty()
                         && rightRulerFormat->text() != QString::fromUtf8("默认文本")
                         && leftRuler->height() == 18 && rightRuler->height() == 18,
                         "text workspace should expose the measured overview, aligned panes, gutter, line numbers, ruler and Beyond Compare style compact line details");
    const auto centeredIn = [](const QWidget* container, const QWidget* child) {
        const int childCenter = child->mapTo(const_cast<QWidget*>(container), QPoint(0, 0)).x()
            + child->width() / 2;
        return qAbs(childCenter - container->width() / 2) <= 2;
    };
    failures += !require(centeredIn(leftRuler, leftRulerFormat)
                         && centeredIn(rightRuler, rightRulerFormat),
                         "ruler format labels should stay centered like the Beyond Compare line detail ruler");
    nextDifference->click();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 4 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("15:1"),
                         "Next Section should jump to the first row of the next continuous difference section");
    previousDifference->click();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 1 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("2:1"),
                         "Previous Section should return to the first row of the previous continuous difference section");
    nextDifferenceAction->trigger();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 2 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("3:1"),
                         "Next Difference should step within the current continuous section instead of skipping to the next section");
    previousDifferenceAction->trigger();
    app.processEvents();
    failures += !require(position->text().contains(QString::fromUtf8("差异 1 / 6"))
                         && leftRulerPosition->text() == QStringLiteral("2:1"),
                         "Previous Difference should step back to the previous retained difference row");
    const bool darkPreview = leftPreview->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor keywordColor = TextSyntaxHighlighter::keywordColor(darkPreview);
    const QColor commentColor = TextSyntaxHighlighter::commentColor(darkPreview);
    const bool keywordMatches = hasFormattedText(leftPreview, QStringLiteral("procedure"),
                                                  keywordColor, QFont::Bold);
    if (!keywordMatches) {
        std::cerr << "syntax preview base=" << qPrintable(leftPreview->palette().color(QPalette::Base).name())
                  << " app base=" << qPrintable(app.palette().color(QPalette::Base).name())
                  << " document parent=" << leftPreview->document()->parent()->metaObject()->className()
                  << " hasDarkKeyword=" << hasFormattedText(leftPreview, QStringLiteral("procedure"),
                                                              TextSyntaxHighlighter::keywordColor(true), QFont::Bold) << std::endl;
    }
    failures += !require(hasFormattedText(leftPreview, QStringLiteral("// tracks"),
                                          commentColor)
                         && hasFormattedText(rightPreview, QStringLiteral("// tracks"),
                                             commentColor)
                         && keywordMatches,
                         "Syntax Highlighting should color source comments and bold Pascal keywords");
    syntaxHighlightingAction->setChecked(false);
    app.processEvents();
    failures += !require(!leftSyntaxHighlighter->property(
                              "syntaxHighlightingEnabled").toBool()
                         && !rightSyntaxHighlighter->property(
                              "syntaxHighlightingEnabled").toBool()
                         && !hasFormattedText(leftPreview, QStringLiteral("// tracks"),
                                              commentColor),
                         "turning off Syntax Highlighting should remove lexical colors");
    syntaxHighlightingAction->setChecked(true);
    app.processEvents();
    failures += !require(leftSyntaxHighlighter->property(
                             "syntaxHighlightingEnabled").toBool()
                         && rightSyntaxHighlighter->property(
                             "syntaxHighlightingEnabled").toBool()
                         && hasFormattedText(leftPreview, QStringLiteral("// tracks"),
                                             commentColor),
                         "turning Syntax Highlighting back on should restore lexical colors");
    QToolButton* gutterCopyRight = gutter->findChild<QToolButton*>(
        QStringLiteral("textGutterCopyRight"));
    QToolButton* gutterCopyLeft = gutter->findChild<QToolButton*>(
        QStringLiteral("textGutterCopyLeft"));
    failures += !require(gutter->width() >= 16 && gutter->width() <= 24
                         && gutterCopyRight == nullptr && gutterCopyLeft == nullptr,
                         "center diff ribbon gutter should be 16-24px wide without duplicate hover copy buttons");
    failures += !require(copyArrowCount(dialog,
                                               QStringLiteral("textCopySectionLeftToRight")) == 2
                         && copyArrowCount(dialog,
                                                  QStringLiteral("textCopySectionRightToLeft")) == 2,
                         "all visible difference sections should expose real gutter copy arrows");
    hexDetailsAction->setChecked(true);
    app.processEvents();
    failures += !require(hexDetailsAction->isChecked()
                         && leftLineDetail->text().contains(QStringLiteral("69 6E 73 65 72 74 65 64"))
                         && leftLineDetail->text().contains(QStringLiteral("UTF-8"))
                         && rightLineDetail->text().contains(QString::fromUtf8("<缺失>")),
                         "hex details should show bounded UTF-8 bytes and preserve missing-side semantics");
    hexDetailsAction->setChecked(false);
    app.processEvents();
    failures += !require(leftLineDetail->text().contains(QStringLiteral("inserted"))
                         && !leftLineDetail->text().contains(QStringLiteral("UTF-8")),
                         "disabling hex details should restore the current text line");
    hexDetailsAction->setChecked(true);
    alignmentDetailsAction->setChecked(true);
    app.processEvents();
    failures += !require(alignmentDetailsAction->isChecked()
                         && !hexDetailsAction->isChecked()
                         && leftLineDetail->text().contains(QString::fromUtf8("对齐"))
                         && rightLineDetail->text().contains(QString::fromUtf8("<缺失>"))
                         && leftLineDetail->toolTip().contains(QString::fromUtf8("· 表示")),
                         "alignment details should be exclusive with hex and preserve missing-side semantics");
    alignmentDetailsAction->setChecked(false);
    app.processEvents();
    const QString textCaptureDir = qEnvironmentVariable("TEXT_INLINE_CAPTURE_DIR");
    const QString captureSuffix = qEnvironmentVariable("TEXT_UI_CAPTURE_SUFFIX", "100");
    const int expectedCaptureWidth = qEnvironmentVariableIntValue(
        "TEXT_UI_EXPECTED_WIDTH");
    const int expectedCaptureHeight = qEnvironmentVariableIntValue(
        "TEXT_UI_EXPECTED_HEIGHT");
    const bool captureWindowFrame = windowFrameCaptureMode;
    const auto saveParityCapture = [&](QWidget& widget, const QString& stem) {
        if (captureWindowFrame && expectedCaptureWidth > 0
            && expectedCaptureHeight > 0) {
#ifdef Q_OS_WIN
            const HWND window = reinterpret_cast<HWND>(widget.winId());
            for (int attempt = 0; attempt < 2; ++attempt) {
                const QRect visibleFrame = visibleWindowFrame(widget);
                RECT windowBounds = {};
                if (!visibleFrame.isValid()
                    || !GetWindowRect(window, &windowBounds)) {
                    break;
                }
                const int width = windowBounds.right - windowBounds.left
                    + expectedCaptureWidth - visibleFrame.width();
                const int height = windowBounds.bottom - windowBounds.top
                    + expectedCaptureHeight - visibleFrame.height();
                if (visibleFrame.size()
                    == QSize(expectedCaptureWidth, expectedCaptureHeight)) {
                    break;
                }
                SetWindowPos(window, nullptr, 0, 0, width, height,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                app.processEvents();
            }
#else
            const qreal ratio = widget.devicePixelRatioF();
            const QSize sizeDelta(
                qRound((expectedCaptureWidth - widget.frameGeometry().width())
                       / ratio),
                qRound((expectedCaptureHeight - widget.frameGeometry().height())
                       / ratio));
            if (!sizeDelta.isNull()) {
                widget.resize(widget.size() + sizeDelta);
                app.processEvents();
            }
#endif
        }
        QPixmap capture;
        if (captureWindowFrame && widget.screen()) {
            widget.raise();
            widget.activateWindow();
            app.processEvents();
#ifdef Q_OS_WIN
            capture = grabWindowFrame(widget);
#else
            const QRect frame = widget.frameGeometry();
            capture = widget.screen()->grabWindow(0, frame.x(), frame.y(),
                                                   frame.width(), frame.height());
#endif
        } else {
            capture = widget.grab();
        }
        if (captureWindowFrame
            && stem == QStringLiteral("V3.34_TEXT_COMPARE")) {
            std::cout << "Capture geometry: widget=" << widget.width() << 'x'
                      << widget.height() << ", dpr=" << widget.devicePixelRatioF()
                      << ", mode="
                      << overflow->parentWidget()->property("responsiveMode")
                             .toString().toStdString()
                      << std::endl;
        }
        if ((expectedCaptureWidth > 0 && capture.width() != expectedCaptureWidth)
            || (expectedCaptureHeight > 0 && capture.height() != expectedCaptureHeight)) {
            std::cerr << "Capture size mismatch: expected " << expectedCaptureWidth
                      << 'x' << expectedCaptureHeight << ", got " << capture.width()
                      << 'x' << capture.height() << std::endl;
            return false;
        }
        if (captureWindowFrame
            && qEnvironmentVariableIsSet("TEXT_UI_CAPTURE_LIGHT")) {
            const QImage image = capture.toImage();
            bool hasLightPixel = false;
            for (int y = 0; y < image.height() && !hasLightPixel; y += 8) {
                const QRgb* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                for (int x = 0; x < image.width(); x += 8) {
                    if (qRed(row[x]) > 64 || qGreen(row[x]) > 64
                        || qBlue(row[x]) > 64) {
                        hasLightPixel = true;
                        break;
                    }
                }
            }
            if (!hasLightPixel) {
                std::cerr << "Capture content mismatch: light window is blank"
                          << std::endl;
                return false;
            }
        }
        return capture.save(textCaptureDir + QLatin1Char('/') + stem
                            + QLatin1Char('_') + captureSuffix + QStringLiteral(".png"));
    };
    app.processEvents();
    const int differenceLeftVisible = visibleBlockCount(leftPreview);
    const int differenceRightVisible = visibleBlockCount(rightPreview);
    const int leftFoldCount = foldedPlaceholderCount(leftPreview);
    const int rightFoldCount = foldedPlaceholderCount(rightPreview);
    failures += !require(filterDifferences->isChecked()
                          && differenceLeftVisible == 6
                          && differenceRightVisible == 6
                          && leftFoldCount > 0 && leftFoldCount == rightFoldCount,
                          "differences filter should show aligned differences and filtered-line summaries");
    const QImage filteredSummaryImage = leftPreview->viewport()->grab().toImage().convertToFormat(
        QImage::Format_ARGB32);
    const bool darkFold = leftPreview->palette().color(QPalette::Base).lightnessF() < 0.5;
    const apptheme::Tokens foldTk = apptheme::tokens(darkFold);
    int filteredBackgroundPixels = 0;
    int filteredPillPixels = 0;
    for (int y = 0; y < filteredSummaryImage.height(); ++y) {
        const QRgb* pixels = reinterpret_cast<const QRgb*>(
            filteredSummaryImage.constScanLine(y));
        for (int x = 0; x < filteredSummaryImage.width(); ++x) {
            if (pixels[x] == foldTk.sunken.rgb()) ++filteredBackgroundPixels;
            if (pixels[x] == foldTk.elevated.rgb()) ++filteredPillPixels;
        }
    }
    if (!captureWindowFrame) {
        if (filteredBackgroundPixels <= 500 || filteredPillPixels <= 100) {
            std::cerr << "filtered summary pixels: background=" << filteredBackgroundPixels
                      << " pill=" << filteredPillPixels << std::endl;
        }
        failures += !require(filteredBackgroundPixels > 500
                              && filteredPillPixels > 100,
                              "filtered-line summaries should render modern Fluent 2 fold strip and pill");
    }
    if (!textCaptureDir.isEmpty()) {
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_FILTERED_LINES")),
                             "V3.34 filtered-line screenshot should be saved");
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_COMPARE")),
                             "V3.34 text comparison screenshot should be saved in the differences-first state");
        toolbarAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_TOOLBAR_HIDDEN")),
                             "V3.34 hidden Toolbar screenshot should be saved");
        toolbarAction->setChecked(true);
        app.processEvents();
        lineNumbersAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_LINE_NUMBERS_HIDDEN")),
                             "V3.34 hidden Line Numbers screenshot should be saved");
        lineNumbersAction->setChecked(true);
        app.processEvents();
        visibleWhitespaceAction->setChecked(true);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_VISIBLE_WHITESPACE")),
                             "V3.34 Visible Whitespace screenshot should be saved");
        visibleWhitespaceAction->setChecked(false);
        app.processEvents();
        syntaxHighlightingAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_SYNTAX_HIGHLIGHTING_OFF")),
                             "V3.34 Syntax Highlighting off screenshot should be saved");
        syntaxHighlightingAction->setChecked(true);
        app.processEvents();
        wordWrapAction->setChecked(true);
        app.processEvents();
        const auto wrappedLineCount = [](QPlainTextEdit* preview,
                                         const QString& needle) {
            for (QTextBlock block = preview->document()->firstBlock();
                 block.isValid(); block = block.next()) {
                if (block.text().contains(needle) && block.layout()) {
                    return block.layout()->lineCount();
                }
            }
            return 0;
        };
        failures += !require(
            wrappedLineCount(leftPreview, QStringLiteral("FVisibleSectionCount")) > 1
                && wrappedLineCount(rightPreview,
                                    QStringLiteral("FDisplaySectionCount")) > 1,
            "Word Wrap should split the long visible difference on both text panes");
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_WORD_WRAP")),
                             "V3.34 Word Wrap screenshot should be saved");
        wordWrapAction->setChecked(false);
        app.processEvents();
        thumbnailAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_THUMBNAIL_HIDDEN")),
                             "V3.34 hidden Thumbnail screenshot should be saved");
        thumbnailAction->setChecked(true);
        app.processEvents();
        fileInfoAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_FILE_INFO_HIDDEN")),
                             "V3.34 hidden File Info screenshot should be saved");
        fileInfoAction->setChecked(true);
        app.processEvents();
        textDetailsAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_DETAILS_HIDDEN")),
                             "V3.34 hidden Text Details screenshot should be saved");
        textDetailsAction->setChecked(true);
        app.processEvents();
        rulerAction->setChecked(false);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 dialog, QStringLiteral("V3.34_TEXT_RULER_HIDDEN")),
                             "V3.34 hidden Ruler screenshot should be saved");
        rulerAction->setChecked(true);
        app.processEvents();
    }
    const QPoint foldedPoint = firstFoldPoint(leftPreview);
    if (foldedPoint.x() >= 0) {
        QTest::mouseClick(leftPreview->viewport(), Qt::LeftButton,
                          Qt::NoModifier, foldedPoint);
        app.processEvents();
    }
    failures += !require(foldedPoint.x() >= 0
                          && visibleBlockCount(leftPreview) > differenceLeftVisible
                          && visibleBlockCount(rightPreview) > differenceRightVisible
                          && visibleBlockCount(leftPreview)
                              == visibleBlockCount(rightPreview)
                          && foldedPlaceholderCount(leftPreview) == leftFoldCount - 1
                          && foldedPlaceholderCount(rightPreview) == rightFoldCount - 1,
                          "clicking a filtered-line summary should expand the same run on both sides");
    filterDifferences->click();
    app.processEvents();
    filterSame->click();
    app.processEvents();
    const int sameLeftVisible = visibleBlockCount(leftPreview);
    const int sameRightVisible = visibleBlockCount(rightPreview);
    failures += !require(filterSame->isChecked()
                         && sameLeftVisible == sameRightVisible
                         && sameLeftVisible > 20,
                         "same filter should hide the aligned difference row while preserving dense matching text");
    filterContext->click();
    app.processEvents();
    const int contextLeftVisible = visibleBlockCount(leftPreview);
    const int contextRightVisible = visibleBlockCount(rightPreview);
    failures += !require(filterContext->isChecked()
                         && contextLeftVisible == contextRightVisible
                         && contextLeftVisible >= 4
                         && contextLeftVisible < sameLeftVisible,
                         "context filter should restore only the nearby lines around the difference");
    filterAll->click();
    app.processEvents();
    failures += !require(filterAll->isChecked()
                         && mainContent->height() > detailArea->height()
                         && detailArea->height() > statusBar->height(),
                         "all filter and content-first vertical hierarchy should remain explicit");
    failures += !require(previousDifference->isEnabled() && nextDifference->isEnabled(),
                         "main text workspace should expose direct difference navigation");
    failures += !require(!table->isVisible() && differenceList->isEnabled(),
                         "difference list should stay hidden until the user requests it");
    differenceList->click();
    app.processEvents();
    failures += !require(table->isVisible(),
                         "the user should be able to reveal the difference list on demand");
    failures += !require(exportButton->isEnabled(),
                         "text report export should enable after comparison completes");
    failures += !require(editButton->isEnabled(),
                         "bounded two-pane editor should enable when comparison is idle");
    failures += !require(table->model()->index(0, 0).data().toString() == QString::fromUtf8("仅左侧")
                         && table->model()->index(0, 1).data().toString() == QStringLiteral("2")
                         && table->model()->index(0, 3).data().toString() == QStringLiteral("0x6"),
                         "dialog should render the inserted line and byte offset");
    failures += !require(comparisonState->text() == QString::fromUtf8("差异")
                         && status->toolTip().contains(QString::fromUtf8("左右文本存在差异"))
                         && status->accessibleDescription() == status->toolTip(),
                         "bookmark feedback should preserve the full comparison conclusion metadata");
    failures += !require(!detail->isVisible()
                         && detail->text() == QString::fromUtf8("当前差异详情：整行仅左侧存在")
                         && detail->toolTip() == detail->text(),
                         "current difference detail should keep a hidden explanation for a one-sided line without occupying the line-details panel");

    bool opened = false;
    quint64 openedA = 0;
    quint64 openedB = 0;
    QObject::connect(&dialog, &TextCompareDialog::openOffsetsRequested,
                     [&](const QString& left, const QString& right,
                         quint64 offsetA, quint64 offsetB) {
        opened = left == leftPath && right == rightPath;
        openedA = offsetA;
        openedB = offsetB;
    });
    QMetaObject::invokeMethod(&dialog,
                              "openSelectedOffset",
                              Qt::DirectConnection,
                              Q_ARG(int, 0),
                              Q_ARG(int, 0));
    failures += !require(opened && openedA == 6 && openedB == 6,
                         "double-click handler should hand byte offsets to the main window");

    const QString sectionLeftPath = directory.filePath(QStringLiteral("section-left.txt"));
    const QString sectionRightPath = directory.filePath(QStringLiteral("section-right.txt"));
    failures += !require(
        writeFile(sectionLeftPath,
                  QByteArray("same\nleft-one\nleft-two\nsame\nleft-last\n"))
            && writeFile(sectionRightPath,
                         QByteArray("same\nright-one\nright-two\nsame\nright-last\n")),
        "section copy fixtures should be written");
    TextCompareDialog sectionDialog(sectionLeftPath, sectionRightPath);
    sectionDialog.setWindowTitle(QStringLiteral("V3.34 差异段复制验证"));
    sectionDialog.resize(920, 680);
    sectionDialog.show();
    app.processEvents();
    QToolButton* sectionStart = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    QTableView* sectionTable = sectionDialog.findChild<QTableView*>(
        QStringLiteral("textResults"));
    QToolButton* sectionCopyRight = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionLeftToRight"));
    QToolButton* sectionToolbarCopy = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarCopy"));
    QAction* sectionHexDetails = sectionDialog.findChild<QAction*>(
        QStringLiteral("textHexDetailsAction"));
    QAction* sectionAlignmentDetails = sectionDialog.findChild<QAction*>(
        QStringLiteral("textAlignmentDetailsAction"));
    QLabel* sectionLeftLineDetail = sectionDialog.findChild<QLabel*>(
        QStringLiteral("textLeftLineDetail"));
    QLabel* sectionRightLineDetail = sectionDialog.findChild<QLabel*>(
        QStringLiteral("textRightLineDetail"));
    QLabel* sectionStatus = sectionDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    if (sectionStart) sectionStart->click();
    QEventLoop sectionLoop;
    QTimer sectionTimeout;
    sectionTimeout.setSingleShot(true);
    sectionTimeout.setInterval(5000);
    QTimer sectionPoll;
    sectionPoll.setInterval(20);
    QObject::connect(&sectionTimeout, &QTimer::timeout,
                     &sectionLoop, &QEventLoop::quit);
    QObject::connect(&sectionPoll, &QTimer::timeout, [&]() {
        if (sectionTable && sectionTable->model()->rowCount() == 3
            && sectionStart && sectionStart->isEnabled()) {
            sectionLoop.quit();
        }
    });
    sectionTimeout.start();
    sectionPoll.start();
    sectionLoop.exec();
    failures += !require(sectionTable && sectionTable->model()->rowCount() == 3
                         && sectionCopyRight && sectionCopyRight->isVisible()
                         && sectionCopyRight->isEnabled()
                         && sectionToolbarCopy && sectionToolbarCopy->isEnabled()
                         && sectionHexDetails && !sectionHexDetails->isChecked()
                         && sectionAlignmentDetails && !sectionAlignmentDetails->isChecked()
                         && sectionToolbarCopy->toolTip().contains(QString::fromUtf8("2 行")),
                         "two adjacent differences should form one copyable section");
    sectionAlignmentDetails->setChecked(true);
    app.processEvents();
    failures += !require(sectionLeftLineDetail && sectionRightLineDetail
                         && sectionLeftLineDetail->text().contains(QString::fromUtf8("对齐"))
                         && sectionRightLineDetail->text().contains(QString::fromUtf8("对齐"))
                         && (sectionLeftLineDetail->text().contains(QChar(0x00B7))
                             || sectionRightLineDetail->text().contains(QChar(0x00B7))),
                         "alignment details should expose real character gaps for the current modified line");
    sectionAlignmentDetails->setChecked(false);
    app.processEvents();
    if (!textCaptureDir.isEmpty()) {
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_SECTION_COPY")),
                             "V3.34 section copy screenshot should be saved");
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_STACKED_DETAILS")),
                             "V3.34 stacked full-width details screenshot should be saved");
        sectionHexDetails->setChecked(true);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_HEX_DETAILS")),
                             "V3.34 read-only hex details screenshot should be saved");
        sectionHexDetails->setChecked(false);
        app.processEvents();
        sectionAlignmentDetails->setChecked(true);
        app.processEvents();
        failures += !require(saveParityCapture(
                                 sectionDialog, QStringLiteral("V3.34_TEXT_ALIGNMENT_DETAILS")),
                             "V3.34 bounded character alignment screenshot should be saved");
        sectionAlignmentDetails->setChecked(false);
        app.processEvents();
    }
    const int holdMilliseconds = qEnvironmentVariableIntValue("TEXT_UI_HOLD_MS");
    if (holdMilliseconds > 0) QTest::qWait(holdMilliseconds);
    if (sectionCopyRight) sectionCopyRight->click();
    app.processEvents();
    QPlainTextEdit* sectionRightPreview = sectionDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textRightPreview"));
    QToolButton* sectionSaveRight = sectionDialog.findChild<QToolButton*>(
        QStringLiteral("textRightPathSavePlaceholder"));
    const QString adoptedSection = QStringLiteral(
        "same\nleft-one\nleft-two\nsame\nright-last\n");
    failures += !require(sectionDialog.property("textInlineEditing").toBool()
                         && sectionRightPreview
                         && sectionRightPreview->toPlainText() == adoptedSection,
                         "one arrow action should adopt the adjacent two-line section inline without spawning a legacy popup");
    if (sectionSaveRight) sectionSaveRight->click();
    app.processEvents();
    failures += !require(readFile(sectionRightPath) == adoptedSection.toUtf8()
                         && !sectionDialog.hasUnsavedChanges()
                         && sectionTable->model()->rowCount() == 1
                         && sectionStatus
                         && sectionToolbarCopy->isEnabled(),
                         "saving the inline adopted section should update the file and keep live diff in sync");

    const QString limitedLeftPath = directory.filePath(QStringLiteral("limited-left.txt"));
    const QString limitedRightPath = directory.filePath(QStringLiteral("limited-right.txt"));
    failures += !require(writeFile(limitedLeftPath, QByteArray("left-1\nleft-2\n"))
                         && writeFile(limitedRightPath, QByteArray("right-1\nright-2\n")),
                         "limited result fixtures should be written");
    TextCompareDialog limitedDialog(limitedLeftPath, limitedRightPath);
    limitedDialog.resize(920, 680);
    limitedDialog.show();
    app.processEvents();
    QToolButton* limitedAdvanced = limitedDialog.findChild<QToolButton*>(
        QStringLiteral("textAdvancedToggle"));
    QSpinBox* limitedMaximum = limitedDialog.findChild<QSpinBox*>(
        QStringLiteral("textMaxDifferences"));
    QCheckBox* limitedStop = limitedDialog.findChild<QCheckBox*>(
        QStringLiteral("textStopAtMaxDifferences"));
    QToolButton* limitedStart = limitedDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    QTableView* limitedTable = limitedDialog.findChild<QTableView*>(
        QStringLiteral("textResults"));
    QToolButton* limitedArrow = limitedDialog.findChild<QToolButton*>(
        QStringLiteral("textCopySectionLeftToRight"));
    QToolButton* limitedCopy = limitedDialog.findChild<QToolButton*>(
        QStringLiteral("textToolbarCopy"));
    if (limitedAdvanced) limitedAdvanced->click();
    if (limitedMaximum) limitedMaximum->setValue(1);
    if (limitedStop) limitedStop->setChecked(true);
    if (limitedStart) limitedStart->click();
    QEventLoop limitedLoop;
    QTimer limitedTimeout;
    limitedTimeout.setSingleShot(true);
    limitedTimeout.setInterval(5000);
    QTimer limitedPoll;
    limitedPoll.setInterval(20);
    QObject::connect(&limitedTimeout, &QTimer::timeout,
                     &limitedLoop, &QEventLoop::quit);
    QObject::connect(&limitedPoll, &QTimer::timeout, [&]() {
        if (limitedTable && limitedTable->model()->rowCount() == 1
            && limitedStart && limitedStart->isEnabled()) {
            limitedLoop.quit();
        }
    });
    limitedTimeout.start();
    limitedPoll.start();
    limitedLoop.exec();
    failures += !require(limitedArrow && limitedArrow->isVisible()
                         && !limitedArrow->isEnabled()
                         && limitedCopy && !limitedCopy->isEnabled()
                         && limitedCopy->toolTip().contains(QString::fromUtf8("部分差异")),
                         "partial retained results should expose but disable unsafe section copying");

    const QString inlineLeftPath = directory.filePath(QStringLiteral("inline-left.xml"));
    const QString inlineRightPath = directory.filePath(QStringLiteral("inline-right.xml"));
    QString inlineLeftText;
    QString inlineRightText;
    for (int line = 1; line <= 200; ++line) {
        if (line == 100) {
            const QString prefix = QString(2000, QLatin1Char('x'));
            inlineLeftText += prefix + QString::fromUtf8("<项目  id=\"10\">相同内容</项目>\n");
            inlineRightText += prefix + QString::fromUtf8("<项目 id=\"11\">相同内容</项目>\n");
        } else {
            inlineLeftText += QStringLiteral("same line %1\n").arg(line);
            inlineRightText += QStringLiteral("same line %1\n").arg(line);
        }
    }
    failures += !require(writeFile(inlineLeftPath, inlineLeftText.toUtf8())
                         && writeFile(inlineRightPath, inlineRightText.toUtf8()),
                         "long Chinese XML fixtures should be written");
    TextCompareDialog inlineDialog(inlineLeftPath, inlineRightPath);
    inlineDialog.resize(760, 480);
    QPalette darkPalette = inlineDialog.palette();
    darkPalette.setColor(QPalette::Base, QColor(32, 32, 32));
    darkPalette.setColor(QPalette::Text, Qt::white);
    inlineDialog.setPalette(darkPalette);
    inlineDialog.show();
    app.processEvents();
    QCheckBox* inlineIgnoreWhitespace = inlineDialog.findChild<QCheckBox*>(
        QStringLiteral("textIgnoreWhitespace"));
    QToolButton* inlineStart = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textStartButton"));
    QToolButton* inlineFilterAll = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textFilterAll"));
    QPlainTextEdit* inlineLeftPreview = inlineDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textLeftPreview"));
    QPlainTextEdit* inlineRightPreview = inlineDialog.findChild<QPlainTextEdit*>(
        QStringLiteral("textRightPreview"));
    QTableView* inlineTable = inlineDialog.findChild<QTableView*>(
        QStringLiteral("textResults"));
    QLabel* inlineDetail = inlineDialog.findChild<QLabel*>(
        QStringLiteral("textDifferenceDetail"));
    QAction* inlineHexDetails = inlineDialog.findChild<QAction*>(
        QStringLiteral("textHexDetailsAction"));
    QLabel* inlineLeftLineDetail = inlineDialog.findChild<QLabel*>(
        QStringLiteral("textLeftLineDetail"));
    QPushButton* inlineEditModeButton = inlineDialog.findChild<QPushButton*>(
        QStringLiteral("textEditButton"));
    QToolButton* inlineLeftSave = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textLeftPathSavePlaceholder"));
    QToolButton* inlineRightSave = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textRightPathSavePlaceholder"));
    QToolButton* inlineNextDifference = inlineDialog.findChild<QToolButton*>(
        QStringLiteral("textNextDifference"));
    QLabel* inlineStatus = inlineDialog.findChild<QLabel*>(QStringLiteral("textStatus"));
    QLabel* inlineEditMode = inlineDialog.findChild<QLabel*>(QStringLiteral("textEditMode"));
    if (inlineIgnoreWhitespace) inlineIgnoreWhitespace->setChecked(true);
    if (inlineStart) inlineStart->click();
    timeout.start();
    poll.stop();
    QEventLoop inlineLoop;
    QTimer inlinePoll;
    inlinePoll.setInterval(20);
    QObject::connect(&timeout, &QTimer::timeout, &inlineLoop, &QEventLoop::quit);
    QObject::connect(&inlinePoll, &QTimer::timeout, [&]() {
        if (inlineTable && inlineTable->model()->rowCount() == 1
            && inlineStart && inlineStart->isEnabled()) {
            inlineLoop.quit();
        }
    });
    inlinePoll.start();
    inlineLoop.exec();

    const bool darkInlinePalette = qApp->palette().color(QPalette::Base).lightnessF() < 0.5;
    const QColor expectedInlineBg = darkInlinePalette
        ? apptheme::diffColor(apptheme::DiffColorRole::Different, true)
        : QColor(254, 202, 202);
    const QColor expectedInlineFg = darkInlinePalette ? QColor(255, 138, 138) : QColor(185, 28, 28);
    bool leftCharacterHighlight = false;
    bool rightCharacterHighlight = false;
    if (inlineLeftPreview && inlineRightPreview) {
        for (const QTextEdit::ExtraSelection& selection : inlineLeftPreview->extraSelections()) {
            leftCharacterHighlight = leftCharacterHighlight
                || (selection.cursor.selectedText() == QStringLiteral("0")
                    && selection.format.background().color() == expectedInlineBg
                    && selection.format.foreground().color() == expectedInlineFg);
        }
        for (const QTextEdit::ExtraSelection& selection : inlineRightPreview->extraSelections()) {
            rightCharacterHighlight = rightCharacterHighlight
                || (selection.cursor.selectedText() == QStringLiteral("1")
                    && selection.format.background().color() == expectedInlineBg
                    && selection.format.foreground().color() == expectedInlineFg);
        }
    }
    failures += !require(inlineTable && inlineTable->model()->rowCount() == 1
                          && leftCharacterHighlight && rightCharacterHighlight
                          && inlineDetail && !inlineDetail->isVisible()
                          && inlineDetail->text().contains(QString::fromUtf8("当前行内差异：1 段"))
                          && inlineDetail->text().contains(QString::fromUtf8("A 列"))
                          && inlineDetail->text().contains(QString::fromUtf8("B 列"))
                          && inlineLeftPreview->horizontalScrollBar()->value() > 0
                          && inlineRightPreview->horizontalScrollBar()->value() > 0,
                         "dark Chinese XML preview should reveal the changed character and bounded detail");
    if (inlineHexDetails) inlineHexDetails->setChecked(true);
    app.processEvents();
    failures += !require(inlineHexDetails && inlineHexDetails->isChecked()
                         && inlineLeftLineDetail
                         && inlineLeftLineDetail->text().contains(QStringLiteral("78 78 78"))
                         && inlineLeftLineDetail->text().contains(QString::fromUtf8("另有"))
                         && inlineLeftLineDetail->text().size() < 240,
                         "hex details should cap long retained lines instead of expanding with input length");

    if (!textCaptureDir.isEmpty()) {
        failures += !require(inlineDialog.grab().save(
                                 textCaptureDir + QStringLiteral("/V3.34_TEXT_INLINE_DIFF.png")),
                             "inline difference screenshot should be saved");
    }

    if (inlineFilterAll) inlineFilterAll->click();
    app.processEvents();
    if (inlineLeftPreview && inlineRightPreview) {
        QScrollBar* leftHorizontal = inlineLeftPreview->horizontalScrollBar();
        QScrollBar* rightHorizontal = inlineRightPreview->horizontalScrollBar();
        QScrollBar* leftVertical = inlineLeftPreview->verticalScrollBar();
        QScrollBar* rightVertical = inlineRightPreview->verticalScrollBar();
        leftHorizontal->setValue(leftHorizontal->maximum() / 3);
        leftVertical->setValue(leftVertical->maximum() / 4);
        app.processEvents();
        const bool leftDrivesRight = leftHorizontal->maximum() > 0
            && leftVertical->maximum() > 0
            && rightHorizontal->value() == qMin(leftHorizontal->value(), rightHorizontal->maximum())
            && qAbs(rightVertical->value() * leftVertical->maximum()
                    - leftVertical->value() * rightVertical->maximum())
                <= qMax(1, leftVertical->maximum());
        rightHorizontal->setValue(rightHorizontal->maximum() * 2 / 3);
        rightVertical->setValue(rightVertical->maximum() * 3 / 4);
        app.processEvents();
        const bool rightDrivesLeft =
            leftHorizontal->value() == qMin(rightHorizontal->value(), leftHorizontal->maximum())
            && qAbs(leftVertical->value() * rightVertical->maximum()
                    - rightVertical->value() * leftVertical->maximum())
                <= qMax(1, rightVertical->maximum());
        failures += !require(inlineFilterAll && inlineFilterAll->isChecked()
                             && leftDrivesRight && rightDrivesLeft,
                             "both text panes should synchronize horizontal and vertical scrolling");
    }

    if (inlineEditModeButton) inlineEditModeButton->click();
    app.processEvents();
    failures += !require(inlineEditModeButton
                         && inlineDialog.property("textInlineEditing").toBool()
                         && inlineLeftPreview && !inlineLeftPreview->isReadOnly()
                         && inlineRightPreview && !inlineRightPreview->isReadOnly()
                         && inlineLeftPreview->toPlainText() == inlineLeftText
                         && inlineRightPreview->toPlainText() == inlineRightText
                         && inlineFilterAll && inlineFilterAll->isChecked()
                         && inlineFilterAll->isEnabled()
                         && inlineLeftSave && !inlineLeftSave->isEnabled()
                         && inlineRightSave && !inlineRightSave->isEnabled()
                         && inlineEditMode
                         && inlineEditMode->text().contains(QString::fromUtf8("编辑")),
                         "main text panes should switch from aligned read-only preview to raw editable files");

    const QString inlineAddedText = QString::fromUtf8("主窗格未保存修改");
    if (inlineLeftPreview) {
        inlineLeftPreview->moveCursor(QTextCursor::End);
        inlineLeftPreview->insertPlainText(inlineAddedText);
    }
    app.processEvents();
    const texttask::TextSessionState dirtySnapshot = inlineDialog.sessionState();
    failures += !require(inlineLeftSave && inlineLeftSave->isEnabled()
                         && inlineRightSave && !inlineRightSave->isEnabled()
                         && inlineNextDifference && !inlineNextDifference->isEnabled()
                         && dirtySnapshot.dirty
                         && inlineStatus
                         && inlineStatus->text().contains(QString::fromUtf8("旧差异导航已失效"))
                         && inlineEditMode->text().contains(QString::fromUtf8("左未保存")),
                         "typing in the main pane should immediately invalidate navigation and expose side-specific dirty state");

    QEventLoop inlineRecompareLoop;
    QTimer inlineRecompareTimeout;
    inlineRecompareTimeout.setSingleShot(true);
    inlineRecompareTimeout.setInterval(3000);
    QTimer inlineRecomparePoll;
    inlineRecomparePoll.setInterval(20);
    QObject::connect(&inlineRecompareTimeout, &QTimer::timeout,
                     &inlineRecompareLoop, &QEventLoop::quit);
    QObject::connect(&inlineRecomparePoll, &QTimer::timeout, [&]() {
        if (inlineStatus
            && inlineStatus->text().contains(QString::fromUtf8("动态重比较完成"))) {
            inlineRecompareLoop.quit();
        }
    });
    inlineRecompareTimeout.start();
    inlineRecomparePoll.start();
    inlineRecompareLoop.exec();
    failures += !require(inlineStatus
                         && inlineStatus->text().contains(QString::fromUtf8("动态重比较完成"))
                         && inlineNextDifference && inlineNextDifference->isEnabled(),
                         "main-pane debounce should rebuild differences from current unsaved content");

#ifdef Q_OS_WIN
    const QByteArray beforeSave = readFile(inlineLeftPath);
    const HANDLE saveLock = CreateFileW(
        reinterpret_cast<LPCWSTR>(inlineLeftPath.utf16()), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (!require(saveLock != INVALID_HANDLE_VALUE && inlineLeftSave && inlineLeftPreview,
                 "the save retry fixture requires a shared reader and an edited page")) {
        if (saveLock != INVALID_HANDLE_VALUE) CloseHandle(saveLock);
        return 1;
    }
    QString saveError;
    QTimer::singleShot(0, &inlineDialog, [&] {
        if (auto* box = inlineDialog.findChild<QMessageBox*>()) {
            saveError = box->text();
            box->accept();
        }
    });
    inlineLeftSave->click();
    app.processEvents();
    CloseHandle(saveLock);
    failures += !require(saveError.contains(QStringLiteral("保存"))
                         && !saveError.contains(QFileInfo(inlineLeftPath).absolutePath())
                         && !saveError.contains(QDir::toNativeSeparators(inlineLeftPath))
                         && inlineLeftPreview->document()->isModified() && inlineLeftSave->isEnabled()
                         && readFile(inlineLeftPath) == beforeSave,
                         "a denied replacement should keep the original file, edits and Chinese retry diagnostic");
#endif
    if (inlineLeftSave) inlineLeftSave->click();
    app.processEvents();
    failures += !require(inlineLeftPreview && !inlineLeftPreview->document()->isModified()
                         && inlineLeftSave && !inlineLeftSave->isEnabled()
                         && inlineEditMode->text() == QString::fromUtf8("实时编辑")
                         && QString::fromUtf8(readFile(inlineLeftPath))
                             == inlineLeftText + inlineAddedText,
                         "main-pane save should atomically persist only the modified side");

    // F1a-1: Clipboard / in-memory buffer comparison, swap, case rule toggle, save-as, and file+clipboard hybrid
    {
        const QString emptyPath;
        TextCompareDialog clipDialog(emptyPath, emptyPath);
        clipDialog.show();
        app.processEvents();
        auto* clipLeft = clipDialog.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* clipRight = clipDialog.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* clipState = clipDialog.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        auto* clipLeftMeta = clipDialog.findChild<QLabel*>(QStringLiteral("textLeftMetadata"));
        auto* clipRightMeta = clipDialog.findChild<QLabel*>(QStringLiteral("textRightMetadata"));
        auto* clipLeftSave = clipDialog.findChild<QToolButton*>(QStringLiteral("textLeftPathSavePlaceholder"));
        auto* clipIgnoreCase = clipDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreCase"));
        auto* clipSwap = clipDialog.findChild<QAction*>(QStringLiteral("textSwapAction"));
        auto* clipPasteLeft = clipDialog.findChild<QAction*>(QStringLiteral("textPasteLeftAction"));
        auto* clipPasteRight = clipDialog.findChild<QAction*>(QStringLiteral("textPasteRightAction"));
        auto* clipSmart = clipDialog.findChild<QAction*>(QStringLiteral("textCompareClipboardAction"));

        const bool loadedLeft = clipDialog.setBufferText(
            false, QStringLiteral("Alpha\nBeta\n"), true);
        const bool loadedRight = clipDialog.setBufferText(
            true, QStringLiteral("alpha\nBeta\n"), true);
        app.processEvents();
        failures += !require(loadedLeft && loadedRight
                             && clipDialog.property("textClipboardMode").toBool()
                             && clipDialog.property("textInlineEditing").toBool()
                             && clipPasteLeft && clipPasteRight && clipSmart
                             && clipLeft && !clipLeft->isReadOnly()
                             && clipRight && !clipRight->isReadOnly()
                             && clipLeftMeta && clipLeftMeta->text().contains(QString::fromUtf8("剪贴板"))
                             && clipRightMeta && clipRightMeta->text().contains(QString::fromUtf8("剪贴板"))
                             && clipState && clipState->text().contains(QString::fromUtf8("差异"))
                             && clipLeftSave && clipLeftSave->isEnabled(),
                             "clipboard buffer compare should enter editable mode, detect differences, and enable save-as");

        if (clipIgnoreCase) clipIgnoreCase->setChecked(true);
        app.processEvents();
        failures += !require(clipState && clipState->text() == QString::fromUtf8("仅次要差异"),
                             "toggling ignore-case in clipboard mode should immediately recompare as minor-only");

        if (clipIgnoreCase) clipIgnoreCase->setChecked(false);
        app.processEvents();
        if (clipSwap) clipSwap->trigger();
        app.processEvents();
        failures += !require(clipLeft && clipRight
                             && clipLeft->toPlainText() == QStringLiteral("alpha\nBeta\n")
                             && clipRight->toPlainText() == QStringLiteral("Alpha\nBeta\n")
                             && clipState && clipState->text().contains(QString::fromUtf8("差异")),
                             "swapping in clipboard mode should swap both in-memory buffers and recompare");

        const QString savedClipPath = directory.filePath(QStringLiteral("clipboard_saved_left.txt"));
        const bool savedClip = clipDialog.saveInlineTo(false, savedClipPath);
        app.processEvents();
        failures += !require(savedClip
                             && QString::fromUtf8(readFile(savedClipPath))
                                 == QStringLiteral("alpha\nBeta\n")
                             && clipDialog.inputPath(false) == savedClipPath,
                             "saving a clipboard buffer to a path should write atomically and bind the path");

        // Hybrid: real file on left + clipboard text on right
        TextCompareDialog hybridDialog(savedClipPath, emptyPath);
        hybridDialog.show();
        app.processEvents();
        const bool hybridOk = hybridDialog.setBufferText(
            true, QStringLiteral("alpha\nGamma\n"), true);
        app.processEvents();
        auto* hybridLeft = hybridDialog.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* hybridRight = hybridDialog.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* hybridState = hybridDialog.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        failures += !require(hybridOk && hybridLeft && hybridRight && hybridState
                             && hybridLeft->toPlainText() == QStringLiteral("alpha\nBeta\n")
                             && hybridRight->toPlainText() == QStringLiteral("alpha\nGamma\n")
                             && hybridState->text().contains(QString::fromUtf8("差异")),
                             "hybrid file-plus-clipboard comparison should load the disk file alongside the clipboard text");

        // F1a-2: Alignment options UI + session state round-trip
        auto* alignCombo = clipDialog.findChild<QComboBox*>(QStringLiteral("textAlignMode"));
        auto* skewSpin = clipDialog.findChild<QSpinBox*>(QStringLiteral("textSkewTolerance"));
        auto* closeCheck = clipDialog.findChild<QCheckBox*>(QStringLiteral("textUseCloseness"));
        auto* neverCheck = clipDialog.findChild<QCheckBox*>(QStringLiteral("textNeverAlignDiffs"));
        failures += !require(alignCombo && alignCombo->count() == 4
                             && skewSpin && skewSpin->value() == 2000
                             && closeCheck && closeCheck->isChecked()
                             && neverCheck && !neverCheck->isChecked(),
                             "alignment rule controls should be present with expected defaults");
        if (alignCombo) alignCombo->setCurrentIndex(2); // Patience
        if (skewSpin) skewSpin->setValue(500);
        if (neverCheck) neverCheck->setChecked(true);
        app.processEvents();
        const texttask::TextSessionState alignState = clipDialog.sessionState();
        failures += !require(alignState.options.alignMode == textcompare::AlignMode::Patience
                             && alignState.options.skewTolerance == 500
                             && alignState.options.neverAlignDiffs,
                             "sessionState should capture alignment mode, skewTolerance, and neverAlignDiffs");

        TextCompareDialog restoredAlign(emptyPath, emptyPath);
        QString restoreErr;
        const bool restoredOk = restoredAlign.restoreSessionState(alignState, &restoreErr);
        const texttask::TextSessionState restoredState = restoredAlign.sessionState();
        failures += !require(restoredOk
                             && restoredState.options.alignMode == textcompare::AlignMode::Patience
                             && restoredState.options.skewTolerance == 500
                             && restoredState.options.neverAlignDiffs,
                             "restoreSessionState should round-trip alignment rule controls");

        // F1a-3: Granular whitespace/EOL/comments/regex controls + minor difference filter toggle
        TextCompareDialog minorDialog(emptyPath, emptyPath);
        minorDialog.show();
        app.processEvents();
        auto* leadCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreLeadWs"));
        auto* innerCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreInnerWs"));
        auto* trailCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreTrailWs"));
        auto* eolCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textCompareEol"));
        auto* commentCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textIgnoreComments"));
        auto* orphanCheck = minorDialog.findChild<QCheckBox*>(QStringLiteral("textOrphansImportant"));
        auto* regexEdit = minorDialog.findChild<QLineEdit*>(QStringLiteral("textIgnoreRegex"));
        auto* minorBtn = minorDialog.findChild<QToolButton*>(QStringLiteral("textFilterMinor"));
        auto* minorState = minorDialog.findChild<QLabel*>(QStringLiteral("textComparisonState"));

        failures += !require(leadCheck && innerCheck && trailCheck && eolCheck
                             && commentCheck && orphanCheck && regexEdit && minorBtn && minorState
                             && minorBtn->isEnabled() && minorBtn->isCheckable() && !minorBtn->isChecked()
                             && orphanCheck->isChecked(),
                             "F1a-3 granular rules controls and minor toggle should exist with hideMinor OFF by default");

        minorDialog.setBufferText(
            false, QStringLiteral("2026-12-01 int x = 1; // old\n"), true);
        minorDialog.setBufferText(
            true, QStringLiteral("2026-12-02 int x = 1; // new\n"), true);
        if (commentCheck) commentCheck->setChecked(true);
        if (regexEdit) {
            regexEdit->setText(QStringLiteral("\\d{4}-\\d{2}-\\d{2}"));
            QMetaObject::invokeMethod(regexEdit, "editingFinished");
        }
        app.processEvents();
        failures += !require(minorState && minorState->text() == QString::fromUtf8("仅次要差异"),
                             "default unchecked minor filter should reveal unimportant differences as minor-only");

        if (minorBtn) minorBtn->setChecked(true);
        app.processEvents();
        failures += !require(minorState && minorState->text() == QString::fromUtf8("相同"),
                             "checking minor filter should treat comments + regex differences as equal");

        if (minorBtn) minorBtn->setChecked(false);
        app.processEvents();
        failures += !require(minorState && minorState->text() == QString::fromUtf8("仅次要差异"),
                             "unchecking minor filter should reveal unimportant differences again");

        const texttask::TextSessionState minorSession = minorDialog.sessionState();
        TextCompareDialog minorRestored(emptyPath, emptyPath);
        QString minorErr;
        const bool minorRestoredOk = minorRestored.restoreSessionState(minorSession, &minorErr);
        const texttask::TextSessionState minorRoundTrip = minorRestored.sessionState();
        failures += !require(minorRestoredOk
                             && minorRoundTrip.options.ignoreComments
                             && !minorRoundTrip.options.hideMinor
                             && minorRoundTrip.options.ignorePatterns.size() == 1
                             && minorRoundTrip.options.ignorePatterns.first()
                                 == QStringLiteral("\\d{4}-\\d{2}-\\d{2}"),
                             "sessionState should round-trip F1a-3 comment, regex, and hideMinor rules");
    }

    // V5.5-U3a + v6.1.0-4: Multi-language syntax detection (including YAML, Shell, PowerShell, CMake, Plain)
    failures += !require(TextSyntaxHighlighter::detectLang(QStringLiteral("main.cpp")) == SyntaxLang::Cpp
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("app.ts")) == SyntaxLang::Js
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("script.py")) == SyntaxLang::Python
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("data.json")) == SyntaxLang::Json
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("page.html")) == SyntaxLang::Xml
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("README.md")) == SyntaxLang::Markdown
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("config.yaml")) == SyntaxLang::Yaml
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("settings.ini")) == SyntaxLang::Ini
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("deploy.sh")) == SyntaxLang::Shell
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("build.ps1")) == SyntaxLang::PowerShell
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("CMakeLists.txt")) == SyntaxLang::CMake
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("query.sql")) == SyntaxLang::Sql
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("unit1.pas")) == SyntaxLang::Pascal
                         && TextSyntaxHighlighter::detectLang(QStringLiteral("readme.txt")) == SyntaxLang::Plain,
                         "multi-language syntax highlighter should detect all languages cleanly");

    // v6.1.0-4: TextFindBar right-pane focus, true file line number, whole-word, dual-side match count,
    // intra-line multi-char diff navigation, and JSON structured badge + normalized export
    {
        const QString fLeft = directory.filePath(QStringLiteral("v614_left.txt"));
        const QString fRight = directory.filePath(QStringLiteral("v614_right.txt"));
        writeFile(fLeft,
                  "alpha\n"
                  "only-left-1\n"
                  "only-left-2\n"
                  "foo bar foo baz\n"
                  "wording word wordy\n");
        writeFile(fRight,
                  "alpha\n"
                  "foo QUX foo ZZZ\n"
                  "wording word wordy\n"
                  "rightToken target\n");

        TextCompareDialog fDlg(fLeft, fRight);
        fDlg.resize(1000, 650);
        fDlg.show();
        app.processEvents();
        auto* startBtn = fDlg.findChild<QToolButton*>(QStringLiteral("textStartButton"));
        if (startBtn) startBtn->click();
        QElapsedTimer waitT;
        waitT.start();
        while (waitT.elapsed() < 5000 && fDlg.isComparisonRunning()) {
            app.processEvents();
            QThread::msleep(5);
        }
        app.processEvents();

        auto* rPrev = fDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* findBar = fDlg.findChild<TextFindBar*>(QStringLiteral("textFindBar"));
        auto* findEdit = fDlg.findChild<QLineEdit*>(QStringLiteral("textFindEdit"));
        auto* findNextBtn = fDlg.findChild<QToolButton*>(QStringLiteral("textFindNextButton"));
        auto* findWhole = fDlg.findChild<QCheckBox*>(QStringLiteral("textFindWholeWord"));
        auto* findScope = fDlg.findChild<QComboBox*>(QStringLiteral("textFindScope"));
        auto* findStatus = fDlg.findChild<QLabel*>(QStringLiteral("textFindStatus"));
        failures += !require(rPrev && findBar && findEdit && findNextBtn && findWhole && findScope && findStatus,
                             "TextFindBar controls should exist with expected objectNames");

        // 1. Focus right pane, open find bar, verify right pane is targeted & true file line number reported (line 4, not display row 6!)
        rPrev->setFocus();
        app.processEvents();
        findBar->open(false);
        findEdit->setText(QStringLiteral("rightToken"));
        findNextBtn->click();
        app.processEvents();
        failures += !require(findStatus->text().contains(QStringLiteral("1 / 1"))
                             && findStatus->text().contains(QStringLiteral("右"))
                             && findStatus->text().contains(QStringLiteral("第 4 行")),
                             "TextFindBar should preserve right-pane focus and report true file line number");

        // 2. Whole-word + dual-side match count
        findWhole->setChecked(true);
        findScope->setCurrentIndex(findScope->findData(static_cast<int>(TextFindBar::Scope::BothPanes)));
        findEdit->setText(QStringLiteral("word"));
        findNextBtn->click();
        app.processEvents();
        failures += !require(findStatus->text().contains(QStringLiteral("/ 2")),
                             "Whole-word dual-side search should match exactly 2 standalone 'word' tokens across both panes");

        // 3. Intra-line multi-char diff navigation on modified line ("foo bar foo baz" vs "foo QUX foo ZZZ")
        auto* nextDiffAct = fDlg.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
        auto* nextInlineBtn = fDlg.findChild<QToolButton*>(QStringLiteral("textNextInlineDiffButton"));
        auto* inlinePosLbl = fDlg.findChild<QLabel*>(QStringLiteral("textInlineDiffPosLabel"));
        // Jump to the modified row (index 2: line 4 vs line 2)
        for (int tries = 0; tries < 5 && fDlg.inlineSegmentCount() < 2; ++tries) {
            if (nextDiffAct) nextDiffAct->trigger();
            app.processEvents();
        }
        const int segCount = fDlg.inlineSegmentCount();
        const int beforeSeg = fDlg.currentInlineSegmentIndex();
        if (nextInlineBtn) nextInlineBtn->click();
        app.processEvents();
        const int afterSeg = fDlg.currentInlineSegmentIndex();
        failures += !require(segCount >= 2 && beforeSeg == 0 && afterSeg == 1
                             && inlinePosLbl && inlinePosLbl->text().contains(QStringLiteral("2 /")),
                             "Intra-line navigation should step between multiple char diffs on the same line");

        // 4. JSON structured badge & one-click normalized export
        const QString jsonL = directory.filePath(QStringLiteral("norm_left.json"));
        const QString jsonR = directory.filePath(QStringLiteral("norm_right.json"));
        writeFile(jsonL, "{\"b\":2,\"a\":1}");
        writeFile(jsonR, "{\"a\":1,\"b\":3}");
        TextCompareDialog jDlg(jsonL, jsonR);
        jDlg.resize(1000, 650);
        jDlg.show();
        auto* structCombo = jDlg.findChild<QComboBox*>(QStringLiteral("textStructuredFormatCombo"));
        if (structCombo) {
            structCombo->setCurrentIndex(structCombo->findData(static_cast<int>(textcompare::StructuredFormat::Json)));
        }
        auto* jStart = jDlg.findChild<QToolButton*>(QStringLiteral("textStartButton"));
        if (jStart) jStart->click();
        waitT.restart();
        while (waitT.elapsed() < 5000 && jDlg.isComparisonRunning()) {
            app.processEvents();
            QThread::msleep(5);
        }
        app.processEvents();
        auto* badge = jDlg.findChild<QLabel*>(QStringLiteral("textStructuredBadge"));
        auto* exportNormBtn = jDlg.findChild<QPushButton*>(QStringLiteral("textExportNormalizedButton"));
        const QString outL = directory.filePath(QStringLiteral("exported_left.json"));
        const QString outR = directory.filePath(QStringLiteral("exported_right.json"));
        QString exportErr;
        const bool exported = jDlg.exportNormalizedFiles(outL, outR, &exportErr);
        QFile fOutL(outL);
        const bool openedOut = fOutL.open(QIODevice::ReadOnly);
        const QString outLText = openedOut ? QString::fromUtf8(fOutL.readAll()) : QString();
        failures += !require(badge && badge->isVisible() && badge->text().contains(QStringLiteral("JSON"))
                             && exportNormBtn && exportNormBtn->isEnabled()
                             && exported && openedOut && outLText.indexOf(QStringLiteral("\"a\"")) < outLText.indexOf(QStringLiteral("\"b\"")),
                             "Structured JSON comparison should display badge and export canonicalized files");
    }

    // v6.0.1 regression: Ctrl+Wheel font zoom must work even under global QSS stylesheet
    {
        app.setStyleSheet(apptheme::buildStyleSheet(false));
        TextCompareDialog zoomDlg(leftPath, rightPath);
        zoomDlg.resize(900, 600);
        zoomDlg.show();
        app.processEvents();
        auto* leftP = zoomDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* rightP = zoomDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        const int beforePt = leftP ? leftP->font().pointSize() : -1;
        if (leftP && leftP->viewport()) {
            QWheelEvent wheelUp(QPointF(20, 20), QPointF(20, 20), QPoint(0, 0), QPoint(0, 120),
                                Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(leftP->viewport(), &wheelUp);
            app.processEvents();
        }
        const int afterPt = leftP ? leftP->font().pointSize() : -1;
        const int rightAfterPt = rightP ? rightP->font().pointSize() : -1;
        failures += !require(leftP && rightP && beforePt > 0
                             && afterPt == beforePt + 1
                             && rightAfterPt == afterPt,
                             "Ctrl+Wheel zoom should increase font pointSize in sync on both panes under global QSS");
    }

    // v6.2.0-1: Aligned live editing (placeholders, hatching, cursor skip, boundary guard,
    // 300ms async recompare without cursor yank, filter views, hunk adopt + Ctrl+Z/Y + lossless GB18030+CRLF save)
    {
        const QString alLeftPath = directory.filePath(QStringLiteral("v620_align_left.txt"));
        const QString alRightPath = directory.filePath(QStringLiteral("v620_align_right.txt"));
        const QString alLeftContent = QString::fromUtf8(
            "中文首行\r\nins-1\r\nins-2\r\n中文中行\r\nins-3\r\n中文尾行\r\n");
        const QString alRightContent = QString::fromUtf8(
            "中文首行\r\n中文中行\r\n中文尾行\r\n");
        const QByteArray gbLeftBytes = textcodec::encodeText(
            alLeftContent, textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"));
        const QByteArray gbRightBytes = textcodec::encodeText(
            alRightContent, textcodec::Encoding::Gb18030, false, QByteArrayLiteral("\r\n"));
        failures += !require(
            !gbLeftBytes.isEmpty() && !gbRightBytes.isEmpty()
                && writeFile(alLeftPath, gbLeftBytes)
                && writeFile(alRightPath, gbRightBytes),
            "v6.2.0-1 GB18030+CRLF aligned fixtures should encode and write cleanly");

        TextCompareDialog alDlg(alLeftPath, alRightPath);
        alDlg.resize(1040, 680);
        alDlg.show();
        app.processEvents();
        auto* alStart = alDlg.findChild<QToolButton*>(QStringLiteral("textStartButton"));
        auto* alEditBtn = alDlg.findChild<QPushButton*>(QStringLiteral("textEditButton"));
        auto* alLeft = alDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* alRight = alDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* alFilterAll = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterAll"));
        auto* alFilterDiff = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterDifferences"));
        auto* alFilterSame = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterSame"));
        auto* alFilterCtx = alDlg.findChild<QToolButton*>(QStringLiteral("textFilterContext"));
        auto* alCopyRightAct = alDlg.findChild<QAction*>(QStringLiteral("textCopySectionToRightAction"));
        auto* alRightSave = alDlg.findChild<QToolButton*>(QStringLiteral("textRightPathSavePlaceholder"));
        auto* alStatus = alDlg.findChild<QLabel*>(QStringLiteral("textStatus"));
        auto* alState = alDlg.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        failures += !require(alStart && alEditBtn && alLeft && alRight && alFilterAll
                             && alFilterDiff && alFilterSame && alFilterCtx
                             && alCopyRightAct && alRightSave && alStatus && alState,
                             "v6.2.0-1 aligned dialog controls should exist");

        if (alStart) alStart->click();
        QElapsedTimer alWait;
        alWait.start();
        while (alWait.elapsed() < 5000 && alDlg.isComparisonRunning()) {
            app.processEvents();
            QThread::msleep(5);
        }
        app.processEvents();

        auto hasHatchAtBlock = [](QPlainTextEdit* ed, int blk) {
            if (!ed) return false;
            for (const QTextEdit::ExtraSelection& s : ed->extraSelections()) {
                if (s.cursor.blockNumber() == blk
                    && s.format.background().style() == Qt::BDiagPattern) {
                    return true;
                }
            }
            return false;
        };

        if (alEditBtn) alEditBtn->click();
        app.processEvents();
        failures += !require(
            alDlg.property("textInlineEditing").toBool()
                && !alLeft->isReadOnly() && !alRight->isReadOnly()
                && alLeft->document()->blockCount() == 7
                && alRight->document()->blockCount() == 7
                && hasHatchAtBlock(alRight, 1) && hasHatchAtBlock(alRight, 2)
                && hasHatchAtBlock(alRight, 4)
                && alFilterAll->isEnabled() && alFilterDiff->isEnabled()
                && alFilterSame->isEnabled() && alFilterCtx->isEnabled()
                && alCopyRightAct->isEnabled(),
            "entering inline edit must preserve alignment, placeholder hatching, filter views, and hunk copy");

        // Cursor skips placeholder rows 1..2 on Down and back to 0 on Up
        alRight->setFocus();
        alRight->setTextCursor(QTextCursor(alRight->document()->findBlockByNumber(0)));
        app.processEvents();
        QTest::keyClick(alRight, Qt::Key_Down);
        app.processEvents();
        const int afterDownBlock = alRight->textCursor().blockNumber();
        QTest::keyClick(alRight, Qt::Key_Up);
        app.processEvents();
        const int afterUpBlock = alRight->textCursor().blockNumber();
        failures += !require(afterDownBlock == 3 && afterUpBlock == 0,
                             "arrow keys should skip over virtual alignment placeholder rows");

        // Boundary Backspace at row 3 col 0 and Delete at row 0 end must be blocked
        alRight->setTextCursor(QTextCursor(alRight->document()->findBlockByNumber(3)));
        QTest::keyClick(alRight, Qt::Key_Backspace);
        app.processEvents();
        const bool backspaceBlocked = alRight->document()->blockCount() == 7
            && alStatus->text().contains(QString::fromUtf8("占位行"));
        QTextCursor endOfRow0(alRight->document()->findBlockByNumber(0));
        endOfRow0.movePosition(QTextCursor::EndOfBlock);
        alRight->setTextCursor(endOfRow0);
        QTest::keyClick(alRight, Qt::Key_Delete);
        app.processEvents();
        const bool deleteBlocked = alRight->document()->blockCount() == 7
            && alStatus->text().contains(QString::fromUtf8("占位行"));
        failures += !require(backspaceBlocked && deleteBlocked,
                             "Backspace and Delete across placeholder boundaries must be blocked cleanly");

        // Live typing on Left row 5 + debounce recompare without hatching flicker or cursor yank
        auto* alTimer = alDlg.findChild<QTimer*>(QStringLiteral("textInlineRecompareTimer"));
        int timerFiredCount = 0;
        if (alTimer) {
            QObject::connect(alTimer, &QTimer::timeout, [&timerFiredCount]() { ++timerFiredCount; });
        }
        alLeft->setFocus();
        QTextCursor leftTail(alLeft->document()->findBlockByNumber(5));
        leftTail.movePosition(QTextCursor::EndOfBlock);
        alLeft->setTextCursor(leftTail);
        QTest::keyClicks(alLeft, QStringLiteral("!"));
        app.processEvents();
        const bool timerArmedAfterType = alTimer && alTimer->isActive();
        const QString typedLine = alLeft->document()->findBlockByNumber(5).text();
        const bool hatchKeptWhileDebouncing = hasHatchAtBlock(alRight, 1) && hasHatchAtBlock(alRight, 4);
        QEventLoop alDebounceLoop;
        QTimer alDebounceTimeout;
        alDebounceTimeout.setSingleShot(true);
        alDebounceTimeout.setInterval(3000);
        QTimer alDebouncePoll;
        alDebouncePoll.setInterval(20);
        QObject::connect(&alDebounceTimeout, &QTimer::timeout, &alDebounceLoop, &QEventLoop::quit);
        QObject::connect(&alDebouncePoll, &QTimer::timeout, [&]() {
            if (alStatus->text().contains(QString::fromUtf8("动态重比较完成"))) {
                alDebounceLoop.quit();
            }
        });
        alDebounceTimeout.start();
        alDebouncePoll.start();
        alDebounceLoop.exec();
        const int cursorBlockAfterDebounce = alLeft->textCursor().blockNumber();
        failures += !require(typedLine == QString::fromUtf8("中文尾行!")
                             && timerArmedAfterType && timerFiredCount >= 1
                             && hatchKeptWhileDebouncing
                             && alStatus->text().contains(QString::fromUtf8("动态重比较完成"))
                             && cursorBlockAfterDebounce == 5
                             && alLeft->document()->blockCount() == alRight->document()->blockCount()
                             && !alRight->document()->isModified(),
                             "300ms async recompare must keep hatching flicker-free and not yank cursor");

        // Undo the typed '!' on Left via Ctrl+Z
        QTest::keyClick(alLeft, Qt::Key_Z, Qt::ControlModifier);
        app.processEvents();
        failures += !require(!alLeft->document()->isModified()
                             && alLeft->document()->findBlockByNumber(5).text()
                                 == QString::fromUtf8("中文尾行"),
                             "Ctrl+Z after 300ms recompare must preserve native undo stack");

        // Filter views work cleanly during aligned live editing
        alFilterDiff->click();
        app.processEvents();
        const bool foldedInEdit = alLeft->document()->findBlockByNumber(0).userState() > 0;
        alFilterAll->click();
        app.processEvents();
        const bool unfoldedInEdit = alLeft->document()->findBlockByNumber(0).userState() <= 0;
        failures += !require(foldedInEdit && unfoldedInEdit,
                             "filter views should fold and unfold cleanly during aligned live editing");

        // In-place hunk adoption of first section (ins-1, ins-2) to Right, then Ctrl+Z, then Ctrl+Y, then GB18030+CRLF save
        auto* alNextDiff = alDlg.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
        auto* alTable = alDlg.findChild<QTableView*>(QStringLiteral("textResults"));
        if (alTable && alTable->model()->rowCount() > 0) {
            alTable->selectRow(0);
            QMetaObject::invokeMethod(alTable, "clicked", Q_ARG(QModelIndex, alTable->model()->index(0, 0)));
            app.processEvents();
        } else if (alNextDiff) {
            alNextDiff->trigger();
            app.processEvents();
        }
        alCopyRightAct->trigger();
        app.processEvents();
        const bool adoptedOk = alRight->document()->isModified()
            && alRight->document()->findBlockByNumber(1).text() == QStringLiteral("ins-1")
            && alRight->document()->findBlockByNumber(2).text() == QStringLiteral("ins-2")
            && !hasHatchAtBlock(alRight, 1) && !hasHatchAtBlock(alRight, 2)
            && hasHatchAtBlock(alRight, 4);
        failures += !require(adoptedOk,
                             "adopting LeftOnly hunk in edit mode should materialize placeholders in-place while keeping remaining placeholders");

        // Ctrl+Z on Right must restore BOTH empty text AND placeholder status (no ghost blank lines!)
        alRight->setFocus();
        QTest::keyClick(alRight, Qt::Key_Z, Qt::ControlModifier);
        app.processEvents();
        const bool undoRestoredPlaceholders = !alRight->document()->isModified()
            && alRight->document()->findBlockByNumber(1).text().isEmpty()
            && alRight->document()->findBlockByNumber(2).text().isEmpty()
            && hasHatchAtBlock(alRight, 1) && hasHatchAtBlock(alRight, 2);
        failures += !require(undoRestoredPlaceholders,
                             "Ctrl+Z after hunk adoption must restore virtual placeholder rows and clean state");

        // Ctrl+Y Redo restores adopted hunk, then save Right -> GB18030 + CRLF with ZERO ghost blank line for ins-3
        QTest::keyClick(alRight, Qt::Key_Y, Qt::ControlModifier);
        app.processEvents();
        if (alRightSave) alRightSave->click();
        app.processEvents();
        const QByteArray savedRightBytes = readFile(alRightPath);
        QString decodedRight;
        textcodec::Encoding detectedEnc = textcodec::Encoding::Utf8;
        bool detectedBom = false;
        const bool decodedOk = textcodec::decodeBytes(
            savedRightBytes, &decodedRight, &detectedEnc, &detectedBom);
        const QString expectedMerged = QString::fromUtf8(
            "中文首行\r\nins-1\r\nins-2\r\n中文中行\r\n中文尾行\r\n");
        failures += !require(!alRight->document()->isModified()
                             && decodedOk
                             && detectedEnc == textcodec::Encoding::Gb18030
                             && !detectedBom
                             && decodedRight == expectedMerged,
                             "saving after aligned hunk adoption must preserve GB18030+CRLF and strip remaining virtual placeholders losslessly");

        // Regex find ^$ must not match virtual placeholder row 4 on Right
        auto* alFindBar = alDlg.findChild<TextFindBar*>(QStringLiteral("textFindBar"));
        auto* alFindEdit = alDlg.findChild<QLineEdit*>(QStringLiteral("textFindEdit"));
        auto* alFindRegex = alDlg.findChild<QCheckBox*>(QStringLiteral("textFindRegex"));
        auto* alFindScope = alDlg.findChild<QComboBox*>(QStringLiteral("textFindScope"));
        auto* alFindStatus = alDlg.findChild<QLabel*>(QStringLiteral("textFindStatus"));
        if (alFindBar && alFindEdit && alFindRegex && alFindScope && alFindStatus) {
            alFindBar->open(false);
            alFindRegex->setChecked(true);
            alFindScope->setCurrentIndex(alFindScope->findData(static_cast<int>(TextFindBar::Scope::RightOnly)));
            alFindEdit->setText(QStringLiteral("^$"));
            app.processEvents();
            failures += !require(!alFindStatus->text().contains(QStringLiteral("共 2")),
                                 "regex search should skip virtual alignment placeholder rows");
        }
    }

    // --- v6.3.0-1: Unified Diff Patch export/apply, rule presets dialog, bookmark cycling & manual alignment persistence ---
    {
        const QString pLeftPath = directory.filePath(QStringLiteral("v63_left.txt"));
        const QString pRightPath = directory.filePath(QStringLiteral("v63_right.txt"));
        const QString pPatchPath = directory.filePath(QStringLiteral("v63_out.patch"));
        const QString pLeftText = QString::fromUtf8("line1\n[2026-12-13 10:00:00] val=old\nline3\nline4\nline5\n");
        const QString pRightText = QString::fromUtf8("line1\n[2026-12-13 12:34:56] val=new\nline3\nline4\nline5\n");
        failures += !require(writeFile(pLeftPath, pLeftText.toUtf8())
                             && writeFile(pRightPath, pRightText.toUtf8()),
                             "v6.3 patch UI fixtures should be written");

        TextCompareDialog v63Dlg(pLeftPath, pRightPath);
        v63Dlg.show();
        QTest::qWait(20);
        auto* v63Recompare = v63Dlg.findChild<QAction*>(QStringLiteral("textRecompareAction"));
        if (v63Recompare) v63Recompare->trigger();
        failures += !require(QTest::qWaitFor([&v63Dlg]() { return !v63Dlg.isComparisonRunning(); }, 5000),
                             "v6.3 text comparison should finish");

        // Export patch from dialog & verify TextPatchDialog Export/Apply widgets
        QString patchErr;
        failures += !require(v63Dlg.exportUnifiedPatchTo(pPatchPath, 2, &patchErr),
                             "exportUnifiedPatchTo should write a valid patch file");
        const QString exportedPatch = QString::fromUtf8(readFile(pPatchPath));
        failures += !require(exportedPatch.contains(QStringLiteral("@@ "))
                             && exportedPatch.contains(QStringLiteral("-"))
                             && exportedPatch.contains(QStringLiteral("+")),
                             "exported patch should contain unified diff hunks");

        TextPatchDialog exportDlg(TextPatchDialog::Mode::ExportPatch,
                                  pLeftPath, pRightPath, pLeftText, pRightText);
        failures += !require(exportDlg.generatedPatch().contains(QStringLiteral("val=new")),
                             "TextPatchDialog export mode should render live unified diff preview");

        // Apply exported patch to left side -> left file becomes equal to right file
        failures += !require(v63Dlg.applyUnifiedPatchFromText(exportedPatch, false, false, &patchErr),
                             "applyUnifiedPatchFromText should apply patch to left file");
        failures += !require(QTest::qWaitFor([&v63Dlg]() { return !v63Dlg.isComparisonRunning(); }, 5000),
                             "recompare after patch apply should finish");
        failures += !require(QString::fromUtf8(readFile(pLeftPath)) == pRightText,
                             "applying patch forward to left file should match right file");

        // Reverse apply restores original left file
        failures += !require(v63Dlg.applyUnifiedPatchFromText(exportedPatch, false, true, &patchErr),
                             "reverse applyUnifiedPatchFromText should restore left file");
        failures += !require(QTest::qWaitFor([&v63Dlg]() { return !v63Dlg.isComparisonRunning(); }, 5000),
                             "recompare after reverse patch should finish");
        failures += !require(QString::fromUtf8(readFile(pLeftPath)) == pLeftText,
                             "reverse patch should restore original left file content");

        // Rule presets dialog check & result pattern sync
        TextRulePresetsDialog presetsDlg{QString()};
        auto* pList = presetsDlg.findChild<QListWidget*>(QStringLiteral("rulePresetsList"));
        failures += !require(pList != nullptr && pList->count() >= 10,
                             "TextRulePresetsDialog should list at least 10 built-in presets");
        if (pList && pList->count() > 0) {
            pList->item(0)->setCheckState(Qt::Checked);
            app.processEvents();
            failures += !require(!presetsDlg.resultPatternString().isEmpty(),
                                 "checking a rule preset should emit its regex pattern");
        }

        // Bookmark cycling F2 / Shift+F2 actions
        auto* nextBmAct = v63Dlg.findChild<QAction*>(QStringLiteral("textNextBookmarkAction"));
        auto* prevBmAct = v63Dlg.findChild<QAction*>(QStringLiteral("textPrevBookmarkAction"));
        v63Dlg.setTextBookmarks({qMakePair(1, quint64(2)), qMakePair(2, quint64(4))});
        app.processEvents();
        failures += !require(nextBmAct != nullptr && prevBmAct != nullptr
                             && nextBmAct->isEnabled() && prevBmAct->isEnabled(),
                             "next/previous bookmark cycling actions should be enabled when bookmarks exist");
        auto* v63Left = v63Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        if (v63Left) {
            v63Left->setTextCursor(QTextCursor(v63Left->document()->findBlockByNumber(0)));
            v63Dlg.stepBookmark(1);
            app.processEvents();
            const int firstJump = v63Left->textCursor().blockNumber();
            v63Dlg.stepBookmark(1);
            app.processEvents();
            const int secondJump = v63Left->textCursor().blockNumber();
            v63Dlg.stepBookmark(-1);
            app.processEvents();
            const int backJump = v63Left->textCursor().blockNumber();
            failures += !require(firstJump == 1 && secondJump == 3 && backJump == 1,
                                 "stepBookmark should cycle forward and backward across ordered bookmark lines");
        }

        // Manual alignments session state JSON round-trip
        TextManualAlignment ma;
        ma.kind = TextManualAlignment::AlignLines;
        ma.firstLineA = 2;
        ma.lastLineA = 2;
        ma.firstLineB = 3;
        ma.lastLineB = 3;
        v63Dlg.setManualAlignments({ma});
        const QJsonObject savedState = v63Dlg.workflowSessionState();
        TextCompareDialog restoredDlg{QString(), QString()};
        QString restoreErr;
        failures += !require(restoredDlg.restoreWorkflowSessionState(savedState, &restoreErr)
                             && restoredDlg.manualAlignmentCount() == 1
                             && restoredDlg.manualAlignments().first() == ma,
                             "textManualAlignments should round-trip through workflowSessionState");
    }

    // v6.5.0-2 regression tests:
    // 1) Viewport-clipped center gutter bridges stay visible on partial scroll + click selects block
    // 2) Full-viewport inline char highlights render on ALL visible modified lines simultaneously
    // 3) Flicker-free live typing retains highlights/overview/gutter during debounce while guarding stale nav
    // 4) CRLF/LF badges + Overview direct click jump + Soft-Wrap visual height alignment sync
    {
        QStringList leftLines, rightLines;
        for (int i = 1; i <= 50; ++i) {
            if (i == 2 || i == 4 || i == 6 || i == 8) {
                leftLines << QStringLiteral("value_%1 = alpha_left_%1;").arg(i);
                rightLines << QStringLiteral("value_%1 = omega_right_%1;").arg(i);
            } else if (i >= 12 && i <= 18) {
                leftLines << QStringLiteral("blockA_line_%1_old").arg(i);
                rightLines << QStringLiteral("blockA_line_%1_new").arg(i);
            } else if (i >= 34 && i <= 38) {
                leftLines << QStringLiteral("blockB_line_%1_old").arg(i);
                rightLines << QStringLiteral("blockB_line_%1_new").arg(i);
            } else {
                leftLines << QStringLiteral("common_context_line_%1").arg(i);
                rightLines << QStringLiteral("common_context_line_%1").arg(i);
            }
        }
        const QString v65L = directory.filePath(QStringLiteral("v65_2_left.txt"));
        const QString v65R = directory.filePath(QStringLiteral("v65_2_right.txt"));
        writeFile(v65L, leftLines.join(QStringLiteral("\r\n")).toUtf8() + "\r\n");
        writeFile(v65R, rightLines.join(QStringLiteral("\n")).toUtf8() + "\n");

        TextCompareDialog v65Dlg(v65L, v65R);
        v65Dlg.resize(1100, 620);
        v65Dlg.show();
        v65Dlg.recompare();
        failures += !require(QTest::qWaitFor([&v65Dlg]() { return !v65Dlg.isComparisonRunning(); }, 5000),
                             "v6.5.0-2 fixture comparison should finish");
        app.processEvents();

        auto* vLeft = v65Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* vRight = v65Dlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* vGutter = v65Dlg.findChild<QWidget*>(QStringLiteral("textCenterGutter"));
        auto* vOverview = v65Dlg.findChild<DiffOverviewWidget*>(QStringLiteral("textDifferenceOverview"));
        auto* vPos = v65Dlg.findChild<QLabel*>(QStringLiteral("textDifferencePosition"));
        auto* vStatus = v65Dlg.findChild<QLabel*>(QStringLiteral("textStatus"));
        auto* vNextDiff = v65Dlg.findChild<QAction*>(QStringLiteral("textNextDifferenceAction"));
        auto* vShowEol = v65Dlg.findChild<QAction*>(QStringLiteral("textShowLineEndingsAction"));
        auto* vWordWrap = v65Dlg.findChild<QAction*>(QStringLiteral("textWordWrapAction"));
        failures += !require(vLeft && vRight && vGutter && vOverview && vPos && vStatus
                                 && vNextDiff && vShowEol && vWordWrap,
                             "v6.5.0-2 UI controls must exist");

        // (A) Full-viewport inline character diff highlights across ALL 4 visible modified lines (lines 2,4,6,8)
        vLeft->verticalScrollBar()->setValue(0);
        app.processEvents();
        QSet<int> inlineHighlightedBlocks;
        for (const QTextEdit::ExtraSelection& sel : vLeft->extraSelections()) {
            if (!sel.format.boolProperty(QTextFormat::FullWidthSelection) && sel.cursor.hasSelection()) {
                inlineHighlightedBlocks.insert(sel.cursor.blockNumber());
            }
        }
        failures += !require(vLeft->property("inlineHighlightedRowCount").toInt() >= 4
                                 && inlineHighlightedBlocks.contains(1)
                                 && inlineHighlightedBlocks.contains(3)
                                 && inlineHighlightedBlocks.contains(5)
                                 && inlineHighlightedBlocks.contains(7),
                             "full-viewport inline diff highlighting must color all visible modified lines simultaneously");

        // (B) Center gutter bridge stays visible even when top of multi-line diff (lines 12..18) is scrolled above viewport
        vLeft->verticalScrollBar()->setValue(13); // blocks 11..12 scrolled off top, blocks 13..17 visible
        app.processEvents();
        vGutter->repaint();
        app.processEvents();
        failures += !require(vGutter->property("visibleBridgeCount").toInt() >= 1,
                             "center gutter bridge must stay visible via viewport clipping when section top scrolls past viewport");

        // Click on the partially-scrolled bridge near top of gutter -> selects that diff section (line 12, diff #5)
        QTest::mouseClick(vGutter, Qt::LeftButton, Qt::NoModifier, QPoint(vGutter->width() / 2, 16));
        app.processEvents();
        failures += !require(vPos->text().contains(QString::fromUtf8("A 行 12")),
                             "clicking a center gutter diff bridge must select and focus that diff section");

        // (C) Flicker-free live typing: highlights, overview, and gutter MUST remain populated during debounce
        vLeft->verticalScrollBar()->setValue(0);
        app.processEvents();
        vLeft->setFocus();
        QTextCursor typeCur(vLeft->document()->findBlockByNumber(0));
        typeCur.movePosition(QTextCursor::EndOfBlock);
        vLeft->setTextCursor(typeCur);
        QTest::keyClicks(vLeft, QStringLiteral("_x"));
        app.processEvents();
        auto* vCopyRightGutterBtn = v65Dlg.findChild<QToolButton*>(QStringLiteral("textCopySectionLeftToRight"));
        const bool keptHighlightsWhileTyping = !vLeft->extraSelections().isEmpty()
            && vOverview->differenceCount() > 0
            && vGutter->property("textDifferenceSectionCount").toInt() > 0
            && !vNextDiff->isEnabled()
            && (!vCopyRightGutterBtn || !vCopyRightGutterBtn->isEnabled());
        failures += !require(keptHighlightsWhileTyping,
                             "live typing must keep diff highlights, overview, and gutter flicker-free during debounce while guarding stale navigation and hunk copy");
        {
            QEventLoop v65Loop;
            QTimer v65Timeout;
            v65Timeout.setSingleShot(true);
            v65Timeout.setInterval(4000);
            QTimer v65Poll;
            v65Poll.setInterval(20);
            QObject::connect(&v65Timeout, &QTimer::timeout, &v65Loop, &QEventLoop::quit);
            QObject::connect(&v65Poll, &QTimer::timeout, [&]() {
                if (vStatus->text().contains(QString::fromUtf8("动态重比较完成")) && vNextDiff->isEnabled()) {
                    v65Loop.quit();
                }
            });
            v65Timeout.start();
            v65Poll.start();
            v65Loop.exec();
        }
        failures += !require(vStatus->text().contains(QString::fromUtf8("动态重比较完成")) && vNextDiff->isEnabled(),
                             "async delta recompare must complete and re-enable navigation after typing");
        // Undo typing so file returns to clean state for next check
        QTest::keyClick(vLeft, Qt::Key_Z, Qt::ControlModifier);
        app.processEvents();
        (void)QTest::qWaitFor([vStatus]() {
            return vStatus->text().contains(QString::fromUtf8("动态重比较完成"));
        }, 4000);

        // (D) CRLF/LF visual badges toggle and clean repaint
        vShowEol->setChecked(true);
        app.processEvents();
        failures += !require(vLeft->property("showLineEndings").toBool()
                                 && vRight->property("showLineEndings").toBool()
                                 && !vLeft->grab().isNull() && !vRight->grab().isNull(),
                             "showLineEndings toggle must enable CRLF/LF visual badges on both panes");

        // (E) Overview bar direct click jumps AND dragging over dense diffs still scrolls viewport (H2)
        const int prevSelectedDiff = vOverview->selectedIndex();
        // Click near bottom of overview bar where blockB (lines 34..38) sits
        const int targetOverviewY = 8 + (vOverview->height() - 16) * 36 / 50;
        QTest::mouseClick(vOverview, Qt::LeftButton, Qt::NoModifier,
                          QPoint(vOverview->width() / 2, targetOverviewY));
        app.processEvents();
        failures += !require(vOverview->selectedIndex() != prevSelectedDiff
                                 && vPos->text().contains(QString::fromUtf8("A 行 3")),
                             "clicking a diff marker in overview bar must jump directly to that difference");
        // Dragging from top diff marker downward must scroll the editor smoothly instead of being blocked by diff hit-test
        const int startScroll = vLeft->verticalScrollBar()->value();
        QPoint dragStart(vOverview->width() / 2, 16);
        QPoint dragEnd(vOverview->width() / 2, vOverview->height() - 16);
        QTest::mousePress(vOverview, Qt::LeftButton, Qt::NoModifier, dragStart);
        QMouseEvent dragMove(QEvent::MouseMove, QPointF(dragEnd), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(vOverview, &dragMove);
        QTest::mouseRelease(vOverview, Qt::LeftButton, Qt::NoModifier, dragEnd);
        app.processEvents();
        failures += !require(vLeft->verticalScrollBar()->value() != startScroll || vLeft->verticalScrollBar()->value() > 0,
                             "dragging on overview bar across diff markers must still drag-scroll viewport");
        v65Dlg.hide();

        // (F) Soft-wrap visual height sync (H1): 20 short lines on Left vs 20 wrapped long lines on Right
        //     must align top, middle, and last row (row 19) with scrollable bottom reachability on both sides.
        const QString wrapL = directory.filePath(QStringLiteral("wrap_left.txt"));
        const QString wrapR = directory.filePath(QStringLiteral("wrap_right.txt"));
        const QString veryLong = QStringLiteral("long_segment_").repeated(12);
        QStringList wrapLeftRows, wrapRightRows;
        for (int r = 0; r < 20; ++r) {
            wrapLeftRows << QStringLiteral("short_%1").arg(r);
            wrapRightRows << (QStringLiteral("row%1_").arg(r) + veryLong);
        }
        writeFile(wrapL, (wrapLeftRows.join('\n') + '\n').toUtf8());
        writeFile(wrapR, (wrapRightRows.join('\n') + '\n').toUtf8());

        TextCompareDialog wrapDlg(wrapL, wrapR);
        wrapDlg.resize(960, 620);
        wrapDlg.show();
        wrapDlg.recompare();
        failures += !require(QTest::qWaitFor([&wrapDlg]() { return !wrapDlg.isComparisonRunning(); }, 5000),
                             "soft-wrap sync fixture comparison should finish");
        auto* wLeft = wrapDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* wRight = wrapDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
        auto* wWrapAct = wrapDlg.findChild<QAction*>(QStringLiteral("textWordWrapAction"));
        failures += !require(wLeft && wRight && wWrapAct, "soft-wrap controls should exist");
        wWrapAct->setChecked(true);
        QTest::qWait(80);
        app.processEvents();
        const QTextBlock bR0 = wRight->document()->findBlockByNumber(0);
        const QTextBlock bL1 = wLeft->document()->findBlockByNumber(1);
        const QTextBlock bR1 = wRight->document()->findBlockByNumber(1);
        const int rightRow0Lines = bR0.layout() ? bR0.layout()->lineCount() : 1;
        const int topL1 = wLeft->cursorRect(QTextCursor(bL1)).top();
        const int topR1 = wRight->cursorRect(QTextCursor(bR1)).top();
        const int leftMaxScroll = wLeft->verticalScrollBar()->maximum();
        const int rightMaxScroll = wRight->verticalScrollBar()->maximum();
        // Scroll to bottom on the shorter-wrapped Left pane and verify last row (block 19) is visible and aligned
        const QTextBlock bL19 = wLeft->document()->findBlockByNumber(19);
        const QTextBlock bR19 = wRight->document()->findBlockByNumber(19);
        wLeft->verticalScrollBar()->setValue(qMin(leftMaxScroll, rightMaxScroll));
        app.processEvents();
        const int topL19 = wLeft->cursorRect(QTextCursor(bL19)).top();
        const int topR19 = wRight->cursorRect(QTextCursor(bR19)).top();
        const bool wrapSyncOk = rightRow0Lines >= 2
            && qAbs(topL1 - topR1) <= 2
            && leftMaxScroll > 0 && rightMaxScroll > 0
            && topL19 >= 0 && topL19 < wLeft->viewport()->height()
            && qAbs(topL19 - topR19) <= 2;
        failures += !require(wrapSyncOk,
                             "soft-wrap visual height sync must align top/bottom rows and keep last wrapped block reachable via matching scroll range");
        wrapDlg.hide();
    }

    // v6.6.0-1 Track 3 regressions: multi-line /* */ syntax highlight no crash, super-long JS truncation,
    // Windows-1252 equal file visible + accurate encoding + non-overlapping gutter, and manual encoding switch.
    {
        const QString jsL = directory.filePath(QStringLiteral("minified_l.js"));
        const QString jsR = directory.filePath(QStringLiteral("minified_r.js"));
        const QByteArray longBody = QByteArray("var a=1;").repeated(7000);
        writeFile(jsL, "/*\n * license line\n */\n" + longBody + "var end=1;\n");
        writeFile(jsR, "/*\n * license line\n */\n" + longBody + "var end=2;\n");

        TextCompareDialog jsDlg(jsL, jsR);
        jsDlg.resize(960, 620);
        jsDlg.show();
        jsDlg.recompare();
        failures += !require(QTest::qWaitFor([&jsDlg]() { return !jsDlg.isComparisonRunning(); }, 5000),
                             "multi-line block comment + 56KB single-line JS comparison should finish cleanly without crash");
        app.processEvents();
        auto* jsLeft = jsDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* jsLineArea = jsDlg.findChild<QWidget*>(QStringLiteral("textLeftLineNumbers"));
        failures += !require(jsLeft && jsLeft->isReadOnly()
                             && jsLeft->toPlainText().contains(QString::fromUtf8("预览已截断"))
                             && jsLeft->document()->blockCount() >= 4,
                             "super-long JS preview should truncate safely in read-only mode");
        failures += !require(jsLineArea && jsLeft
                             && jsLineArea->geometry().right() < jsLeft->viewport()->geometry().left(),
                             "line number gutter must not overlap viewport text edge under production QSS");
        jsDlg.hide();

        // Equal Windows-1252 file must render text (not blank placeholder) and report Windows-1252 (not UTF-8)
        const QString w1252L = directory.filePath(QStringLiteral("win1252_l.log"));
        const QString w1252R = directory.filePath(QStringLiteral("win1252_r.log"));
        const QByteArray w1252Bytes("caf\xE9 100\xB0" "C \x93" "ok\x94\r\nline two\r\n");
        writeFile(w1252L, w1252Bytes);
        writeFile(w1252R, w1252Bytes);
        TextCompareDialog wDlg(w1252L, w1252R);
        wDlg.resize(960, 620);
        wDlg.show();
        wDlg.recompare();
        failures += !require(QTest::qWaitFor([&wDlg]() { return !wDlg.isComparisonRunning(); }, 5000),
                             "equal Windows-1252 comparison should finish");
        app.processEvents();
        auto* wLeft = wDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        auto* wEnc = wDlg.findChild<QLabel*>(QStringLiteral("textEncodingCapsule"));
        auto* wMeta = wDlg.findChild<QLabel*>(QStringLiteral("textLeftMetadata"));
        auto* wState = wDlg.findChild<QLabel*>(QStringLiteral("textComparisonState"));
        failures += !require(wLeft && !wLeft->toPlainText().isEmpty()
                             && wLeft->toPlainText().contains(QString::fromUtf8("café"))
                             && wState && wState->text() == QString::fromUtf8("相同")
                             && wEnc && wEnc->text() == QStringLiteral("Windows-1252")
                             && wMeta && wMeta->text().contains(QStringLiteral("Windows-1252")),
                             "equal Windows-1252 file must display decoded content and report Windows-1252 encoding");

        // Manual encoding switcher should override encoding, recompare, and round-trip via workflowSessionState
        auto* encBtn = wDlg.findChild<QToolButton*>(QStringLiteral("textEncodingButton"));
        auto* forceGb = wDlg.findChild<QAction*>(QStringLiteral("textEncodingBothGb18030"));
        failures += !require(encBtn && forceGb, "manual encoding switcher button and actions should exist");
        forceGb->trigger();
        failures += !require(QTest::qWaitFor([&wDlg]() { return !wDlg.isComparisonRunning(); }, 5000),
                             "manual encoding override should trigger recompare");
        app.processEvents();
        const QJsonObject encState = wDlg.workflowSessionState();
        failures += !require(wEnc && wEnc->text() == QStringLiteral("GB18030")
                             && encState.value(QStringLiteral("textLeftEncoding")).toString()
                                 == QStringLiteral("gb18030")
                             && encState.value(QStringLiteral("textRightEncoding")).toString()
                                 == QStringLiteral("gb18030"),
                             "manual encoding override should update capsule and persist in session state");
        TextCompareDialog wRestored{QString(), QString()};
        QString encErr;
        failures += !require(wRestored.restoreWorkflowSessionState(encState, &encErr)
                             && wRestored.sessionState().options.leftEncodingOverride
                                 == QStringLiteral("gb18030"),
                             "restoreWorkflowSessionState should round-trip manual encoding overrides");
        wDlg.hide();
    }

    // v6.9.0-1: Regex capture-group replacement ($1/$2/\t) in TextCompareDialog & External Converter menu action
    {
        const QString rxL = directory.filePath(QStringLiteral("regex_rep_l.txt"));
        const QString rxR = directory.filePath(QStringLiteral("regex_rep_r.txt"));
        writeFile(rxL, QByteArray("user_101=alice\nuser_202=bob\n"));
        writeFile(rxR, QByteArray("user_101=alice\nuser_202=bob\n"));
        TextCompareDialog rxDlg(rxL, rxR);
        rxDlg.resize(960, 600);
        rxDlg.show();
        rxDlg.recompare();
        failures += !require(QTest::qWaitFor([&rxDlg]() { return !rxDlg.isComparisonRunning(); }, 5000),
                             "regex replace dialog comparison should finish");
        app.processEvents();
        auto* extAct = rxDlg.findChild<QAction*>(QStringLiteral("textExternalConverterAction"));
        auto* findEdit = rxDlg.findChild<QLineEdit*>(QStringLiteral("textFindEdit"));
        auto* repEdit = rxDlg.findChild<QLineEdit*>(QStringLiteral("textReplaceEdit"));
        auto* rxCheck = rxDlg.findChild<QCheckBox*>(QStringLiteral("textFindRegex"));
        auto* repAllBtn = rxDlg.findChild<QPushButton*>(QStringLiteral("textReplaceAllButton"));
        auto* rxLeft = rxDlg.findChild<QPlainTextEdit*>(QStringLiteral("textLeftPreview"));
        failures += !require(extAct && findEdit && repEdit && rxCheck && repAllBtn && rxLeft,
                             "external converter action and find/replace controls must exist");
        if (findEdit && repEdit && rxCheck && repAllBtn && rxLeft) {
            rxLeft->setFocus();
            rxCheck->setChecked(true);
            findEdit->setText(QStringLiteral("user_(\\d+)=(\\w+)"));
            repEdit->setText(QStringLiteral("$2:$1"));
            repAllBtn->click();
            app.processEvents();
            failures += !require(rxLeft->toPlainText().contains(QStringLiteral("alice:101"))
                                     && rxLeft->toPlainText().contains(QStringLiteral("bob:202")),
                                 "TextCompareDialog regex replace must expand $1/$2 capture groups");
        }
        // BC5-style center splitter: 2 resizable panes with 18px TextDiffGutter embedded in handle(1) & hidden left VScrollBar
        auto* paneSplitter = rxDlg.findChild<QSplitter*>(QStringLiteral("textPaneSplitter"));
        auto* centerGutter = rxDlg.findChild<QWidget*>(QStringLiteral("textCenterGutter"));
        failures += !require(paneSplitter && paneSplitter->count() == 2
                                 && centerGutter && paneSplitter->handle(1)
                                 && paneSplitter->handle(1)->isAncestorOf(centerGutter)
                                 && rxLeft && rxLeft->verticalScrollBarPolicy() == Qt::ScrollBarAlwaysOff,
                             "textPaneSplitter must have 2 panes, embed textCenterGutter in handle(1), and hide left redundant scrollbar");
        if (paneSplitter && paneSplitter->count() == 2) {
            paneSplitter->setSizes({640, 260});
            app.processEvents();
            failures += !require(paneSplitter->widget(0)->width() > paneSplitter->widget(1)->width() + 200,
                                 "dragging/resizing textPaneSplitter must dynamically resize left and right panes");
        }
        // v7.0.0-1: Bottom detail bar word-level inline copy (A->B) with undo support
        {
            const QString wL = directory.filePath(QStringLiteral("word_copy_l.txt"));
            const QString wR = directory.filePath(QStringLiteral("word_copy_r.txt"));
            writeFile(wL, QByteArray("alpha beta gamma\n"));
            writeFile(wR, QByteArray("alpha DELTA gamma\n"));
            TextCompareDialog wDlg(wL, wR);
            wDlg.resize(960, 600);
            wDlg.show();
            wDlg.recompare();
            failures += !require(QTest::qWaitFor([&wDlg]() { return !wDlg.isComparisonRunning(); }, 5000),
                                 "word-copy dialog comparison should finish");
            app.processEvents();
            auto* copyWordL2R = wDlg.findChild<QToolButton*>(QStringLiteral("textCopyInlineLeftToRightButton"));
            auto* wRight = wDlg.findChild<QPlainTextEdit*>(QStringLiteral("textRightPreview"));
            failures += !require(copyWordL2R && copyWordL2R->isEnabled() && wRight,
                                 "textCopyInlineLeftToRightButton should be enabled on inline diff row");
            if (copyWordL2R && wRight) {
                copyWordL2R->click();
                app.processEvents();
                failures += !require(wRight->toPlainText().contains(QStringLiteral("alpha beta gamma")),
                                     "clicking word A->B should replace only the differing word on right side");
                wRight->undo();
                app.processEvents();
                failures += !require(wRight->toPlainText().contains(QStringLiteral("alpha DELTA gamma")),
                                     "Ctrl+Z undo should cleanly revert word-level inline copy");
            }
            wDlg.hide();
        }
        // v7.0.0-2: Native structured semantic tree view (YAML/TOML/JSON/XML/INI), merge, undo/redo, atomic GB18030/UTF-8 save
        {
            const QString yL = directory.filePath(QStringLiteral("sem_left.yaml"));
            const QString yR = directory.filePath(QStringLiteral("sem_right.yaml"));
            writeFile(yL, QByteArray("name: alpha\nport: 8080\ntitle: \"\xE4\xB8\xAD\xE6\x96\x87\"\n"));
            writeFile(yR, QByteArray("# keep right comment\nport: 9090 # keep inline\ntitle: \"\xE4\xB8\xAD\xE6\x96\x87\"\nname: alpha\n"));
            TextCompareDialog sDlg(yL, yR);
            sDlg.resize(1100, 680);
            sDlg.show();
            sDlg.recompare();
            failures += !require(QTest::qWaitFor([&sDlg]() { return !sDlg.isComparisonRunning(); }, 5000),
                                 "semantic YAML dialog comparison should finish");
            app.processEvents();
            auto* treeToggle = sDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* treeView = sDlg.findChild<QTreeView*>(QStringLiteral("structuredDiffTree"));
            auto* nextBtn = sDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* pathEdit = sDlg.findChild<QLineEdit*>(QStringLiteral("structuredSelectedPath"));
            auto* mergeL2R = sDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            auto* undoBtn = sDlg.findChild<QToolButton*>(QStringLiteral("structuredUndoBtn"));
            auto* redoBtn = sDlg.findChild<QToolButton*>(QStringLiteral("structuredRedoBtn"));
            auto* summaryLbl = sDlg.findChild<QLabel*>(QStringLiteral("structuredTreeSummary"));
            failures += !require(treeToggle && treeView && nextBtn && pathEdit && mergeL2R && undoBtn && redoBtn,
                                 "StructuredTreePanel controls must exist in TextCompareDialog");
            if (treeToggle && nextBtn && pathEdit && mergeL2R && undoBtn && redoBtn && summaryLbl) {
                treeToggle->click();
                app.processEvents();
                failures += !require(summaryLbl->text().contains(QStringLiteral("1")),
                                     "YAML semantic tree should ignore key order and report exactly 1 diff (port)");
                nextBtn->click();
                app.processEvents();
                failures += !require(pathEdit->text() == QStringLiteral("$.port"),
                                     "Next diff in semantic tree should select $.port JSONPath");
                mergeL2R->click();
                app.processEvents();
                failures += !require(sDlg.hasUnsavedChanges()
                                         && summaryLbl->text().contains(QString::fromUtf8("语义完全相同")),
                                     "Node A->B merge must mark dialog dirty and eliminate the semantic diff");
                undoBtn->click();
                app.processEvents();
                failures += !require(!sDlg.hasUnsavedChanges() && summaryLbl->text().contains(QStringLiteral("1")),
                                     "Undo must revert semantic merge and clear dirty flag");
                redoBtn->click();
                app.processEvents();
                failures += !require(sDlg.hasUnsavedChanges() && sDlg.saveUnsavedChanges(),
                                     "Redo + saveUnsavedChanges must persist merged YAML atomically");
                QFile checkR(yR);
                const bool openedCheckR = checkR.open(QIODevice::ReadOnly);
                const QString savedText = openedCheckR ? QString::fromUtf8(checkR.readAll()) : QString();
                failures += !require(openedCheckR
                                         && savedText.contains(QStringLiteral("port: 8080"))
                                         && savedText.contains(QStringLiteral("# keep right comment"))
                                         && savedText.contains(QStringLiteral("# keep inline"))
                                         && savedText.contains(QString::fromUtf8("中文")),
                                     "Saved YAML must contain merged port 8080 and preserve comments and UTF-8 Chinese text");
                treeToggle->click();
                app.processEvents();
            }
            sDlg.hide();
        }
        // v7.1.0-1: Multi-document YAML slot switching & lossless untouched-document save
        {
            const QString myL = directory.filePath(QStringLiteral("multi_left.yaml"));
            const QString myR = directory.filePath(QStringLiteral("multi_right.yaml"));
            writeFile(myL, QByteArray(
                "kind: Service\nmetadata:\n  name: db\n---\nkind: Deployment\nmetadata:\n  name: web\nreplicas: 3\n"));
            writeFile(myR, QByteArray(
                "# untouched doc 1\nkind: Service\nmetadata:\n  name: db\n---\nkind: Deployment\nmetadata:\n  name: web\nreplicas: 1 # old\n"));
            TextCompareDialog mDlg(myL, myR);
            mDlg.resize(1100, 680);
            mDlg.show();
            mDlg.recompare();
            failures += !require(QTest::qWaitFor([&mDlg]() { return !mDlg.isComparisonRunning(); }, 5000),
                                 "multi-doc YAML comparison should finish");
            app.processEvents();
            auto* mToggle = mDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* docCombo = mDlg.findChild<QComboBox*>(QStringLiteral("structuredYamlDocCombo"));
            auto* mNext = mDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* mMerge = mDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            if (mToggle && docCombo && mNext && mMerge) {
                mToggle->click();
                app.processEvents();
                failures += !require(docCombo->isVisible() && docCombo->count() == 2,
                                     "Multi-doc YAML must display slot combo with 2 documents");
                docCombo->setCurrentIndex(1);
                app.processEvents();
                mNext->click();
                app.processEvents();
                mMerge->click();
                app.processEvents();
                failures += !require(mDlg.saveUnsavedChanges(),
                                     "Saving merged multi-doc YAML slot must succeed");
                QFile checkM(myR);
                const bool okM = checkM.open(QIODevice::ReadOnly);
                const QString mSaved = okM ? QString::fromUtf8(checkM.readAll()) : QString();
                failures += !require(okM
                                         && mSaved.contains(QStringLiteral("# untouched doc 1"))
                                         && mSaved.contains(QStringLiteral("replicas: 3"))
                                         && mSaved.contains(QStringLiteral("# old")),
                                     "Multi-doc YAML save must preserve untouched doc 1 and doc 2 inline comment");
            }
            mDlg.hide();
        }

        // v7.1.0-4 audit regressions: (1) array deletion undo/redo preserves sibling, (2) asymmetric multi-doc YAML save
        {
            const QString arrL = directory.filePath(QStringLiteral("del_undo_l.json"));
            const QString arrR = directory.filePath(QStringLiteral("del_undo_r.json"));
            writeFile(arrL, QByteArray("[\"a\", \"b\"]\n"));
            writeFile(arrR, QByteArray("[\"a\", \"b\", \"c\", \"d\"]\n"));
            TextCompareDialog uDlg(arrL, arrR);
            uDlg.resize(1100, 680);
            uDlg.show();
            uDlg.recompare();
            failures += !require(QTest::qWaitFor([&uDlg]() { return !uDlg.isComparisonRunning(); }, 5000),
                                 "array delete undo comparison should finish");
            app.processEvents();
            auto* uToggle = uDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* uNext = uDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* uMerge = uDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            auto* uUndo = uDlg.findChild<QToolButton*>(QStringLiteral("structuredUndoBtn"));
            auto* uRedo = uDlg.findChild<QToolButton*>(QStringLiteral("structuredRedoBtn"));
            if (uToggle && uNext && uMerge && uUndo && uRedo) {
                uToggle->click();
                app.processEvents();
                auto* uPanel = uDlg.findChild<StructuredTreePanel*>();
                failures += !require(uPanel && uPanel->selectNodeByPath(QStringLiteral("$[2]")),
                                     "must be able to select $[2] (\"c\") with following sibling \"d\"");
                app.processEvents();
                uMerge->click();
                app.processEvents();
                uUndo->click();
                app.processEvents();
                failures += !require(uDlg.saveUnsavedChanges() || !uDlg.hasUnsavedChanges(),
                                     "after undo of array deletion right side should be clean or savable");
                QString restoredJson;
                if (uPanel && uPanel->serializedText(true, &restoredJson)) {
                    failures += !require(restoredJson.contains(QStringLiteral("\"c\""))
                                             && restoredJson.contains(QStringLiteral("\"d\"")),
                                         qPrintable(QStringLiteral("undo of array element deletion must restore deleted item without overwriting sibling (got=%1)").arg(restoredJson)));
                }
                uRedo->click();
                app.processEvents();
                QString redoneJson;
                if (uPanel && uPanel->serializedText(true, &redoneJson)) {
                    failures += !require(!redoneJson.contains(QStringLiteral("\"c\""))
                                             && redoneJson.contains(QStringLiteral("\"d\"")),
                                         qPrintable(QStringLiteral("redo of array element deletion must remove target while preserving sibling (got=%1, canUndo=%2, canRedo=%3, sel=%4)").arg(redoneJson).arg(uPanel->canUndo()).arg(uPanel->canRedo()).arg(uPanel->selectedPath())));
                }
            }
            uDlg.hide();

            const QString amL = directory.filePath(QStringLiteral("asym_left.yaml"));
            const QString amR = directory.filePath(QStringLiteral("asym_right.yaml"));
            writeFile(amL, QByteArray("name: one\nval: 2\n---\nname: two\nval: 99\n"));
            writeFile(amR, QByteArray("name: one\nval: 1\n"));
            TextCompareDialog aDlg(amL, amR);
            aDlg.resize(1100, 680);
            aDlg.show();
            aDlg.recompare();
            failures += !require(QTest::qWaitFor([&aDlg]() { return !aDlg.isComparisonRunning(); }, 5000),
                                 "asymmetric multi-doc YAML comparison should finish");
            app.processEvents();
            auto* aToggle = aDlg.findChild<QToolButton*>(QStringLiteral("textStructuredTreeToggle"));
            auto* aDoc = aDlg.findChild<QComboBox*>(QStringLiteral("structuredYamlDocCombo"));
            auto* aNext = aDlg.findChild<QToolButton*>(QStringLiteral("structuredNextDiffBtn"));
            auto* aMerge = aDlg.findChild<QToolButton*>(QStringLiteral("structuredMergeL2RBtn"));
            if (aToggle && aDoc && aNext && aMerge) {
                aToggle->click();
                app.processEvents();
                auto* aPanel = aDlg.findChild<StructuredTreePanel*>();
                aDoc->setCurrentIndex(1);
                app.processEvents();
                failures += !require(aPanel && aPanel->selectNodeByPath(QStringLiteral("$")),
                                     "must be able to select root $ in asymmetric multi-doc YAML doc 2");
                app.processEvents();
                aMerge->click();
                app.processEvents();
                failures += !require(aDlg.saveUnsavedChanges(),
                                     "first save of asymmetric multi-doc YAML doc 2 must succeed");
                aDoc->setCurrentIndex(0);
                app.processEvents();
                aNext->click();
                app.processEvents();
                aMerge->click();
                app.processEvents();
                failures += !require(aDlg.saveUnsavedChanges(),
                                     "second save of asymmetric multi-doc YAML doc 1 must succeed");
                QFile checkA(amR);
                const bool okA = checkA.open(QIODevice::ReadOnly);
                const QString aSaved = okA ? QString::fromUtf8(checkA.readAll()) : QString();
                failures += !require(okA
                                         && aSaved.contains(QStringLiteral("val: 2"))
                                         && aSaved.contains(QStringLiteral("name: two"))
                                         && aSaved.contains(QStringLiteral("val: 99")),
                                     qPrintable(QStringLiteral("asymmetric multi-doc YAML second save must NOT wipe previously saved doc 2 (got=%1)").arg(aSaved)));
            }
            aDlg.hide();
        }

        // v7.1.0-3: compact Text metadata strip toggle + session persistence
        {
            TextCompareDialog infoDlg(rxL, rxR);
            infoDlg.resize(1280, 760);
            infoDlg.show();
            app.processEvents();
            auto* infoToggle = infoDlg.findChild<QToolButton*>(QStringLiteral("textFileInfoToggle"));
            auto* infoAction = infoDlg.findChild<QAction*>(QStringLiteral("textFileInfoAction"));
            auto* infoPanel = infoDlg.findChild<QWidget*>(QStringLiteral("textFileInfoPanel"));
            failures += !require(infoToggle && infoAction && infoPanel,
                                 "TextCompareDialog must expose compact file info toggle, action, and panel");
            if (infoToggle && infoAction && infoPanel) {
                const bool initialChecked = infoAction->isChecked();
                infoToggle->click();
                app.processEvents();
                failures += !require(infoAction->isChecked() == !initialChecked
                                         && infoPanel->isVisible() == !initialChecked,
                                     "textFileInfoToggle must sync action and metadata panel visibility");
                const QJsonObject savedInfoState = infoDlg.workflowSessionState();
                failures += !require(savedInfoState.value(QStringLiteral("textShowFileInfo")).toBool() == !initialChecked,
                                     "workflowSessionState must persist textShowFileInfo");
                TextCompareDialog infoRestoreDlg(QString{}, QString{});
                QString restoreErr;
                failures += !require(infoRestoreDlg.restoreWorkflowSessionState(savedInfoState, &restoreErr),
                                     "restoreWorkflowSessionState should restore textShowFileInfo");
                auto* restoredAct = infoRestoreDlg.findChild<QAction*>(QStringLiteral("textFileInfoAction"));
                failures += !require(restoredAct && restoredAct->isChecked() == !initialChecked,
                                     "restored TextCompareDialog must preserve textShowFileInfo toggle");
            }
            infoDlg.hide();
        }
        rxDlg.hide();
    }

    if (failures == 0) {
        std::cout << "All text compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
