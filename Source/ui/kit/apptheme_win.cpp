#include "apptheme_dialogs.h"
#include "apptheme_internal.h"

#include <QGuiApplication>
#include <QLibrary>
#include <QWidget>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace apptheme {

#ifdef Q_OS_WIN
namespace detail {

quint32 windowsBuildNumber()
{
    static const quint32 build = []() -> quint32 {
        using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOEXW*);
        QLibrary ntdll(QStringLiteral("ntdll"));
        auto* getVer = reinterpret_cast<RtlGetVersionFn>(ntdll.resolve("RtlGetVersion"));
        if (!getVer) {
            return 0;
        }
        OSVERSIONINFOEXW info = {};
        info.dwOSVersionInfoSize = sizeof(info);
        if (getVer(&info) == 0) {
            return static_cast<quint32>(info.dwBuildNumber);
        }
        return 0;
    }();
    return build;
}

void applyPopupFrame(QWidget* popup, bool dark)
{
    if (!popup || !popup->testAttribute(Qt::WA_WState_Created)
        || QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(popup->winId());
    if (!hwnd) {
        return;
    }
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmSetWindowAttributeFn>(
            dwm.resolve("DwmSetWindowAttribute"));
    }();
    if (!setAttr) {
        return;
    }
    const BOOL value = dark ? TRUE : FALSE;
    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaUseImmersiveDarkModeLegacy = 19;
    if (FAILED(setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &value, sizeof(value)))) {
        setAttr(hwnd, kDwmwaUseImmersiveDarkModeLegacy, &value, sizeof(value));
    }
    if (windowsBuildNumber() >= 22000) {
        constexpr DWORD kDwmwaWindowCornerPreference = 33;
        constexpr DWORD kDwmwcpRound = 2;
        const DWORD corner = kDwmwcpRound;
        setAttr(hwnd, kDwmwaWindowCornerPreference, &corner, sizeof(corner));

        const Tokens tk = tokens(dark);
        const QColor borderRgb = blendOver(tk.borderStrong, tk.elevated);
        constexpr DWORD kDwmwaBorderColor = 34;
        const COLORREF borderColor = RGB(borderRgb.red(), borderRgb.green(), borderRgb.blue());
        setAttr(hwnd, kDwmwaBorderColor, &borderColor, sizeof(borderColor));
    }
}

} // namespace detail
#endif

void applyWindowFrame(QWidget* window, bool dark)
{
#ifdef Q_OS_WIN
    if (!window || !window->testAttribute(Qt::WA_WState_Created)) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmSetWindowAttributeFn>(
            dwm.resolve("DwmSetWindowAttribute"));
    }();
    if (!setAttr) {
        return;
    }
    const BOOL value = dark ? TRUE : FALSE;
    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaUseImmersiveDarkModeLegacy = 19;
    if (FAILED(setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &value, sizeof(value)))) {
        setAttr(hwnd, kDwmwaUseImmersiveDarkModeLegacy, &value, sizeof(value));
    }
    if (detail::windowsBuildNumber() >= 22000) {
        constexpr DWORD kDwmwaWindowCornerPreference = 33;
        constexpr DWORD kDwmwcpRound = 2;
        const DWORD corner = kDwmwcpRound;
        setAttr(hwnd, kDwmwaWindowCornerPreference, &corner, sizeof(corner));
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(dark);
#endif
}

void applyMainChrome(QWidget* window, bool dark)
{
    applyWindowFrame(window, dark);
#ifdef Q_OS_WIN
    if (!window || !window->testAttribute(Qt::WA_WState_Created)
        || QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    const quint32 build = detail::windowsBuildNumber();
    if (build < 22000) {
        return;
    }
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    struct DwmMargins {
        int cxLeftWidth;
        int cxRightWidth;
        int cyTopHeight;
        int cyBottomHeight;
    };
    using DwmExtendFrameFn = HRESULT(WINAPI*)(HWND, const DwmMargins*);
    static DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmSetWindowAttributeFn>(
            dwm.resolve("DwmSetWindowAttribute"));
    }();
    static DwmExtendFrameFn extendFrame = []() -> DwmExtendFrameFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmExtendFrameFn>(
            dwm.resolve("DwmExtendFrameIntoClientArea"));
    }();
    if (setAttr) {
        const Tokens tk = tokens(dark);
        // DWMWA_BORDER_COLOR requires an opaque RGB color; composite hairline alpha over canvas.
        const QColor borderRgb = blendOver(tk.border, tk.canvas);
        constexpr DWORD kDwmwaBorderColor = 34;
        const COLORREF borderColor = RGB(borderRgb.red(), borderRgb.green(), borderRgb.blue());
        setAttr(hwnd, kDwmwaBorderColor, &borderColor, sizeof(borderColor));
        if (build >= 22621) {
            // Mica Alt (Tabbed) is intentionally confined to the top chrome margin below.
            constexpr DWORD kDwmwaSystemBackdropType = 38;
            constexpr DWORD kDwmsbtTabbedWindow = 4;
            const DWORD backdrop = kDwmsbtTabbedWindow;
            setAttr(hwnd, kDwmwaSystemBackdropType, &backdrop, sizeof(backdrop));
        }
    }
    if (extendFrame) {
        const DwmMargins margins{0, 0, 1, 0};
        extendFrame(hwnd, &margins);
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(dark);
#endif
}

} // namespace apptheme
