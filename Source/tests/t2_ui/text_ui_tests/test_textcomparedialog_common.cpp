#include "test_textcomparedialog.h"

namespace textui_test {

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
                      int fontWeight)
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

bool saveParityCapture(QApplication& app,
                       QWidget& widget,
                       const QString& stem,
                       bool captureWindowFrame,
                       QToolButton* overflow)
{
    const QString textCaptureDir = qEnvironmentVariable("TEXT_INLINE_CAPTURE_DIR");
    if (textCaptureDir.isEmpty()) {
        return true;
    }
    const QString captureSuffix = qEnvironmentVariable("TEXT_UI_CAPTURE_SUFFIX", "100");
    const int expectedCaptureWidth = qEnvironmentVariableIntValue("TEXT_UI_EXPECTED_WIDTH");
    const int expectedCaptureHeight = qEnvironmentVariableIntValue("TEXT_UI_EXPECTED_HEIGHT");
    if (captureWindowFrame && expectedCaptureWidth > 0 && expectedCaptureHeight > 0) {
#ifdef Q_OS_WIN
        const HWND window = reinterpret_cast<HWND>(widget.winId());
        for (int attempt = 0; attempt < 2; ++attempt) {
            const QRect visibleFrame = visibleWindowFrame(widget);
            RECT windowBounds = {};
            if (!visibleFrame.isValid() || !GetWindowRect(window, &windowBounds)) {
                break;
            }
            const int width = windowBounds.right - windowBounds.left
                + expectedCaptureWidth - visibleFrame.width();
            const int height = windowBounds.bottom - windowBounds.top
                + expectedCaptureHeight - visibleFrame.height();
            if (visibleFrame.size() == QSize(expectedCaptureWidth, expectedCaptureHeight)) {
                break;
            }
            SetWindowPos(window, nullptr, 0, 0, width, height,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            app.processEvents();
        }
#else
        const qreal ratio = widget.devicePixelRatioF();
        const QSize sizeDelta(
            qRound((expectedCaptureWidth - widget.frameGeometry().width()) / ratio),
            qRound((expectedCaptureHeight - widget.frameGeometry().height()) / ratio));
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
    if (captureWindowFrame && overflow && stem == QStringLiteral("V3.34_TEXT_COMPARE")) {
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
    if (captureWindowFrame && qEnvironmentVariableIsSet("TEXT_UI_CAPTURE_LIGHT")) {
        const QImage image = capture.toImage();
        bool hasLightPixel = false;
        for (int y = 0; y < image.height() && !hasLightPixel; y += 8) {
            const QRgb* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = 0; x < image.width(); x += 8) {
                if (qRed(row[x]) > 64 || qGreen(row[x]) > 64 || qBlue(row[x]) > 64) {
                    hasLightPixel = true;
                    break;
                }
            }
        }
        if (!hasLightPixel) {
            std::cerr << "Capture content mismatch: light window is blank" << std::endl;
            return false;
        }
    }
    return capture.save(textCaptureDir + QLatin1Char('/') + stem
                        + QLatin1Char('_') + captureSuffix + QStringLiteral(".png"));
}

} // namespace textui_test
