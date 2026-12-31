#include "apptheme.h"
#include "apptheme_internal.h"

#include <QColor>
#include <QPair>
#include <QString>
#include <QtGlobal>

static void ensureQssIconsResource()
{
    static const bool ok = []() {
        Q_INIT_RESOURCE(qss_icons);
        return true;
    }();
    Q_UNUSED(ok);
}

namespace apptheme {

QString buildStyleSheet(bool dark)
{
    struct QssCacheSlot {
        quint64 version = 0;
        QString qss;
    };
    static QssCacheSlot cache[2];
    const int slot = dark ? 1 : 0;
    const quint64 currentVer = detail::styleCacheVersion();
    if (cache[slot].version == currentVer && !cache[slot].qss.isEmpty()) {
        return cache[slot].qss;
    }

    ensureQssIconsResource();
    const Tokens tk = tokens(dark);
    const QColor hoverSurface = tk.hoverSurface;
    const QColor pressedSurface = tk.pressedSurface;
    const QColor selectBg = detail::blendColors(tk.surface, tk.accent, dark ? 0.34 : 0.22);
    const QColor inactiveSelectBg = detail::blendColors(tk.surface, tk.textPrimary, dark ? 0.14 : 0.10);
    const QColor tabBarBg = tk.sidebar;
    const QColor altRowBg = tk.altRow;
    const QColor scrollHandle = dark ? QColor(255, 255, 255, 58) : QColor(0, 0, 0, 48);
    const QColor scrollHover = dark ? QColor(255, 255, 255, 118) : QColor(0, 0, 0, 102);
    const QColor scrollPressed = dark ? QColor(255, 255, 255, 158) : QColor(0, 0, 0, 140);
    const QColor progressChunk = dark
        ? detail::blendColors(tk.surface, tk.accentFill, 0.72)
        : detail::blendColors(tk.surface, tk.accent, 0.30);
    const QColor accentText = tk.accentText;
    const QColor primaryFg = QColor(Qt::white);
    const QColor cancelBg = dark ? tk.danger.darker(125) : tk.dangerText;
    const QColor cancelFg = QColor(Qt::white);
    const QColor dangerBg = tk.dangerBg;
    const QColor dangerHover = tk.dangerHover;
    const QColor dangerPressed = tk.dangerPressed;
    const QColor dangerBorder = tk.dangerBorder;
    const QColor warningBg = tk.warningBg;
    const QColor warningBorder = tk.warningBorder;
    const QColor successBg = tk.successBg;
    const QColor successBorder = tk.successBorder;
    const QColor grooveBg = tk.controlTrack;
    const QColor sliderHandle = dark ? tk.textPrimary : tk.surface;
    const QColor sliderBorder = tk.edgeShadow;
    const QColor btnTopEdge = dark ? tk.edgeLight : tk.border;
    const QColor btnBottomEdge = dark ? tk.border : tk.edgeShadow;
    const QColor pillShadowEdge = tk.border;

    const QString chevronDown = dark ? QStringLiteral(":/bfc_qss/chevron_down_dark.svg")
                                     : QStringLiteral(":/bfc_qss/chevron_down_light.svg");
    const QString chevronUp = dark ? QStringLiteral(":/bfc_qss/chevron_up_dark.svg")
                                   : QStringLiteral(":/bfc_qss/chevron_up_light.svg");
    const QString chevronRight = dark ? QStringLiteral(":/bfc_qss/chevron_right_dark.svg")
                                      : QStringLiteral(":/bfc_qss/chevron_right_light.svg");

    QString qss = QStringLiteral(
        "QMainWindow, QDialog, QWidget[compareShellPage=\"true\"] { background: {{CANVAS}}; color: {{TEXT_PRIMARY}}; }"
        "QToolTip { background: {{ELEVATED}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 6px; padding: 4px 8px; }"
        "QMenuBar { background: {{CANVAS}}; color: {{TEXT_PRIMARY}}; border-bottom: 1px solid {{BORDER}}; padding: 1px 6px; }"
        "QMenuBar::item { padding: 2px 8px; border-radius: 4px; background: transparent; }"
        "QMenuBar::item:selected { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QTabWidget::pane { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 10px; }"
        "QTabBar::tab { background: transparent; color: {{TEXT_SECONDARY}}; border: 0; border-radius: 6px; padding: 5px 12px; margin: 2px; }"
        "QTabBar::tab:hover { color: {{TEXT_PRIMARY}}; background: {{HOVER}}; }"
        "QTabBar::tab:selected { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QTextEdit, QPlainTextEdit, QTextBrowser { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER}}; border-radius: 8px; padding: 5px; selection-background-color: {{ACCENT_SOFT}}; selection-color: {{TEXT_PRIMARY}}; }"
        "QTextEdit:focus, QPlainTextEdit:focus { border: 1px solid {{ACCENT}}; }"
        "QTextEdit[frameShape=\"0\"], QPlainTextEdit[frameShape=\"0\"], QTextBrowser[frameShape=\"0\"] { border: 0; border-radius: 0px; padding: 0px; }"
        "QTextEdit[frameShape=\"0\"]:focus, QPlainTextEdit[frameShape=\"0\"]:focus, QTextBrowser[frameShape=\"0\"]:focus { border: 0; }"
        "QPlainTextEdit[flushViewport=\"true\"], QPlainTextEdit#textLeftPreview, QPlainTextEdit#textRightPreview { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 0; border-radius: 0px; padding: 0px; }"
        "QPlainTextEdit[flushViewport=\"true\"]:focus, QPlainTextEdit#textLeftPreview:focus, QPlainTextEdit#textRightPreview:focus { border: 0; }"
        "QToolBar { background: {{CANVAS}}; border: 0; border-bottom: 1px solid {{BORDER}}; spacing: 4px; padding: 4px 8px; }"
        "QToolBar::separator { width: 1px; background: {{BORDER}}; margin: 4px 5px; }"
        "QWidget QToolButton { min-height: 24px; border: 1px solid {{BORDER}}; border-radius: 6px; padding: 2px 8px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; }"
        "QWidget QToolButton[popupMode=\"1\"] { padding-right: 22px; }"
        "QWidget QToolButton[popupMode=\"2\"] { padding-right: 18px; }"
        "QToolButton::menu-indicator { image: url({{CHEVRON_DOWN}}); width: 10px; height: 10px; subcontrol-position: right center; subcontrol-origin: padding; right: 5px; }"
        "QWidget QToolButton:hover:enabled { background: {{HOVER}}; border-color: {{BORDER_STRONG}}; color: {{TEXT_PRIMARY}}; }"
        "QWidget QToolButton:pressed:enabled { background: {{PRESSED}}; color: {{ACCENT}}; }"
        "QWidget QToolButton:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: {{ACCENT_BORDER}}; }"
        "QWidget QToolButton:focus:enabled { border-color: {{ACCENT}}; }"
        "QWidget QToolButton:disabled { color: {{TEXT_DISABLED}}; background: {{SUNKEN}}; border-color: {{BORDER}}; }"
        "QWidget QToolButton[autoRaise=\"true\"], QToolBar QToolButton { border: 1px solid transparent; background: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget QToolButton[autoRaise=\"true\"]:hover:enabled, QToolBar QToolButton:hover:enabled { background: {{HOVER}}; border-color: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget QToolButton[autoRaise=\"true\"]:pressed:enabled, QToolBar QToolButton:pressed:enabled { background: {{PRESSED}}; border-color: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget QToolButton[autoRaise=\"true\"]:checked:enabled, QToolBar QToolButton:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: transparent; }"
        "QWidget QToolButton[autoRaise=\"true\"]:focus:enabled, QToolBar QToolButton:focus:enabled { border-color: transparent; }"
        "QWidget QToolButton[autoRaise=\"true\"]:disabled, QToolBar QToolButton:disabled { background: transparent; border-color: transparent; color: {{TEXT_DISABLED}}; }"
        "QFrame#textDetailArea { background: {{CANVAS}}; border: 0; border-top: 1px solid {{BORDER}}; }"
        "QLabel[textDetailBadge=\"true\"] { background: {{CANVAS}}; color: {{TEXT_SECONDARY}}; border: 0; border-right: 1px solid {{BORDER}}; border-top: 1px solid {{BORDER}}; padding: 0px 6px; }"
        "QPlainTextEdit[textDetailRow=\"true\"] { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 0; border-top: 1px solid {{BORDER}}; border-radius: 0px; padding: 0px 4px; }"
        "QPlainTextEdit[textDetailRow=\"true\"]:focus { border: 0; border-top: 1px solid {{BORDER}}; }"
        "QPlainTextEdit#textDetailAlignView { background: {{SURFACE}}; border: 0; border-top: 1px solid {{BORDER}}; border-radius: 0px; padding: 2px 6px; }"
        "QPlainTextEdit#textDetailAlignView:focus { border: 0; border-top: 1px solid {{BORDER}}; }"
        "QAbstractScrollArea::corner { background: transparent; border: 0; }"
        "QToolBar#mainToolBar { background: {{CANVAS}}; border: 0; border-bottom: 1px solid {{BORDER}}; spacing: 4px; padding: 4px 8px; }"
        "QToolBar#mainToolBar::separator { width: 1px; background: {{BORDER}}; margin: 4px 5px; }"
        "QToolBar#mainToolBar QToolButton { min-height: 24px; border: 1px solid transparent; border-radius: 6px; padding: 2px 8px; font-size: 8.5pt; color: {{TEXT_SECONDARY}}; background: transparent; }"
        "QToolBar#mainToolBar QToolButton:hover:enabled { background: {{HOVER}}; border-color: transparent; color: {{TEXT_PRIMARY}}; }"
        "QToolBar#mainToolBar QToolButton:pressed:enabled { background: {{PRESSED}}; }"
        "QToolBar#mainToolBar QToolButton:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: transparent; }"
        "QToolBar#mainToolBar QToolButton:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QWidget#mainTitleBar { background: {{TAB_BG}}; border-bottom: 1px solid {{BORDER}}; }"
        "QToolButton#mainMenuButton, QToolButton#newTabButton, QToolButton#titleThemeButton { border: 1px solid transparent; border-radius: 7px; background: transparent; padding: 0px; min-height: 0px; }"
        "QToolButton#mainMenuButton:hover:enabled, QToolButton#newTabButton:hover:enabled, QToolButton#titleThemeButton:hover:enabled { background: {{HOVER}}; border-color: transparent; }"
        "QToolButton#mainMenuButton:pressed:enabled, QToolButton#newTabButton:pressed:enabled, QToolButton#titleThemeButton:pressed:enabled { background: {{PRESSED}}; }"
        "QToolButton#mainMenuButton::menu-indicator, QToolButton#newTabButton::menu-indicator { width: 0px; height: 0px; }"
        "QToolButton#homeTabButton { border: 1px solid transparent; border-radius: 8px; background: transparent; color: {{TEXT_SECONDARY}}; padding: 3px 12px; margin: 0px; min-height: 26px; }"
        "QToolButton#homeTabButton:hover:!checked { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QToolButton#homeTabButton:checked { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER}}; font-weight: 600; }"
        "QToolButton#titleSearchButton { background: {{SEGMENTED_TRACK}}; color: {{TEXT_PRIMARY}}; border: 1px solid transparent; border-radius: 13px; padding: 2px 12px; min-height: 22px; font-size: 8.5pt; }"
        "QToolButton#titleSearchButton:hover { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QTabBar#sessionTabs { background: transparent; border-bottom: 0; }"
        "QTabBar#sessionTabs::scroller { width: 40px; }"
        "QTabBar#sessionTabs QToolButton { min-width: 18px; min-height: 20px; padding: 0px; border: 1px solid {{BORDER}}; border-radius: 5px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; }"
        "QTabBar#sessionTabs QToolButton:hover:enabled { background: {{HOVER}}; border-color: {{BORDER_STRONG}}; }"
        "QTabBar#sessionTabs QToolButton:disabled { color: {{TEXT_DISABLED}}; background: transparent; border-color: transparent; }"
        "QTabBar#sessionTabs::tab { background: transparent; color: {{TEXT_SECONDARY}}; border: 1px solid transparent; border-radius: 8px; min-width: 100px; max-width: 196px; padding: 4px 10px 4px 12px; margin: 1px 2px; }"
        "QTabBar#sessionTabs::tab:hover:!selected { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QTabBar#sessionTabs::tab:selected { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER}}; padding: 4px 10px 4px 12px; font-weight: 600; }"
        "QToolButton#sessionTabCloseButton { min-width: 18px; max-width: 18px; min-height: 18px; max-height: 18px; padding: 0px; margin: 0px; border: 1px solid transparent; border-radius: 9px; background: transparent; }"
        "QToolButton#sessionTabCloseButton:hover { background: {{PRESSED}}; border-color: transparent; }"
        "QFrame#pathFrame { background: {{CANVAS}}; border-bottom: 1px solid {{BORDER}}; }"
        "QFrame#leftPathPane, QFrame#rightPathPane { background: transparent; border: 0; }"
        "QFrame#pathPane { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 6px; }"
        "QFrame#compareToast { background: {{ELEVATED}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 10px; }"
        "QToolButton#compareToastClose { background: transparent; border: 0; border-radius: 6px; padding: 0px; min-height: 0px; }"
        "QToolButton#compareToastClose:hover { background: {{HOVER}}; }"
        "QFrame#cmdPaletteCard { background: {{ELEVATED}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 14px; }"
        "QLineEdit#cmdPaletteSearch { background: transparent; border: 0; border-radius: 0px; padding: 4px 2px; font-size: 13pt; min-height: 28px; }"
        "QLineEdit#cmdPaletteSearch:focus:enabled { border: 0; padding: 4px 2px; }"
        "QWidget#settingsContentHost { background: {{CANVAS}}; }"
        "QScrollArea[borderlessScroll=\"true\"], QScrollArea[borderlessScroll=\"true\"] > QWidget > QWidget { background: transparent; border: 0; }"
        "QWidget[compareShellSection=\"header\"] { background: {{CANVAS}}; }"
        "QWidget[compareShellSection=\"command\"] { background: {{CANVAS}}; border-bottom: 1px solid {{BORDER}}; }"
        "QWidget[compareShellSection=\"path\"] { background: {{SURFACE}}; border-bottom: 1px solid {{BORDER}}; }"
        "QWidget[compareShellSection=\"content\"] { background: {{CANVAS}}; }"
        "QWidget[compareShellSection=\"status\"], QWidget#sessionStatusBar { background: {{CANVAS}}; border-top: 1px solid {{BORDER}}; }"
        "QWidget#sessionStatusBar QLabel[statusRole=\"true\"] { background: transparent; border: none; border-radius: 0; padding: 0 6px; color: {{TEXT_SECONDARY}}; }"
        "QFrame#textStatusBar { background: {{CANVAS}}; border-top: 1px solid {{BORDER}}; border-left: 0; border-right: 0; border-bottom: 0; }"
        "QFrame#textStatusBar QLabel[statusRole=\"true\"] { background: transparent; border: none; border-radius: 0; padding: 0 6px; color: {{TEXT_SECONDARY}}; }"
        "QWidget[surfacePane=\"true\"] { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 8px; }"
        "QFrame[frameShape=\"4\"] { color: {{BORDER}}; background: {{BORDER}}; border: 0; max-height: 1px; }"
        "QFrame[frameShape=\"5\"] { color: {{BORDER}}; background: {{BORDER}}; border: 0; max-width: 1px; }"
        "QLabel { color: {{TEXT_PRIMARY}}; }"
        "QLabel[paneHeader=\"true\"], QLabel[role=\"strongTitle\"] { color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QLabel[role=\"mutedHint\"] { color: {{TEXT_SECONDARY}}; }"
        "QLabel[role=\"dangerText\"] { color: {{DANGER_TEXT}}; font-weight: 600; }"
        "QLabel[role=\"dangerBanner\"] { background: {{DANGER_BG}}; color: {{DANGER_TEXT}}; border: 1px solid {{DANGER_BORDER}}; border-radius: 6px; padding: 4px 8px; }"
        "QFrame[role=\"dangerBanner\"] { background: {{DANGER_BG}}; border: 1px solid {{DANGER_BORDER}}; border-radius: 6px; }"
        "QFrame[role=\"dangerBanner\"] QLabel { color: {{DANGER_TEXT}}; background: transparent; border: 0; padding: 0; }"
        "QLabel[role=\"warningBanner\"] { background: {{WARNING_BG}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{WARNING_BORDER}}; border-radius: 6px; padding: 4px 8px; }"
        "QLabel[role=\"successBanner\"] { background: {{SUCCESS_BG}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{SUCCESS_BORDER}}; border-radius: 6px; padding: 4px 8px; }"
        "QLabel[role=\"groupHeader\"] { color: {{TEXT_SECONDARY}}; font-size: 8.5pt; font-weight: 600; padding-left: 4px; padding-bottom: 2px; }"
        "QFrame[unifiedGroup=\"true\"] { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 10px; }"
        "QFrame[unifiedDivider=\"true\"] { background: {{BORDER}}; border: 0; max-height: 1px; min-height: 1px; }"
        "QLabel[role=\"keyCap\"] { background: {{SUNKEN}}; color: {{TEXT_SECONDARY}}; border: 1px solid {{BORDER}}; border-radius: 5px; padding: 1px 6px; font-weight: 600; }"
        "QLabel[sessionPathLabel=\"true\"] { color: {{TEXT_SECONDARY}}; font-weight: 600; }"
        "QLineEdit[sessionPathEdit=\"true\"], QComboBox[sessionPathEdit=\"true\"] { border-radius: 6px; padding-left: 8px; padding-right: 8px; }"
        "QAbstractButton[sessionPathBrowse=\"true\"] { min-width: 22px; min-height: 20px; padding: 0px; border-radius: 6px; border: 1px solid transparent; background: transparent; }"
        "QAbstractButton[sessionPathBrowse=\"true\"]:hover:enabled { background: {{HOVER}}; }"
        "QWidget#sessionPathBar QToolButton { min-width: 0px; min-height: 20px; padding: 0px; border-radius: 6px; border: 1px solid transparent; background: transparent; }"
        "QWidget#sessionPathBar QToolButton:hover:enabled { background: {{HOVER}}; }"
        "QLabel#pairedDifferencePosition, QLabel#textEncodingCapsule { color: {{TEXT_SECONDARY}}; font-size: 8.5pt; padding: 1px 6px; }"
        "QAbstractButton[filterPill=\"true\"] { min-height: 22px; max-height: 22px; border-radius: 11px; padding: 0px 10px; }"
        "QFrame#textFindBar, QFrame#hexSearchBar { background: {{ELEVATED}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 10px; margin: 2px 6px; }"
        "QToolButton[findOptionPill=\"true\"] { min-width: 26px; min-height: 22px; max-height: 22px; border: 1px solid transparent; border-radius: 6px; padding: 0px 6px; background: {{SEGMENTED_TRACK}}; color: {{TEXT_SECONDARY}}; font-weight: 600; }"
        "QToolButton[findOptionPill=\"true\"]:hover:enabled { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QToolButton[findOptionPill=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: {{ACCENT_BORDER}}; }"
        "QTabBar#sessionRulesTabs { background: {{SEGMENTED_TRACK}}; border-radius: 8px; padding: 2px; }"
        "QTabBar#sessionRulesTabs::tab { background: transparent; color: {{TEXT_SECONDARY}}; border: 0; border-radius: 6px; padding: 4px 14px; margin: 0px 1px; }"
        "QTabBar#sessionRulesTabs::tab:hover:!selected { color: {{TEXT_PRIMARY}}; }"
        "QTabBar#sessionRulesTabs::tab:selected { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QToolButton[metaChip=\"true\"] { min-width: 0px; min-height: 18px; max-height: 20px; border: 1px solid transparent; border-radius: 5px; padding: 0px 6px; background: transparent; color: {{TEXT_SECONDARY}}; font-size: 8.5pt; }"
        "QToolButton[metaChip=\"true\"][popupMode=\"2\"] { padding-right: 16px; }"
        "QToolButton[metaChip=\"true\"]:hover:enabled { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QToolButton[metaChip=\"true\"]:pressed:enabled { background: {{PRESSED}}; }"
        "QFrame[externalChangeBanner=\"true\"] { background: {{WARNING_BG}}; border-bottom: 1px solid {{WARNING_BORDER}}; }"
        "QFrame[externalChangeBanner=\"true\"] QLabel { background: transparent; color: {{TEXT_PRIMARY}}; font-size: 8.5pt; }"
        "QAbstractButton[filterPill=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: {{ACCENT_BORDER}}; font-weight: 600; }"
        "QAbstractButton[segmentedItem=\"true\"] { background: transparent; border: 0; border-radius: 6px; min-height: 22px; max-height: 26px; padding: 0px 8px; color: {{TEXT_SECONDARY}}; font-weight: 500; }"
        "QAbstractButton[segmentedItem=\"true\"]:hover:!checked:enabled { background: transparent; color: {{TEXT_PRIMARY}}; }"
        "QAbstractButton[segmentedItem=\"true\"]:checked:enabled { background: transparent; border: 0; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QAbstractButton[segmentedItem=\"true\"]:disabled { color: {{TEXT_DISABLED}}; }"
        "QLabel#sideBadge, QLabel#folderLeftPathSideBadge, QLabel#textLeftPathSideBadge, QLabel#tableLeftPathSideBadge, QLabel#archiveLeftPathLabel, QLabel#imageLeftPathSideBadge, QLabel#executableLeftPathLabel, QLabel#mediaLeftPathSideBadge, QLabel#registryLeftPathLabel { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border: 0; border-radius: 6px; font-weight: 600; min-width: 22px; max-width: 22px; min-height: 20px; max-height: 20px; qproperty-alignment: AlignCenter; }"
        "QLabel#sideBadgeRight, QLabel#folderRightPathSideBadge, QLabel#textRightPathSideBadge, QLabel#tableRightPathSideBadge, QLabel#archiveRightPathLabel, QLabel#imageRightPathSideBadge, QLabel#executableRightPathLabel, QLabel#mediaRightPathSideBadge, QLabel#registryRightPathLabel { background: {{SEGMENTED_TRACK}}; color: {{TEXT_PRIMARY}}; border: 0; border-radius: 6px; font-weight: 600; min-width: 22px; max-width: 22px; min-height: 20px; max-height: 20px; qproperty-alignment: AlignCenter; }"
        "QWidget#imagePixelBar { background: {{CANVAS}}; border-top: 1px solid {{BORDER}}; }"
        "QPushButton#imageQuickFitButton { min-height: 24px; background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 7px; color: {{TEXT_PRIMARY}}; }"
        "QPushButton#imageQuickFitButton:hover:enabled { background: {{HOVER}}; border-color: {{BORDER_STRONG}}; }"
        "QTreeView#archiveTreeView::item { min-height: 26px; padding: 0px 8px; }"
        "QFrame[commandSeparator=\"true\"] { background: {{BORDER}}; border: 0; min-width: 1px; max-width: 1px; margin: 4px 1px; }"
        "QToolButton[statusBarControl=\"true\"], QPushButton[statusBarControl=\"true\"] { min-width: 0px; min-height: 20px; max-height: 20px; border: 1px solid transparent; border-radius: 5px; padding: 0px 8px; background: transparent; color: {{TEXT_SECONDARY}}; }"
        "QToolButton[statusBarControl=\"true\"][popupMode=\"2\"] { padding-right: 18px; }"
        "QToolButton[statusBarControl=\"true\"]:hover:enabled, QPushButton[statusBarControl=\"true\"]:hover:enabled { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; border-color: transparent; }"
        "QToolButton[statusBarControl=\"true\"]:checked:enabled, QPushButton[statusBarControl=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: transparent; }"
        "QToolButton[statusBarControl=\"true\"]:disabled, QPushButton[statusBarControl=\"true\"]:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QWidget[flatActionBar=\"true\"] { background: {{CANVAS}}; border-top: 1px solid {{BORDER}}; }"
        "QWidget[flatActionBar=\"true\"] QToolButton, QWidget[flatActionBar=\"true\"] QPushButton { min-width: 0px; min-height: 22px; max-height: 24px; border: 1px solid transparent; border-radius: 6px; padding: 1px 8px; background: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget[flatActionBar=\"true\"] QToolButton:hover:enabled, QWidget[flatActionBar=\"true\"] QPushButton:hover:enabled { background: {{HOVER}}; border-color: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget[flatActionBar=\"true\"] QToolButton:pressed:enabled, QWidget[flatActionBar=\"true\"] QPushButton:pressed:enabled { background: {{PRESSED}}; border-color: transparent; }"
        "QWidget[flatActionBar=\"true\"] QToolButton:checked:enabled, QWidget[flatActionBar=\"true\"] QPushButton:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: transparent; font-weight: 600; }"
        "QWidget[flatActionBar=\"true\"] QToolButton:disabled, QWidget[flatActionBar=\"true\"] QPushButton:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QWidget#applePrintPreviewBar { background: {{CANVAS}}; border: 0; border-bottom: 1px solid {{BORDER}}; }"
        "QWidget[appleInspector=\"true\"] { background: {{SIDEBAR}}; border: 0; border-radius: 0px; }"
        "QWidget[appleInspectorSide=\"left\"] { border-right: 1px solid {{BORDER}}; }"
        "QWidget[appleInspectorSide=\"right\"] { border-left: 1px solid {{BORDER}}; }"
        "QFrame#ruleFrame { background: {{CANVAS}}; border-bottom: 1px solid {{BORDER}}; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton { min-width: 0px; min-height: 24px; border: 1px solid transparent; border-radius: 6px; padding: 1px 6px; background: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton:hover:enabled { background: {{HOVER}}; border-color: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton:pressed:enabled { background: {{PRESSED}}; border-color: transparent; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: transparent; font-weight: 600; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton:focus:enabled { background: transparent; border-color: transparent; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QWidget[sessionSection=\"commandBar\"] QPushButton[primaryAction=\"true\"]:enabled { background: {{ACCENT_FILL}}; color: {{PRIMARY_FG}}; border-color: {{ACCENT_FILL}}; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton[segmentedItem=\"true\"] { background: transparent; border: 0; color: {{TEXT_SECONDARY}}; padding: 0px 8px; min-height: 22px; max-height: 26px; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton[segmentedItem=\"true\"]:hover:!checked:enabled { background: transparent; color: {{TEXT_PRIMARY}}; }"
        "QWidget[sessionSection=\"commandBar\"] QAbstractButton[segmentedItem=\"true\"]:checked:enabled { background: transparent; border: 0; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QWidget[sessionSection=\"commandBar\"] QToolButton[popupMode=\"1\"] { padding-right: 20px; }"
        "QWidget[sessionSection=\"commandBar\"] QToolButton[popupMode=\"2\"] { padding-right: 16px; }"
        "ResponsiveCommandBar QLineEdit, ResponsiveCommandBar QComboBox { min-height: 22px; max-height: 24px; background: {{SUNKEN}}; border: 1px solid transparent; border-radius: 7px; padding: 0px 8px; }"
        "ResponsiveCommandBar QComboBox { padding-right: 20px; }"
        "ResponsiveCommandBar QLineEdit:hover:enabled, ResponsiveCommandBar QComboBox:hover:enabled { border-color: {{BORDER_STRONG}}; }"
        "ResponsiveCommandBar QLineEdit:focus:enabled, ResponsiveCommandBar QComboBox:focus:enabled { background: {{SURFACE}}; border: 1px solid {{ACCENT}}; padding: 0px 8px; }"
        "ResponsiveCommandBar QComboBox:focus:enabled { padding-right: 20px; }"
        "QWidget#sessionPathBar QLineEdit { min-height: 22px; max-height: 24px; background: {{SUNKEN}}; border: 1px solid transparent; border-radius: 7px; padding: 0px 8px; }"
        "QWidget#sessionPathBar QLineEdit:hover:enabled { border-color: {{BORDER_STRONG}}; }"
        "QWidget#sessionPathBar QLineEdit:focus:enabled { background: {{SURFACE}}; border: 1px solid {{ACCENT}}; padding: 0px 8px; }"
        "QWidget#sessionPathBar QComboBox { min-height: 22px; max-height: 24px; background: {{SUNKEN}}; border: 1px solid transparent; border-radius: 7px; padding: 0px 22px 0px 8px; }"
        "QWidget#sessionPathBar QComboBox:hover:enabled { border-color: {{BORDER_STRONG}}; }"
        "QWidget#sessionPathBar QComboBox:focus:enabled { background: {{SURFACE}}; border: 1px solid {{ACCENT}}; padding: 0px 22px 0px 8px; }"
        "QWidget#sessionPathBar QComboBox QLineEdit { background: transparent; border: 0; padding: 0px; min-height: 0px; }"
        "QWidget#mergeConflictActions QPushButton { min-width: 0px; min-height: 22px; padding: 1px 8px; background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 6px; }"
        "QWidget#mergeConflictActions QPushButton:hover:enabled { background: {{HOVER}}; border-color: {{BORDER_STRONG}}; }"
        "QFrame#legendFrame { background: {{CANVAS}}; border-bottom: 1px solid {{BORDER}}; }"
        "QLabel#viewModeLabel { color: {{TEXT_SECONDARY}}; font-weight: 600; }"
        "QLabel#paneInfoLabel { color: {{TEXT_SECONDARY}}; background: {{CANVAS}}; border: 0; border-bottom: 1px solid {{BORDER}}; font-size: 8pt; padding: 3px 8px; }"
        "QWidget#folderSyncPreview { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 10px; }"
        "QWidget#folderSyncPreview QLabel { color: {{TEXT_PRIMARY}}; background: transparent; }"
        "QFrame#hexDataInspector { background: {{CANVAS}}; border: 0; border-top: 1px solid {{BORDER}}; }"
        "QLabel#textStatusIcon { color: {{DANGER_TEXT}}; font-weight: 700; background: transparent; margin-left: 6px; }"
        "QToolButton[inlineGutterCopy=\"true\"] { background: transparent; border: 1px solid transparent; border-radius: 5px; padding: 0px; min-height: 0px; }"
        "QToolButton[inlineGutterCopy=\"true\"]:hover { background: {{ACCENT_SOFT}}; border-color: {{ACCENT_BORDER}}; }"
        "QToolButton[inlineGutterCopy=\"true\"]:focus { border: 1px solid {{ACCENT}}; }"
        "QComboBox[compactPathCombo=\"true\"] { min-height: 22px; max-height: 24px; background: {{SUNKEN}}; border: 1px solid transparent; border-radius: 7px; padding: 0px 20px 0px 8px; }"
        "QComboBox[compactPathCombo=\"true\"]:hover:enabled { border-color: {{BORDER_STRONG}}; }"
        "QComboBox[compactPathCombo=\"true\"]:focus:enabled { background: {{SURFACE}}; border: 1px solid {{ACCENT}}; padding: 0px 20px 0px 8px; }"
        "QComboBox[compactPathCombo=\"true\"]::drop-down { width: 18px; border-left: 0px; }"
        "QComboBox[compactPathCombo=\"true\"] QLineEdit { background: transparent; border: 0px; min-height: 0px; padding: 0px; }"
        "QWidget#textPathContent QPushButton, QWidget#textPathContent QToolButton { padding: 0px; min-height: 22px; max-height: 22px; border: 1px solid transparent; border-radius: 6px; background: transparent; }"
        "QWidget#textPathContent QPushButton:hover:enabled, QWidget#textPathContent QToolButton:hover:enabled { background: {{HOVER}}; border-color: transparent; }"
        "QWidget#textPathContent QPushButton { min-width: 24px; max-width: 24px; }"
        "QWidget#textPathContent QToolButton { min-width: 22px; max-width: 22px; }"
        "QTreeView#structuredDiffTree::item { min-height: 24px; }"
        "QWidget#textLeftRuler, QWidget#textRightRuler { background: {{CANVAS}}; border-top: 1px solid {{BORDER}}; }"
        "QWidget#textLeftRuler QLabel, QWidget#textRightRuler QLabel { background: transparent; color: {{TEXT_SECONDARY}}; padding: 0px; margin: 0px; }"
        "QLabel[textLineDetail=\"true\"] { background: {{CANVAS}}; border-top: 1px solid {{BORDER}}; padding-left: 42px; color: {{TEXT_PRIMARY}}; }"
        "QLabel[textStatusSegment=\"true\"] { border-left: 1px solid {{BORDER}}; padding-left: 6px; }"
        "QWidget#textCustomTitleBar { background: {{CANVAS}}; border: 1px solid {{BORDER}}; border-bottom: 0; }"
        "QLabel#textCustomTitle { color: {{TEXT_PRIMARY}}; padding-left: 4px; }"
        "QToolButton[titleButton=\"true\"] { border: 0; border-radius: 0px; background: transparent; color: {{TEXT_PRIMARY}}; padding: 0px; min-height: 0px; }"
        "QToolButton[titleButton=\"true\"]:hover { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QToolButton#textTitleClose:hover { background: {{DANGER}}; color: #ffffff; }"
        "QLabel[dialogTitle=\"true\"] { font-size: 14pt; font-weight: 700; color: {{TEXT_PRIMARY}}; }"
        "QLineEdit { min-height: 24px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 6px; padding: 2px 8px; selection-background-color: {{ACCENT_FILL}}; selection-color: #ffffff; }"
        "QLineEdit:hover:enabled { border-color: {{TEXT_MUTED}}; }"
        "QLineEdit:focus:enabled { border: 2px solid {{ACCENT}}; padding: 1px 7px; }"
        "QLineEdit:disabled { background: {{SUNKEN}}; color: {{TEXT_DISABLED}}; border-color: {{BORDER}}; }"
        "QComboBox, QSpinBox, QDoubleSpinBox, QDateTimeEdit { min-height: 24px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; border-radius: 6px; padding: 2px 22px 2px 8px; }"
        "QComboBox:hover:enabled, QSpinBox:hover:enabled, QDoubleSpinBox:hover:enabled, QDateTimeEdit:hover:enabled { border-color: {{TEXT_MUTED}}; }"
        "QComboBox:focus:enabled, QSpinBox:focus:enabled, QDoubleSpinBox:focus:enabled, QDateTimeEdit:focus:enabled { border: 1px solid {{ACCENT}}; }"
        "QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QDateTimeEdit:disabled { background: {{SUNKEN}}; color: {{TEXT_DISABLED}}; border-color: {{BORDER}}; }"
        "QComboBox::drop-down, QDateTimeEdit::drop-down { subcontrol-origin: padding; subcontrol-position: top right; width: 20px; border: 0; border-left: 1px solid transparent; border-top-right-radius: 6px; border-bottom-right-radius: 6px; background: transparent; }"
        "QComboBox::down-arrow, QDateTimeEdit::down-arrow { image: url({{CHEVRON_DOWN}}); width: 10px; height: 10px; }"
        "QComboBox QAbstractItemView { background: {{ELEVATED}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER_STRONG}}; padding: 3px 0px; outline: 0; selection-background-color: transparent; selection-color: {{TEXT_PRIMARY}}; }"
        "QComboBox QAbstractItemView::item { border-radius: 0px; padding: 0px; background: transparent; }"
        "QCalendarWidget QWidget { background: {{ELEVATED}}; color: {{TEXT_PRIMARY}}; alternate-background-color: {{SIDEBAR}}; }"
        "QCalendarWidget QWidget#qt_calendar_navigationbar { background: {{CANVAS}}; border-bottom: 1px solid {{BORDER}}; padding: 4px 6px; }"
        "QCalendarWidget QToolButton { min-height: 24px; border: 1px solid transparent; border-radius: 6px; padding: 2px 8px; background: transparent; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QCalendarWidget QToolButton:hover { background: {{HOVER}}; border-color: transparent; }"
        "QCalendarWidget QToolButton::menu-indicator { image: none; width: 0px; }"
        "QCalendarWidget QSpinBox { min-height: 22px; background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 5px; padding: 1px 18px 1px 6px; }"
        "QCalendarWidget QAbstractItemView:enabled { background: {{ELEVATED}}; color: {{TEXT_PRIMARY}}; selection-background-color: transparent; selection-color: #ffffff; outline: 0; }"
        "QCalendarWidget QAbstractItemView:disabled { color: {{TEXT_DISABLED}}; }"
        "QSpinBox::up-button, QDoubleSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; width: 20px; margin: 1px 1px 0px 0px; border: 0; border-left: 1px solid {{BORDER}}; border-bottom: 1px solid {{BORDER}}; border-top-right-radius: 5px; background: {{SEGMENTED_TRACK}}; }"
        "QSpinBox::down-button, QDoubleSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; width: 20px; margin: 0px 1px 1px 0px; border: 0; border-left: 1px solid {{BORDER}}; border-bottom-right-radius: 5px; background: {{SEGMENTED_TRACK}}; }"
        "QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover, QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover { background: {{HOVER}}; }"
        "QSpinBox::up-button:pressed, QDoubleSpinBox::up-button:pressed, QSpinBox::down-button:pressed, QDoubleSpinBox::down-button:pressed { background: {{PRESSED}}; }"
        "QSpinBox::up-button:disabled, QDoubleSpinBox::up-button:disabled, QSpinBox::down-button:disabled, QDoubleSpinBox::down-button:disabled { background: transparent; }"
        "QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: url({{CHEVRON_UP}}); width: 8px; height: 8px; }"
        "QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: url({{CHEVRON_DOWN}}); width: 8px; height: 8px; }"
        "QToolButton[sectionToggle=\"true\"] { min-height: 24px; background: transparent; color: {{TEXT_PRIMARY}}; border: 1px solid transparent; border-radius: 6px; padding: 2px 8px; }"
        "QToolButton[sectionToggle=\"true\"]:hover:enabled { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; border-color: transparent; }"
        "QToolButton[sectionToggle=\"true\"]:focus:enabled { background: transparent; color: {{TEXT_PRIMARY}}; border-color: transparent; }"
        "QToolButton[sectionToggle=\"true\"]:pressed:enabled { background: {{PRESSED}}; color: {{ACCENT_TEXT}}; border-color: transparent; }"
        "QToolButton[sectionToggle=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: transparent; font-weight: 600; }"
        "QToolButton[sectionToggle=\"true\"]:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QWidget[sessionSection=\"commandBar\"] QToolButton[sectionToggle=\"true\"] { background: transparent; color: {{TEXT_PRIMARY}}; border: 1px solid transparent; }"
        "QWidget[sessionSection=\"commandBar\"] QToolButton[sectionToggle=\"true\"]:hover:enabled { background: {{HOVER}}; border-color: transparent; }"
        "QWidget[sessionSection=\"commandBar\"] QToolButton[sectionToggle=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; border-color: transparent; font-weight: 600; }"
        "QWidget[sessionSection=\"commandBar\"] QToolButton[sectionToggle=\"true\"]:disabled { background: transparent; color: {{TEXT_DISABLED}}; border-color: transparent; }"
        "QAbstractItemView { background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; alternate-background-color: {{ALT_ROW}}; gridline-color: {{BORDER}}; border: 0; border-radius: 0px; selection-background-color: {{SELECT_BG}}; selection-color: {{TEXT_PRIMARY}}; outline: 0; }"
        "QAbstractItemView:focus { border: 0; }"
        "QHeaderView::section { background: {{SURFACE}}; color: {{TEXT_SECONDARY}}; border: 0; border-bottom: 1px solid {{BORDER}}; padding: 5px 8px; font-weight: 600; text-align: left; }"
        "QTableCornerButton::section { background: {{SURFACE}}; border: 0; border-bottom: 1px solid {{BORDER}}; }"
        "QTreeView::branch { background: transparent; border: 0; }"
        "QTreeView::branch:hover:!selected { background: transparent; }"
        "QTreeView::branch:selected:active { background: {{SELECT_BG}}; }"
        "QTreeView::branch:selected:!active { background: {{INACTIVE_SELECT_BG}}; }"
        "QTreeView::branch:has-children:!has-siblings:closed, QTreeView::branch:closed:has-children:has-siblings { image: url({{CHEVRON_RIGHT}}); }"
        "QTreeView::branch:open:has-children:!has-siblings, QTreeView::branch:open:has-children:has-siblings { image: url({{CHEVRON_DOWN}}); }"
        "QTreeView::item:hover:!selected { background: {{HOVER}}; }"
        "QTreeView::item:selected:active { background: {{SELECT_BG}}; color: {{TEXT_PRIMARY}}; }"
        "QTreeView::item:selected:!active { background: {{INACTIVE_SELECT_BG}}; color: {{TEXT_PRIMARY}}; }"
        "QListView::item, QListWidget::item { border-radius: 6px; padding: 3px 8px; }"
        "QListView::item:hover:!selected, QListWidget::item:hover:!selected { background: {{HOVER}}; }"
        "QListView::item:selected:active, QListWidget::item:selected:active { background: {{SELECT_BG}}; color: {{TEXT_PRIMARY}}; }"
        "QListView::item:selected:!active, QListWidget::item:selected:!active { background: {{INACTIVE_SELECT_BG}}; color: {{TEXT_PRIMARY}}; }"
        "QTreeView#helpNav, QAbstractItemView#helpNav { background: {{SIDEBAR}}; border: 0; padding: 6px; outline: 0; show-decoration-selected: 0; selection-background-color: transparent; selection-color: #ffffff; }"
        "QTreeView#helpNav:focus, QAbstractItemView#helpNav:focus { border: 0; }"
        "QTreeView#helpNav::branch, QTreeView#helpNav::branch:hover, QTreeView#helpNav::branch:selected, QTreeView#helpNav::branch:selected:active, QTreeView#helpNav::branch:selected:!active { background: transparent; border: 0; }"
        "QTreeView#helpNav::item { border-radius: 7px; padding: 6px 10px; color: {{TEXT_PRIMARY}}; background: transparent; margin-bottom: 2px; }"
        "QTreeView#helpNav::item:hover:!selected { background: transparent; color: {{TEXT_PRIMARY}}; }"
        "QTreeView#helpNav::item:selected:active { background: transparent; color: #ffffff; font-weight: 600; }"
        "QTreeView#helpNav::item:selected:!active { background: transparent; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QFrame[navButtonGroup=\"true\"] { background: {{SEGMENTED_TRACK}}; border: 1px solid {{BORDER}}; border-radius: 7px; }"
        "QFrame[navButtonGroup=\"true\"] QToolButton { min-width: 26px; min-height: 22px; padding: 2px 6px; border: 0; border-radius: 5px; background: transparent; }"
        "QFrame[navButtonGroup=\"true\"] QToolButton:hover:enabled { background: {{HOVER}}; }"
        "QFrame[navButtonGroup=\"true\"] QToolButton:pressed:enabled { background: {{PRESSED}}; }"
        "QWidget#helpFindBar { background: {{SURFACE}}; border: 0; border-bottom: 1px solid {{BORDER}}; }"
        "QListWidget#settingsNav { background: {{SIDEBAR}}; border: 0; padding: 6px; outline: 0; selection-background-color: {{ACCENT_FILL}}; selection-color: #ffffff; }"
        "QListWidget#settingsNav:focus { border: 0; }"
        "QListWidget#settingsNav::item { border-radius: 7px; padding: 6px 10px; color: {{TEXT_PRIMARY}}; margin-bottom: 2px; }"
        "QListWidget#settingsNav::item:hover:!selected { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QListWidget#settingsNav::item:selected:active { background: {{ACCENT_FILL}}; color: #ffffff; font-weight: 600; }"
        "QListWidget#settingsNav::item:selected:!active { background: {{INACTIVE_SELECT_BG}}; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QListWidget#rulePresetsList { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 8px; padding: 4px; outline: 0; }"
        "QListWidget#rulePresetsList::item { border-radius: 6px; padding: 3px 8px; color: {{TEXT_PRIMARY}}; }"
        "QListWidget#rulePresetsList::item:hover:!selected { background: {{HOVER}}; }"
        "QListWidget#rulePresetsList::item:selected:active { background: {{ACCENT_FILL}}; color: #ffffff; font-weight: 600; }"
        "QListWidget#rulePresetsList::item:selected:!active { background: {{INACTIVE_SELECT_BG}}; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QListWidget#rulePresetsList::indicator { width: 15px; height: 15px; border: 1px solid {{TEXT_SECONDARY}}; border-radius: 4px; background: {{SURFACE}}; }"
        "QListWidget#rulePresetsList::indicator:checked { background: {{ACCENT_FILL}}; border-color: {{ACCENT_FILL}}; image: url(:/bfc_qss/check_white.svg); }"
        "QListWidget#imageRegionList { background: transparent; border: 0; padding: 2px; }"
        "QListWidget#imageRegionList::item { border-radius: 6px; padding: 5px 8px; margin-bottom: 1px; }"
        "QListWidget#imageRegionList::item:hover:!selected { background: {{HOVER}}; }"
        "QListWidget#imageRegionList::item:selected:active { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; font-weight: 600; }"
        "QListWidget#imageRegionList::item:selected:!active { background: {{INACTIVE_SELECT_BG}}; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QListWidget#cmdPaletteList { background: transparent; border: 0; outline: 0; padding: 2px; }"
        "QListWidget#cmdPaletteList::item { border-radius: 0px; padding: 0px; background: transparent; }"
        "QCheckBox, QRadioButton { color: {{TEXT_PRIMARY}}; spacing: 6px; }"
        "QCheckBox:hover:enabled, QRadioButton:hover:enabled { color: {{TEXT_PRIMARY}}; }"
        "QCheckBox:focus:enabled, QRadioButton:focus:enabled { color: {{ACCENT}}; }"
        "QCheckBox:disabled, QRadioButton:disabled { color: {{TEXT_DISABLED}}; }"
        "QCheckBox::indicator { width: 15px; height: 15px; border: 1px solid {{BORDER_STRONG}}; border-radius: 4px; background: {{SURFACE}}; }"
        "QCheckBox::indicator:hover:enabled { border-color: {{ACCENT}}; }"
        "QCheckBox::indicator:focus:enabled { border: 1px solid {{ACCENT}}; background: {{ACCENT_SOFT}}; }"
        "QCheckBox::indicator:checked { background: {{ACCENT_FILL}}; border-color: {{ACCENT_FILL}}; image: url(:/bfc_qss/check_white.svg); }"
        "QCheckBox::indicator:indeterminate { background: {{ACCENT_FILL}}; border-color: {{ACCENT_FILL}}; image: url(:/bfc_qss/check_indeterminate.svg); }"
        "QCheckBox::indicator:disabled { background: {{SUNKEN}}; border-color: {{BORDER}}; }"
        "QRadioButton::indicator { width: 15px; height: 15px; border: 1px solid {{BORDER_STRONG}}; border-radius: 8px; background: {{SURFACE}}; }"
        "QRadioButton::indicator:hover:enabled { border-color: {{ACCENT}}; }"
        "QRadioButton::indicator:focus:enabled { border: 1px solid {{ACCENT}}; background: {{ACCENT_SOFT}}; }"
        "QRadioButton::indicator:checked { border-color: {{ACCENT_FILL}}; background: qradialgradient(cx:0.5, cy:0.5, radius:0.48, fx:0.5, fy:0.5, stop:0 #ffffff, stop:0.38 #ffffff, stop:0.44 {{ACCENT_FILL}}, stop:1 {{ACCENT_FILL}}); }"
        "QRadioButton::indicator:disabled { background: {{SUNKEN}}; border-color: {{BORDER}}; }"
        "QSlider::groove:horizontal { height: 4px; background: {{GROOVE}}; border-radius: 2px; }"
        "QSlider::sub-page:horizontal { height: 4px; background: {{ACCENT_FILL}}; border-radius: 2px; }"
        "QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; background: {{SLIDER_HANDLE}}; border: 1px solid {{SLIDER_BORDER}}; }"
        "QSlider::handle:horizontal:hover:enabled { border-color: {{ACCENT}}; }"
        "QSlider::handle:horizontal:pressed:enabled { background: {{ACCENT_SOFT}}; border-color: {{ACCENT}}; }"
        "QSlider::handle:horizontal:disabled { background: {{SUNKEN}}; border-color: {{BORDER}}; }"
        "QSlider::groove:vertical { width: 4px; background: {{GROOVE}}; border-radius: 2px; }"
        "QSlider::sub-page:vertical { width: 4px; background: {{ACCENT_FILL}}; border-radius: 2px; }"
        "QSlider::handle:vertical { width: 14px; height: 14px; margin: 0 -5px; border-radius: 7px; background: {{SLIDER_HANDLE}}; border: 1px solid {{SLIDER_BORDER}}; }"
        "QPushButton { min-width: 68px; min-height: 28px; border: 1px solid {{BORDER_STRONG}}; border-top-color: {{BTN_TOP_EDGE}}; border-bottom-color: {{BTN_BOTTOM_EDGE}}; border-radius: 7px; padding: 2px 12px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton[menuButton=\"true\"] { padding-right: 24px; }"
        "QPushButton::menu-indicator { image: url({{CHEVRON_DOWN}}); width: 10px; height: 10px; subcontrol-position: right center; subcontrol-origin: padding; right: 7px; }"
        "QPushButton[compactAction=\"true\"], QToolButton[compactAction=\"true\"] { min-width: 44px; min-height: 20px; padding: 1px 6px; }"
        "QPushButton[hexSwatch=\"true\"] { min-width: 88px; padding: 2px 10px; }"
        "QPushButton:hover:enabled { background: {{HOVER}}; border-color: {{TEXT_MUTED}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton:pressed:enabled { background: {{PRESSED}}; }"
        "QPushButton:focus:enabled { border: 1px solid {{ACCENT}}; }"
        "QPushButton#primaryButton:enabled, QPushButton[primaryAction=\"true\"]:enabled, QPushButton[dialogPrimaryAction=\"true\"]:enabled, QPushButton#folderSyncNow:enabled { background: {{ACCENT_FILL}}; color: {{PRIMARY_FG}}; border-color: {{ACCENT_FILL}}; font-weight: 600; }"
        "QPushButton#primaryButton:hover:enabled, QPushButton[primaryAction=\"true\"]:hover:enabled, QPushButton[dialogPrimaryAction=\"true\"]:hover:enabled, QPushButton#folderSyncNow:hover:enabled { background: {{ACCENT_HOVER}}; border-color: {{ACCENT_HOVER}}; color: {{PRIMARY_FG}}; }"
        "QPushButton#primaryButton:pressed:enabled, QPushButton[primaryAction=\"true\"]:pressed:enabled, QPushButton[dialogPrimaryAction=\"true\"]:pressed:enabled, QPushButton#folderSyncNow:pressed:enabled { background: {{ACCENT_PRESSED}}; }"
        "QPushButton#cancelButton:enabled { background: {{CANCEL_BG}}; color: {{CANCEL_FG}}; border-color: {{CANCEL_BG}}; font-weight: 600; }"
        "QPushButton#cancelButton:pressed:enabled { background: {{DANGER_TEXT}}; }"
        "QPushButton[dangerAction=\"true\"]:enabled { background: {{DANGER_BG}}; color: {{DANGER_TEXT}}; border-color: {{DANGER_BORDER}}; }"
        "QPushButton[dangerAction=\"true\"]:enabled:hover { background: {{DANGER_HOVER}}; border-color: {{DANGER_TEXT}}; }"
        "QPushButton[dangerAction=\"true\"]:pressed:enabled { background: {{DANGER_PRESSED}}; }"
        "QPushButton:disabled { color: {{TEXT_DISABLED}}; background: {{SUNKEN}}; border-color: {{BORDER_STRONG}}; }"
        "QLabel[statusRole=\"true\"] { background: {{ACCENT_SOFT}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{ACCENT_BORDER}}; border-radius: 6px; padding: 4px 8px; }"
        "QLabel#reportTitle { color: {{TEXT_PRIMARY}}; font-size: 18pt; font-weight: 700; }"
        "QFrame#reportSummary, QFrame#reportFiles { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 8px; }"
        "QLabel[reportValue=\"true\"] { color: {{ACCENT_TEXT}}; font-weight: 600; }"
        "QProgressBar { height: 14px; border: 1px solid {{BORDER}}; border-radius: 6px; background: {{SUNKEN}}; text-align: center; color: {{TEXT_PRIMARY}}; font-size: 8pt; font-weight: 600; }"
        "QProgressBar::chunk { background: {{PROGRESS_CHUNK}}; border-radius: 5px; }"
        "HexViewWidget { background: {{SURFACE}}; border: 0; border-radius: 0px; color: {{TEXT_PRIMARY}}; }"
        "QSplitter::handle { background: {{BORDER}}; }"
        "QSplitter::handle:horizontal { width: 1px; border-left: 2px solid {{CANVAS}}; border-right: 2px solid {{CANVAS}}; background: {{BORDER}}; }"
        "QSplitter::handle:vertical { height: 1px; border-top: 2px solid {{CANVAS}}; border-bottom: 2px solid {{CANVAS}}; background: {{BORDER}}; }"
        "QSplitter::handle:hover, QSplitter::handle:pressed { background: {{ACCENT}}; border-color: {{CANVAS}}; }"
        "QSplitter#comparisonSplitter::handle { background: {{BORDER}}; width: 1px; border-left: 2px solid {{CANVAS}}; border-right: 2px solid {{CANVAS}}; }"
        "QSplitter#textPaneSplitter::handle:horizontal { width: 18px; border: none; background: transparent; }"
        "QSplitter#textPaneSplitter::handle:hover, QSplitter#textPaneSplitter::handle:pressed { background: transparent; border: none; }"
        "QStatusBar { background: {{CANVAS}}; border-top: 1px solid {{BORDER}}; color: {{TEXT_SECONDARY}}; }"
        "QScrollBar:vertical { background: transparent; width: 11px; margin: 2px 1px; }"
        "QScrollBar::handle:vertical { background: {{SCROLL_HANDLE}}; min-height: 32px; border-radius: 3px; margin: 0px 3px; }"
        "QScrollBar::handle:vertical:hover { background: {{SCROLL_HOVER}}; border-radius: 4px; margin: 0px 1px; }"
        "QScrollBar::handle:vertical:pressed { background: {{SCROLL_PRESSED}}; border-radius: 4px; margin: 0px 1px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical, QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; height: 0px; }"
        "QScrollBar:horizontal { background: transparent; height: 11px; margin: 1px 2px; }"
        "QScrollBar::handle:horizontal { background: {{SCROLL_HANDLE}}; min-width: 32px; border-radius: 3px; margin: 3px 0px; }"
        "QScrollBar::handle:horizontal:hover { background: {{SCROLL_HOVER}}; border-radius: 4px; margin: 1px 0px; }"
        "QScrollBar::handle:horizontal:pressed { background: {{SCROLL_PRESSED}}; border-radius: 4px; margin: 1px 0px; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal, QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; width: 0px; }"
        "QWidget#workbenchPage { background: {{CANVAS}}; }"
        "QScrollArea#homePrimaryArea, QWidget[homeCanvasHost=\"true\"] { background: {{CANVAS}}; border: 0; }"
        "QFrame[homeRail=\"true\"] { background: {{SIDEBAR}}; border: 0; border-right: 1px solid {{BORDER}}; }"
        "QScrollArea[homeRailScroll=\"true\"], QWidget[homeRailScrollContent=\"true\"] { background: transparent; border: 0; }"
        "QFrame[homeHairline=\"true\"] { background: {{BORDER}}; border: 0; }"
        "QLineEdit[homeSearchField=\"true\"] { min-height: 28px; background: {{SEGMENTED_TRACK}}; color: {{TEXT_PRIMARY}}; border: 1px solid transparent; border-radius: 8px; padding: 2px 8px; }"
        "QLineEdit[homeSearchField=\"true\"] QToolButton { min-height: 0px; max-height: 18px; min-width: 16px; padding: 0px; border: 0; background: transparent; }"
        "QLineEdit[homeSearchField=\"true\"]:hover:enabled { border-color: {{BORDER_STRONG}}; }"
        "QLineEdit[homeSearchField=\"true\"]:focus:enabled { border: 1.5px solid {{ACCENT}}; background: {{SURFACE}}; }"
        "QLabel[homeRailSection=\"true\"] { color: {{TEXT_MUTED}}; font-weight: 600; padding-left: 8px; padding-top: 2px; }"
        "QLabel[homePinnedSection=\"true\"] { color: {{ACCENT_TEXT}}; font-weight: 600; }"
        "QLabel[homeHeroTitle=\"true\"] { font-size: 16pt; font-weight: 600; color: {{TEXT_PRIMARY}}; }"
        "QLabel[homeVersionPill=\"true\"] { background: {{SEGMENTED_TRACK}}; color: {{TEXT_SECONDARY}}; border-radius: 9px; padding: 2px 9px; font-weight: 500; }"
        "QLabel[homeSectionTitle=\"true\"] { color: {{TEXT_SECONDARY}}; font-weight: 600; }"
        "QLabel[homeDropTitle=\"true\"] { color: {{TEXT_PRIMARY}}; font-size: 10.5pt; font-weight: 600; }"
        "QLabel[homeDropTitle=\"true\"][dragActive=\"true\"] { color: {{ACCENT}}; }"
        "QLabel[homeCardTitle=\"true\"] { color: {{TEXT_PRIMARY}}; font-size: 10.5pt; font-weight: 600; }"
        "QLabel[homeBadge=\"true\"] { background: {{SEGMENTED_TRACK}}; color: {{TEXT_SECONDARY}}; border-radius: 6px; padding: 2px 8px; }"
        "QFrame[homeCard=\"true\"] { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 13px; }"
        "QFrame[homeUnifiedPanel=\"true\"] { background: {{SURFACE}}; border: 1px solid {{BORDER}}; border-radius: 12px; }"
        "QPushButton[homeClipAction=\"true\"] { min-width: 0px; min-height: 30px; padding: 2px 12px; border-radius: 8px; background: {{SURFACE}}; color: {{TEXT_PRIMARY}}; border: 1px solid {{BORDER}}; font-weight: 500; }"
        "QPushButton[homeClipAction=\"true\"]:hover:enabled { background: {{ACCENT_SOFT}}; border-color: {{ACCENT}}; color: {{ACCENT}}; }"
        "QFrame#themeModeSwitcher { background: {{SEGMENTED_TRACK}}; border: 1px solid {{BORDER}}; border-radius: 9px; }"
        "QPushButton[homeThemeSegment=\"true\"] { min-width: 0px; min-height: 24px; padding: 1px 10px; border: 1px solid transparent; border-radius: 7px; background: transparent; color: {{TEXT_SECONDARY}}; }"
        "QPushButton[homeThemeSegment=\"true\"]:hover:enabled { background: {{HOVER}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton[homeThemeSegment=\"true\"]:focus:enabled { border-color: transparent; outline: 0; }"
        "QPushButton[homeThemeSegment=\"true\"]:checked:enabled { background: {{ELEVATED}}; border-color: {{BORDER}}; color: {{TEXT_PRIMARY}}; font-weight: 600; }"
        "QPushButton[homeThemeSegment=\"true\"]:checked:focus:enabled { border-color: {{BORDER}}; outline: 0; }"
        "QPushButton[segmentedItem=\"true\"]:focus:enabled, QToolButton[segmentedItem=\"true\"]:focus:enabled, QWidget QToolButton[segmentedItem=\"true\"]:focus:enabled { background: transparent; border: 0; outline: 0; }"
        "QPushButton[homeRailPill=\"true\"] { min-width: 0px; min-height: 20px; padding: 1px 8px; border: 0; border-radius: 6px; background: {{SEGMENTED_TRACK}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton[homeRailPill=\"true\"]:hover:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; }"
        "QPushButton[homeRailFilterPill=\"true\"] { min-width: 0px; min-height: 20px; padding: 1px 8px; border: 0; border-radius: 6px; background: transparent; color: {{TEXT_SECONDARY}}; }"
        "QPushButton[homeRailFilterPill=\"true\"]:hover:enabled { background: {{SEGMENTED_TRACK}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton[homeRailFilterPill=\"true\"]:checked:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; font-weight: 600; }"
        "QPushButton[homeFolderNode=\"true\"] { min-width: 0px; min-height: 24px; padding: 1px 6px; border: 0; border-radius: 6px; background: transparent; color: {{TEXT_SECONDARY}}; font-weight: 600; text-align: left; }"
        "QPushButton[homeFolderNode=\"true\"]:hover:enabled { background: {{SEGMENTED_TRACK}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton[homeRailFooter=\"true\"] { min-width: 0px; min-height: 26px; padding: 2px 6px; border: 0; border-radius: 6px; background: transparent; color: {{TEXT_SECONDARY}}; }"
        "QPushButton[homeRailFooter=\"true\"]:hover:enabled { background: {{SEGMENTED_TRACK}}; color: {{TEXT_PRIMARY}}; }"
        "QPushButton[homeRailFooter=\"true\"]:pressed:enabled { background: {{ACCENT_SOFT}}; color: {{ACCENT_TEXT}}; }"
        "QFrame[splitHeader=\"true\"] { background: {{SIDEBAR}}; border: 0; border-bottom: 1px solid {{BORDER}}; }"
        "QToolButton[splitClose=\"true\"] { min-width: 24px; max-width: 24px; min-height: 24px; max-height: 24px; padding: 0px; border: 0; border-radius: 6px; background: transparent; }"
        "QToolButton[splitClose=\"true\"]:hover { background: {{HOVER}}; }"
        "QSplitter#sessionSplitView::handle:horizontal { width: 1px; border-left: 2px solid {{CANVAS}}; border-right: 2px solid {{CANVAS}}; background: {{BORDER}}; }"
        "QTabBar QToolButton { min-height: 0px; min-width: 0px; padding: 0px; border: 0; border-radius: 4px; background: {{SURFACE}}; }"
        "QKeySequenceEdit QLineEdit { min-height: 0px; padding: 1px 6px; }"
    );

    const QPair<const char*, QString> replacements[] = {
        {"{{CANVAS}}", toCssRgba(tk.canvas)},
        {"{{SIDEBAR}}", toCssRgba(tk.sidebar)},
        {"{{SURFACE}}", toCssRgba(tk.surface)},
        {"{{ELEVATED}}", toCssRgba(tk.elevated)},
        {"{{SUNKEN}}", toCssRgba(tk.sunken)},
        {"{{SEGMENTED_TRACK}}", toCssRgba(tk.segmentedTrack)},
        {"{{BTN_TOP_EDGE}}", toCssRgba(btnTopEdge)},
        {"{{BTN_BOTTOM_EDGE}}", toCssRgba(btnBottomEdge)},
        {"{{PILL_SHADOW_EDGE}}", toCssRgba(pillShadowEdge)},
        {"{{ALT_ROW}}", toCssRgba(altRowBg)},
        {"{{BORDER}}", toCssRgba(tk.border)},
        {"{{BORDER_STRONG}}", toCssRgba(tk.borderStrong)},
        {"{{TEXT_PRIMARY}}", toCssRgba(tk.textPrimary)},
        {"{{TEXT_SECONDARY}}", toCssRgba(tk.textSecondary)},
        {"{{TEXT_MUTED}}", toCssRgba(tk.textMuted)},
        {"{{TEXT_DISABLED}}", toCssRgba(tk.textDisabled)},
        {"{{ACCENT}}", toCssRgba(tk.accent)},
        {"{{ACCENT_FILL}}", toCssRgba(tk.accentFill)},
        {"{{ACCENT_TEXT}}", toCssRgba(accentText)},
        {"{{PRIMARY_FG}}", toCssRgba(primaryFg)},
        {"{{CANCEL_BG}}", toCssRgba(cancelBg)},
        {"{{CANCEL_FG}}", toCssRgba(cancelFg)},
        {"{{ACCENT_HOVER}}", toCssRgba(tk.accentHover)},
        {"{{ACCENT_PRESSED}}", toCssRgba(tk.accentPressed)},
        {"{{ACCENT_SOFT}}", toCssRgba(tk.accentSoft)},
        {"{{SELECT_BG}}", toCssRgba(selectBg)},
        {"{{INACTIVE_SELECT_BG}}", toCssRgba(inactiveSelectBg)},
        {"{{ACCENT_BORDER}}", toCssRgba(tk.accentBorder)},
        {"{{HOVER}}", toCssRgba(hoverSurface)},
        {"{{PRESSED}}", toCssRgba(pressedSurface)},
        {"{{TAB_BG}}", toCssRgba(tabBarBg)},
        {"{{SCROLL_HANDLE}}", toCssRgba(scrollHandle)},
        {"{{SCROLL_HOVER}}", toCssRgba(scrollHover)},
        {"{{SCROLL_PRESSED}}", toCssRgba(scrollPressed)},
        {"{{PROGRESS_CHUNK}}", toCssRgba(progressChunk)},
        {"{{DANGER}}", toCssRgba(tk.danger)},
        {"{{DANGER_BG}}", toCssRgba(dangerBg)},
        {"{{DANGER_HOVER}}", toCssRgba(dangerHover)},
        {"{{DANGER_PRESSED}}", toCssRgba(dangerPressed)},
        {"{{DANGER_TEXT}}", toCssRgba(tk.dangerText)},
        {"{{DANGER_BORDER}}", toCssRgba(dangerBorder)},
        {"{{WARNING_BG}}", toCssRgba(warningBg)},
        {"{{WARNING_BORDER}}", toCssRgba(warningBorder)},
        {"{{SUCCESS_BG}}", toCssRgba(successBg)},
        {"{{SUCCESS_BORDER}}", toCssRgba(successBorder)},
        {"{{GROOVE}}", toCssRgba(grooveBg)},
        {"{{SLIDER_HANDLE}}", toCssRgba(sliderHandle)},
        {"{{SLIDER_BORDER}}", toCssRgba(sliderBorder)},
        {"{{CHEVRON_DOWN}}", chevronDown},
        {"{{CHEVRON_UP}}", chevronUp},
        {"{{CHEVRON_RIGHT}}", chevronRight}
    };
    for (const auto& pair : replacements) {
        qss.replace(QLatin1String(pair.first), pair.second);
    }
    cache[slot].version = currentVer;
    cache[slot].qss = qss;
    return qss;
}

} // namespace apptheme
