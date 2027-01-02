#include "applecolordialog.h"
#include "apptheme.h"
#include "bfc_ui_test_support.h"
#include "cachedoverviewlane.h"
#include "colorswatchwidget.h"
#include "diffoverviewwidget.h"
#include "dropoverlay.h"
#include "emptystateoverlay.h"
#include "externalchangebanner.h"
#include "formatregistry.h"
#include "i18n.h"
#include "iworkflowpage.h"
#include "pairedresultview.h"
#include "responsivecommandbar.h"
#include "segmentedgroup.h"
#include "sessiondefaults.h"
#include "sessionrulesdialog.h"
#include "settingsstore.h"
#include "smoothscroll.h"
#include "toastwidget.h"
#include "toggleswitch.h"
#include "workflowux.h"

#include <QApplication>
#include <QButtonGroup>
#include <QTimer>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QGuiApplication>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QTextDocument>
#include <QTranslator>
#include <QSpinBox>
#include <QTableView>
#include <QTemporaryDir>
#include <QStyle>
#include <QStyleHints>
#include <QTabBar>
#include <QTest>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace {

double relLuminance(const QColor& c)
{
    auto lin = [](double v) {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}

double contrastRatio(const QColor& fg, const QColor& bg)
{
    const double l1 = relLuminance(fg);
    const double l2 = relLuminance(bg);
    const double hi = qMax(l1, l2);
    const double lo = qMin(l1, l2);
    return (hi + 0.05) / (lo + 0.05);
}

class PaintCountWidget final : public QWidget {
public:
    explicit PaintCountWidget(QWidget* parent = nullptr) : QWidget(parent)
    {
        setProperty("bfcThemeAware", true);
    }
    int paints = 0;
protected:
    void paintEvent(QPaintEvent*) override { ++paints; }
};

} // namespace

class AppThemeKitTest final : public QObject {
    Q_OBJECT

private slots:
    void testApplicationStyleAndColorScheme()
    {
        QVERIFY(qApp != nullptr);
        QVERIFY(qApp->style() != nullptr);
        QCOMPARE(qApp->property("bfcBaseStyleName").toString(), QStringLiteral("fusion"));
        QVERIFY(QGuiApplication::styleHints()->showShortcutsInContextMenus());
        QVERIFY(qApp->property("bfcDialogFrameHookInstalled").toBool());

        const apptheme::Mode saved = apptheme::currentMode();
        const bool supportsSchemeOverride =
            QGuiApplication::platformName() != QLatin1String("offscreen");
        apptheme::setMode(apptheme::Mode::Dark);
        apptheme::applyApplicationStyle(*qApp);
        QVERIFY(apptheme::isDark());
        if (supportsSchemeOverride) {
            QCOMPARE(QGuiApplication::styleHints()->colorScheme(), Qt::ColorScheme::Dark);
        }

        apptheme::setMode(apptheme::Mode::Light);
        apptheme::applyApplicationStyle(*qApp);
        QVERIFY(!apptheme::isDark());
        if (supportsSchemeOverride) {
            QCOMPARE(QGuiApplication::styleHints()->colorScheme(), Qt::ColorScheme::Light);
        }

        apptheme::setMode(apptheme::Mode::System);
        apptheme::applyApplicationStyle(*qApp);
        // Should not hang or recurse when unsetting back to System.
        apptheme::setMode(saved);
        apptheme::applyApplicationStyle(*qApp);
    }

    void testTokensContrastAndRgba()
    {
        const apptheme::Tokens lt = apptheme::tokens(false);
        const apptheme::Tokens dk = apptheme::tokens(true);

        QCOMPARE(lt.canvas.name(QColor::HexRgb).toUpper(), QStringLiteral("#F5F5F7"));
        QCOMPARE(lt.surface.name(QColor::HexRgb).toUpper(), QStringLiteral("#FFFFFF"));
        QCOMPARE(lt.textPrimary.name(QColor::HexRgb).toUpper(), QStringLiteral("#1D1D1F"));
        QCOMPARE(lt.textSecondary.name(QColor::HexRgb).toUpper(), QStringLiteral("#6E6E73"));
        QCOMPARE(lt.accent.name(QColor::HexRgb).toUpper(), QStringLiteral("#007AFF"));
        QCOMPARE(lt.danger.name(QColor::HexRgb).toUpper(), QStringLiteral("#FF3B30"));
        QCOMPARE(lt.warning.name(QColor::HexRgb).toUpper(), QStringLiteral("#FF9500"));
        QCOMPARE(lt.success.name(QColor::HexRgb).toUpper(), QStringLiteral("#34C759"));

        QCOMPARE(dk.canvas.name(QColor::HexRgb).toUpper(), QStringLiteral("#1C1C1E"));
        QCOMPARE(dk.surface.name(QColor::HexRgb).toUpper(), QStringLiteral("#2C2C2E"));
        QCOMPARE(dk.elevated.name(QColor::HexRgb).toUpper(), QStringLiteral("#3A3A3C"));
        QCOMPARE(dk.textPrimary.name(QColor::HexRgb).toUpper(), QStringLiteral("#F5F5F7"));
        QCOMPARE(dk.textSecondary.name(QColor::HexRgb).toUpper(), QStringLiteral("#98989D"));
        QCOMPARE(dk.accent.name(QColor::HexRgb).toUpper(), QStringLiteral("#0A84FF"));
        QCOMPARE(dk.danger.name(QColor::HexRgb).toUpper(), QStringLiteral("#FF453A"));

        // WCAG >= 4.5:1 checks
        QVERIFY2(contrastRatio(lt.textSecondary, lt.surface) >= 4.5,
                 "Light text.secondary on surface must be >= 4.5:1");
        QVERIFY2(contrastRatio(lt.textSecondary, lt.canvas) >= 4.5,
                 "Light text.secondary on canvas must be >= 4.5:1");
        QVERIFY2(contrastRatio(dk.textSecondary, dk.canvas) >= 4.5,
                 "Dark text.secondary on canvas must be >= 4.5:1");
        QVERIFY2(contrastRatio(QColor(Qt::white), lt.accentFill) >= 4.5,
                 "Light primary button text on accentFill must be >= 4.5:1");
        QVERIFY2(contrastRatio(QColor(Qt::white), dk.accentFill) >= 4.5,
                 "Dark primary button text on accentFill must be >= 4.5:1");
        QVERIFY2(contrastRatio(QColor(Qt::white), lt.dangerText) >= 4.5,
                 "Light cancel button text on dangerText must be >= 4.5:1");
        QVERIFY2(contrastRatio(QColor(Qt::white), QColor(QStringLiteral("#C92A2A"))) >= 4.5,
                 "Dark cancel button text on dark cancel bg must be >= 4.5:1");
        QVERIFY(apptheme::bookmarkColor(false) != apptheme::bookmarkColor(true));

        // Alpha-preserving CSS serialization & opaque blend for DWM
        QVERIFY(lt.border.alpha() < 255);
        QVERIFY(apptheme::toCssRgba(lt.border).startsWith(QStringLiteral("rgba(")));
        QVERIFY(apptheme::toCssRgba(dk.border).startsWith(QStringLiteral("rgba(")));
        const QColor opaqueBorder = apptheme::blendOver(lt.border, lt.canvas);
        QCOMPARE(opaqueBorder.alpha(), 255);
        QVERIFY(opaqueBorder != Qt::black);

        // Diff colors distinct from surface (including Moved v7.7.0-1 WCAG >= 4.5:1)
        QVERIFY(apptheme::defaultDiffColor(apptheme::DiffColorRole::Different, false) != lt.surface);
        QVERIFY(apptheme::defaultDiffColor(apptheme::DiffColorRole::Different, true) != dk.surface);
        QVERIFY(apptheme::defaultDiffColor(apptheme::DiffColorRole::Equal, true) != dk.surface);
        const QColor movedLt = apptheme::defaultDiffColor(apptheme::DiffColorRole::Moved, false);
        const QColor movedDk = apptheme::defaultDiffColor(apptheme::DiffColorRole::Moved, true);
        QVERIFY(movedLt != lt.surface && movedDk != dk.surface);
        QVERIFY(bfctest::contrastRatio(lt.textPrimary, movedLt) >= 4.5);
        QVERIFY(bfctest::contrastRatio(dk.textPrimary, movedDk) >= 4.5);

        // Hatch brush
        QCOMPARE(apptheme::missingHatchBrush(false).style(), Qt::BDiagPattern);
        QCOMPARE(apptheme::missingHatchBrush(true).style(), Qt::BDiagPattern);
        QVERIFY(apptheme::missingHatchBrush(false).color() != apptheme::missingHatchBrush(true).color());

        // QML token map: must emit QColor/QML-parseable hex strings (never CSS rgba())
        for (bool dark : {false, true}) {
            const QVariantMap map = apptheme::themeTokensMap(dark);
            for (const char* key : {"canvas", "sidebar", "surface", "elevated", "sunken", "segmentedTrack", "cardHover",
                                    "border", "borderStrong", "borderOpaque", "edgeLight", "edgeShadow",
                                    "textPrimary", "textSecondary", "textMuted", "textDisabled",
                                    "accent", "accentFill", "accentHover", "accentSoft", "accentBorder",
                                    "accentForeground", "danger", "dangerText", "dangerSoft", "dangerBorder",
                                    "warning", "success"}) {
                const QString value = map.value(QLatin1String(key)).toString();
                QVERIFY2(map.contains(QLatin1String(key)) && !value.isEmpty(), key);
                QVERIFY2(!value.startsWith(QStringLiteral("rgba(")), key);
                QVERIFY2(QColor::fromString(value).isValid(), key);
            }
            const QColor borderColor = QColor::fromString(map.value(QStringLiteral("border")).toString());
            QVERIFY(borderColor.isValid() && borderColor.alpha() > 0 && borderColor.alpha() < 255);
        }
    }

    void testStyleSheetCoversControlsAndAssets()
    {
        for (bool dark : {false, true}) {
            const QString qss = apptheme::buildStyleSheet(dark);
            QVERIFY(qss.contains(QStringLiteral("QSlider::groove:horizontal")));
            QVERIFY(qss.contains(QStringLiteral("QCheckBox::indicator:checked")));
            QVERIFY(qss.contains(QStringLiteral("QRadioButton::indicator:checked")));
            QVERIFY(qss.contains(QStringLiteral("QTableCornerButton::section")));
            QVERIFY(qss.contains(QStringLiteral("QComboBox::drop-down")));
            QVERIFY(qss.contains(QStringLiteral("QSpinBox::up-button")));
            QVERIFY(qss.contains(QStringLiteral("QTreeView::branch")));
            QVERIFY(qss.contains(QStringLiteral("QFrame[frameShape=\"4\"]")));
            QVERIFY(qss.contains(QStringLiteral("QFrame#compareToast")));
            QVERIFY(qss.contains(QStringLiteral("QToolButton[compactAction=\"true\"]")));
            QVERIFY(qss.contains(QStringLiteral("border-radius: 11px")));
            QVERIFY(qss.contains(QStringLiteral("segmentedItem=\"true\"")));
            QVERIFY(qss.contains(QStringLiteral("unifiedGroup=\"true\"")));
            const QString accentHex = apptheme::toCssRgba(apptheme::tokens(dark).accent);
            QVERIFY(!qss.contains(QStringLiteral("border-top: 2px solid ") + accentHex));
            QVERIFY(!qss.contains(QStringLiteral("border-top-left-radius: 8px")));
            QVERIFY(qss.contains(QStringLiteral("rgba(")));
            QVERIFY(!qss.contains(QStringLiteral("{{")));
            QVERIFY(!qss.contains(QStringLiteral("font-size: 12px")));
            QVERIFY(!qss.contains(QStringLiteral("font-size: 11px")));
        }

        // Verify QSS SVG resources actually exist in qrc
        for (const char* path : {
                 ":/bfc_qss/check_white.svg",
                 ":/bfc_qss/check_indeterminate.svg",
                 ":/bfc_qss/chevron_down_light.svg",
                 ":/bfc_qss/chevron_down_dark.svg",
                 ":/bfc_qss/chevron_up_light.svg",
                 ":/bfc_qss/chevron_up_dark.svg",
                 ":/bfc_qss/chevron_right_light.svg",
                 ":/bfc_qss/chevron_right_dark.svg"}) {
            QVERIFY2(QFile::exists(QLatin1String(path)), path);
        }
    }

    void testKitPrimitivesZeroInlineStyleSheet()
    {
        PairedResultView paired;
        QLabel* leftTitle = paired.findChild<QLabel*>(QStringLiteral("pairedLeftTitle"));
        QLabel* rightTitle = paired.findChild<QLabel*>(QStringLiteral("pairedRightTitle"));
        QVERIFY(leftTitle && leftTitle->styleSheet().isEmpty() && leftTitle->property("paneHeader").toBool());
        QVERIFY(rightTitle && rightTitle->styleSheet().isEmpty() && rightTitle->property("paneHeader").toBool());

        ToastWidget toast;
        toast.showMessage(QStringLiteral("测试提示"));
        QVERIFY(toast.styleSheet().isEmpty());
        QVERIFY(toast.property("bfcThemeAware").toBool());

        ColorSwatchWidget swatch;
        swatch.resize(24, 24);
        swatch.setColor(QColor(0, 122, 255, 180));
        QVERIFY(swatch.hasColor());
        QVERIFY(swatch.styleSheet().isEmpty());
        QVERIFY(!swatch.grab().isNull());
        swatch.clearColor();
        QVERIFY(!swatch.hasColor());
        QVERIFY(!swatch.grab().isNull());

        DiffOverviewWidget overview;
        QVERIFY(overview.property("bfcThemeAware").toBool());
    }

    void testRefreshPreferencesAndStatusBarHeight()
    {
        QWidget host;
        auto* lay = new QVBoxLayout(&host);
        auto* themeAware = new PaintCountWidget(&host);
        themeAware->setMinimumSize(40, 40);
        lay->addWidget(themeAware);
        host.resize(100, 100);
        host.show();
        QVERIFY(QTest::qWaitFor([themeAware]() { return themeAware->paints > 0; }, 1000));
        const int before = themeAware->paints;
        workflowux::refreshPagePreferences(&host);
        QVERIFY(QTest::qWaitFor([themeAware, before]() { return themeAware->paints > before; }, 1000));
        QVERIFY(themeAware->paints > before);

        // Default font keeps status bar compact (<= 28px), larger font grows cleanly
        QWidget defaultBar;
        workflowux::setStatusBar(&defaultBar);
        QVERIFY(defaultBar.maximumHeight() <= 28);

        QWidget bigFontBar;
        QFont f = bigFontBar.font();
        f.setPointSize(20);
        bigFontBar.setFont(f);
        workflowux::setStatusBar(&bigFontBar);
        QVERIFY(bigFontBar.minimumHeight() > 28);
        QVERIFY(bigFontBar.maximumHeight() >= bigFontBar.minimumHeight());
    }

    void testResponsiveBarDynamicOverflow()
    {
        QWidget win;
        win.resize(1300, 400);
        auto* bar = new ResponsiveCommandBar(QStringLiteral("testCmdBar"), &win);
        for (int i = 0; i < 6; ++i) {
            auto* btn = new QPushButton(QStringLiteral("非常长的工具栏命令按钮_%1").arg(i), bar);
            btn->setMinimumWidth(140);
            bar->addButton(btn, i == 0 ? ResponsiveCommandBar::Essential : ResponsiveCommandBar::Secondary);
        }
        bar->resize(360, 32);
        win.show();
        QCoreApplication::processEvents();
        auto* overflow = bar->findChild<QToolButton*>(QStringLiteral("testCmdBarOverflow"));
        QVERIFY(overflow != nullptr);
        QVERIFY(overflow->isVisible());
    }

    void testSessionTabBarWidthAndCalmText()
    {
        QWidget host;
        QTabBar* tabs = workflowux::createTitle(&host, QStringLiteral("bootstrap_v5.3.2.css ↔ bootstrap_v5.3.3.css"));
        QVERIFY(tabs != nullptr);
        host.resize(600, 60);
        host.show();
        QCoreApplication::processEvents();
        const int tabWidth = tabs->tabRect(0).width();
        QVERIFY2(tabWidth > 260 && tabWidth <= 340,
                 qPrintable(QStringLiteral("Expected active tab width in (260, 340], got %1").arg(tabWidth)));

        const apptheme::Mode saved = apptheme::currentMode();
        auto countAccentPixelsInMidBand = [](const QImage& img, const QColor& accent) {
            int hits = 0;
            const int y0 = img.height() / 3;
            const int y1 = (img.height() * 2) / 3;
            for (int y = y0; y < y1; ++y) {
                for (int x = 0; x < img.width(); ++x) {
                    const QColor px = img.pixelColor(x, y);
                    if (qAbs(px.red() - accent.red()) < 24
                        && qAbs(px.green() - accent.green()) < 24
                        && qAbs(px.blue() - accent.blue()) < 24) {
                        ++hits;
                    }
                }
            }
            return hits;
        };
        apptheme::setMode(apptheme::Mode::Light);
        const QImage lightImg = tabs->grab().toImage();
        QVERIFY(!lightImg.isNull());
        QCOMPARE(countAccentPixelsInMidBand(lightImg, apptheme::tokens(false).accent), 0);
        apptheme::setMode(apptheme::Mode::Dark);
        const QImage darkImg = tabs->grab().toImage();
        QVERIFY(!darkImg.isNull());
        QCOMPARE(countAccentPixelsInMidBand(darkImg, apptheme::tokens(true).accent), 0);
        apptheme::setMode(saved);
    }

    void testV74ApplePrimitivesAndContracts()
    {
        QWidget host;
        auto* lay = new QVBoxLayout(&host);

        // ToggleSwitch must inherit QCheckBox and expose standard API
        auto* sw = new ToggleSwitch(QStringLiteral("启用平滑滚动"), &host);
        sw->setObjectName(QStringLiteral("testToggleSwitch"));
        QVERIFY(host.findChild<QCheckBox*>(QStringLiteral("testToggleSwitch")) == sw);
        QVERIFY(!sw->isChecked());
        sw->setChecked(true);
        QVERIFY(sw->isChecked());
        QCOMPARE(sw->thumbPos(), 1.0);
        QVERIFY(sw->styleSheet().isEmpty());
        QVERIFY(!sw->grab().isNull());
        lay->addWidget(sw);

        // SegmentedGroup wraps existing buttons without altering objectName
        auto* seg = new SegmentedGroup(&host);
        auto* group = new QButtonGroup(seg);
        auto* bAll = new QPushButton(QStringLiteral("全部"), seg);
        auto* bDiff = new QPushButton(QStringLiteral("差异"), seg);
        bAll->setObjectName(QStringLiteral("keepAllObj"));
        bDiff->setObjectName(QStringLiteral("keepDiffObj"));
        bAll->setCheckable(true);
        bDiff->setCheckable(true);
        bAll->setChecked(true);
        group->addButton(bAll);
        group->addButton(bDiff);
        seg->setButtons({bAll, bDiff});
        QCOMPARE(seg->findChild<QPushButton*>(QStringLiteral("keepAllObj")), bAll);
        QCOMPARE(seg->findChild<QPushButton*>(QStringLiteral("keepDiffObj")), bDiff);
        QVERIFY(bAll->property("segmentedItem").toBool());
        bDiff->setChecked(true);
        QVERIFY(bDiff->isChecked());
        lay->addWidget(seg);

        // EmptyStateOverlay attaches, renders, and fires action
        QWidget pane(&host);
        pane.resize(320, 220);
        auto* overlay = new EmptyStateOverlay;
        overlay->setIcon(apptheme::IconId::FolderCompare);
        overlay->setTitle(QStringLiteral("尚未选择比较文件"));
        overlay->setDescription(QStringLiteral("拖入文件或点击下方按钮开始比较"));
        bool clicked = false;
        overlay->setAction(QStringLiteral("选择文件"), [&clicked]() { clicked = true; });
        overlay->attachTo(&pane);
        overlay->show();
        lay->addWidget(&pane);

        host.resize(420, 360);
        host.show();
        QCoreApplication::processEvents();
        QCOMPARE(overlay->size(), pane.size());
        QVERIFY(!overlay->grab().isNull());
        auto* cta = overlay->findChild<QPushButton*>(QStringLiteral("emptyStateAction"));
        QVERIFY(cta != nullptr && cta->isVisible());
        cta->click();
        QVERIFY(clicked);

        // Disclosure button helper replaces Qt::RightArrow with SF Symbols chevron
        QToolButton disc;
        workflowux::setDisclosureButton(&disc, false, QStringLiteral("高级选项"));
        QCOMPARE(disc.arrowType(), Qt::NoArrow);
        QVERIFY(!disc.icon().isNull());
        workflowux::setDisclosureButton(&disc, true);
        QCOMPARE(disc.arrowType(), Qt::NoArrow);

        // Slimmed DiffOverviewWidget default sizeHint is 14-16px
        DiffOverviewWidget overview;
        QVERIFY(overview.sizeHint().width() >= 14 && overview.sizeHint().width() <= 16);
    }

    void testUiAuditGeometryAndContrast()
    {
        // 1. Both Light & Dark production tokens must satisfy WCAG AA (>= 4.5:1)
        for (const bool dark : {false, true}) {
            const apptheme::Tokens tk = apptheme::tokens(dark);
            QVERIFY2(bfctest::contrastRatio(tk.textPrimary, tk.surface) >= 4.5,
                     qPrintable(QStringLiteral("textPrimary/surface contrast low (dark=%1)").arg(dark)));
            QVERIFY2(bfctest::contrastRatio(tk.textPrimary, tk.canvas) >= 4.5,
                     qPrintable(QStringLiteral("textPrimary/canvas contrast low (dark=%1)").arg(dark)));
            QVERIFY2(bfctest::contrastRatio(tk.textSecondary, tk.surface) >= 4.5,
                     qPrintable(QStringLiteral("textSecondary/surface contrast low (dark=%1)").arg(dark)));
            QVERIFY2(bfctest::contrastRatio(QColor(Qt::white), tk.accentFill) >= 4.5,
                     qPrintable(QStringLiteral("white/accentFill contrast low (dark=%1)").arg(dark)));
            QVERIFY2(bfctest::contrastRatio(tk.dangerText, tk.surface) >= 4.5,
                     qPrintable(QStringLiteral("dangerText/surface contrast low (dark=%1)").arg(dark)));
        }
        // Sanity check: low-contrast pair is detected (< 4.5)
        QVERIFY(bfctest::contrastRatio(QColor(QStringLiteral("#999999")), QColor(QStringLiteral("#BBBBBB"))) < 2.0);

        // 2. Clean Apple layout passes with 0 issues
        QWidget cleanHost;
        auto* cleanLay = new QHBoxLayout(&cleanHost);
        auto* okLabel = new QLabel(QStringLiteral("比较结果"), &cleanHost);
        auto* okBtn = new QPushButton(QStringLiteral("重新比较"), &cleanHost);
        cleanLay->addWidget(okLabel);
        cleanLay->addWidget(okBtn);
        cleanHost.resize(320, 48);
        cleanHost.show();
        QCoreApplication::processEvents();
        const bfctest::UiAuditReport cleanRep = bfctest::auditWidgetTree(&cleanHost);
        QVERIFY2(cleanRep.ok(), qPrintable(cleanRep.summary()));
        QVERIFY(cleanRep.widgetsScanned >= 3);

        // 3. Adversarial broken layout: auditor MUST catch clipping, overlap, out-of-bounds & legacy mnemonic
        QWidget brokenHost;
        brokenHost.resize(200, 80);
        auto* clipped = new QLabel(QStringLiteral("这是一段一定会被截断的超长标签文本内容"), &brokenHost);
        clipped->setObjectName(QStringLiteral("clippedLabel"));
        clipped->setGeometry(8, 8, 36, 22);
        auto* overlapA = new QPushButton(QStringLiteral("会话(S)"), &brokenHost);
        overlapA->setObjectName(QStringLiteral("overlapA"));
        overlapA->setGeometry(10, 36, 90, 28);
        auto* overlapB = new QPushButton(QStringLiteral("重叠按钮"), &brokenHost);
        overlapB->setObjectName(QStringLiteral("overlapB"));
        overlapB->setGeometry(50, 36, 180, 28); // overlaps overlapA AND overflows brokenHost width=200
        brokenHost.show();
        QCoreApplication::processEvents();

        const bfctest::UiAuditReport brokenRep = bfctest::auditWidgetTree(&brokenHost);
        QVERIFY(!brokenRep.ok());
        QStringList cats;
        for (const auto& issue : brokenRep.issues) {
            cats << issue.category;
        }
        QVERIFY2(cats.contains(QStringLiteral("TextClipped")), qPrintable(brokenRep.summary()));
        QVERIFY2(cats.contains(QStringLiteral("SiblingOverlap")), qPrintable(brokenRep.summary()));
        QVERIFY2(cats.contains(QStringLiteral("OutOfBounds")), qPrintable(brokenRep.summary()));
        QVERIFY2(cats.contains(QStringLiteral("LegacyMnemonic")), qPrintable(brokenRep.summary()));
    }

    void testSyntaxColorsAndDarkPalette()
    {
        const apptheme::Tokens lt = apptheme::tokens(false);
        const apptheme::Tokens dk = apptheme::tokens(true);
        const apptheme::SyntaxColors lightSyntax = apptheme::syntaxColors(false);
        const apptheme::SyntaxColors darkSyntax = apptheme::syntaxColors(true);
        for (const QColor& c : {lightSyntax.keyword, lightSyntax.type, lightSyntax.string,
                                lightSyntax.number, lightSyntax.comment, lightSyntax.accent}) {
            QVERIFY(c.isValid());
            QVERIFY2(contrastRatio(c, lt.surface) >= 3.0, qPrintable(c.name()));
        }
        for (const QColor& c : {darkSyntax.keyword, darkSyntax.type, darkSyntax.string,
                                darkSyntax.number, darkSyntax.comment, darkSyntax.accent}) {
            QVERIFY(c.isValid());
            QVERIFY2(contrastRatio(c, dk.surface) >= 3.0, qPrintable(c.name()));
        }
        QVERIFY(!apptheme::isDarkPalette(apptheme::buildPalette(false)));
        QVERIFY(apptheme::isDarkPalette(apptheme::buildPalette(true)));
    }

    void testV79SessionRulesDialogAndDropOverlay()
    {
        QWidget host;
        host.resize(640, 420);
        host.show();
        QCoreApplication::processEvents();

        SessionRulesDialog dlg(QStringLiteral("测试规则"), &host);
        auto* tab1 = new QWidget(&dlg);
        auto* cb = new ToggleSwitch(QStringLiteral("忽略空白"), tab1);
        auto* sp = new QSpinBox(tab1);
        sp->setRange(0, 100);
        sp->setValue(10);
        auto* le = new QLineEdit(QStringLiteral("abc"), tab1);
        auto* t1Lay = new QVBoxLayout(tab1);
        t1Lay->addWidget(SessionRulesDialog::createGroupCard(QStringLiteral("分组 A"), {cb, sp, le}, tab1));
        dlg.addTab(QStringLiteral("常规"), tab1);

        auto* tab2 = new QWidget(&dlg);
        auto* cb2 = new ToggleSwitch(QStringLiteral("次要选项"), tab2);
        auto* t2Lay = new QVBoxLayout(tab2);
        t2Lay->addWidget(cb2);
        dlg.addTab(QStringLiteral("高级"), tab2);

        int appliedCount = 0;
        dlg.setApplyHandler([&appliedCount]() { ++appliedCount; });

        // Open, edit, and Cancel -> must roll back all controls
        dlg.openRules();
        QCoreApplication::processEvents();
        QVERIFY(dlg.isVisible());
        cb->setChecked(true);
        sp->setValue(42);
        le->setText(QStringLiteral("changed"));
        dlg.reject();
        QCoreApplication::processEvents();
        QVERIFY(!dlg.isVisible());
        QVERIFY(!cb->isChecked());
        QCOMPARE(sp->value(), 10);
        QCOMPARE(le->text(), QStringLiteral("abc"));
        QCOMPARE(appliedCount, 0);

        // Open, edit, switch tab, and Accept -> must retain edits and invoke applyHandler
        dlg.openRules();
        dlg.setCurrentTab(1);
        QCoreApplication::processEvents();
        QCOMPARE(dlg.currentTab(), 1);
        cb->setChecked(true);
        cb2->setChecked(true);
        dlg.accept();
        QCoreApplication::processEvents();
        QVERIFY(!dlg.isVisible());
        QVERIFY(cb->isChecked());
        QVERIFY(cb2->isChecked());
        QCOMPARE(appliedCount, 1);

        // DropOverlay 2-zone & 3-zone rendering
        DropOverlay drop(&host);
        drop.showForPosition(QPoint(50, 50), 1, 2);
        QCoreApplication::processEvents();
        QVERIFY(drop.isVisible());
        QCOMPARE(drop.size(), host.size());
        QCOMPARE(drop.zoneCount(), 2);
        QCOMPARE(drop.activeSide(), 1);
        QVERIFY(!drop.grab().isNull());
        drop.showForPosition(QPoint(320, 50), 1, 3);
        QCoreApplication::processEvents();
        QCOMPARE(drop.zoneCount(), 3);
        QCOMPARE(drop.activeSide(), 3);
        QVERIFY(!drop.grab().isNull());
        drop.hideOverlay();
        QVERIFY(!drop.isVisible());

        // Single-source workflow icons & image palette helpers
        for (const QString& wf : {QStringLiteral("folder"), QStringLiteral("foldersync"), QStringLiteral("foldermerge"),
                                  QStringLiteral("text"), QStringLiteral("merge"), QStringLiteral("table"),
                                  QStringLiteral("binary"), QStringLiteral("image"), QStringLiteral("archive"),
                                  QStringLiteral("executable"), QStringLiteral("media"), QStringLiteral("registry")}) {
            QVERIFY2(!apptheme::icon(apptheme::workflowIcon(wf)).isNull(), qPrintable(wf));
        }
        const auto cbLight = apptheme::checkerboardColors(false);
        const auto cbDark = apptheme::checkerboardColors(true);
        QVERIFY(cbLight.first != cbLight.second && cbDark.first != cbDark.second);
        const auto regLight = apptheme::regionHighlightColors(false, true);
        const auto regDark = apptheme::regionHighlightColors(true, false);
        QVERIFY(regLight.first.isValid() && regLight.second.alpha() > 0);
        QVERIFY(regDark.first.isValid() && regDark.second.alpha() > 0);

        // v7.9.0 Batch 2C: ExternalChangeBanner detect -> dismiss -> re-detect -> reload cycle
        QTemporaryDir extDir;
        QVERIFY(extDir.isValid());
        const QString fPath = extDir.filePath(QStringLiteral("watched.txt"));
        {
            QFile f(fPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("v1");
        }
        ExternalChangeBanner banner(&host);
        QString reloadedSid;
        connect(&banner, &ExternalChangeBanner::reloadRequested, this, [&](const QString& sid) {
            reloadedSid = sid;
        });
        banner.recordSnapshot(QStringLiteral("s1"), {fPath});
        QVERIFY(!banner.checkSession(QStringLiteral("s1"), {fPath}, false));
        QVERIFY(!banner.isVisible());

        // External modification (different size guarantees stamp change regardless of FS mtime granularity)
        {
            QFile f(fPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("v2-modified-externally");
        }
        QVERIFY(banner.checkSession(QStringLiteral("s1"), {fPath}, false));
        QVERIFY(banner.isVisible());

        // Dismiss -> must stay hidden for the same external state
        auto* dismissBtn = banner.findChild<QPushButton*>(QStringLiteral("externalChangeDismissButton"));
        auto* reloadBtn = banner.findChild<QPushButton*>(QStringLiteral("externalChangeReloadButton"));
        QVERIFY(dismissBtn && reloadBtn);
        dismissBtn->click();
        QVERIFY(!banner.isVisible());
        QVERIFY(!banner.checkSession(QStringLiteral("s1"), {fPath}, false));

        // Second external modification -> banner must resurface, Reload emits reloadRequested
        {
            QFile f(fPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("v3-modified-again-longer");
        }
        QVERIFY(banner.checkSession(QStringLiteral("s1"), {fPath}, true));
        QVERIFY(banner.isVisible());
        reloadBtn->click();
        QVERIFY(!banner.isVisible());
        QCOMPARE(reloadedSid, QStringLiteral("s1"));

        // Paths containing '#' and '!' must be tracked, and file->dir replacement must alert
        const QString specialPath = extDir.filePath(QStringLiteral("C#_note!1.txt"));
        {
            QFile f(specialPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("initial");
        }
        banner.recordSnapshot(QStringLiteral("s2"), {specialPath});
        QVERIFY(!banner.checkSession(QStringLiteral("s2"), {specialPath}, false));
        QVERIFY(QFile::remove(specialPath));
        QVERIFY(QDir().mkpath(specialPath));
        QVERIFY(banner.checkSession(QStringLiteral("s2"), {specialPath}, false));
        QVERIFY(banner.isVisible());

        // v9.3.0 Batch 2: ExternalChangeBanner live watch notification + auto-reload setting round-trip
        banner.clearAll();
        banner.recordSnapshot(QStringLiteral("s3"), {fPath});
        QVERIFY(!banner.hasActualFileChanges(QStringLiteral("s3")));
        {
            QFile f(fPath);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("v4-live-watch-updated");
        }
        QVERIFY(banner.hasActualFileChanges(QStringLiteral("s3")));
        QVERIFY(banner.notifyLiveChanges(QStringLiteral("s3"), {fPath}, true));
        QVERIFY(banner.isVisible());
        // Regression (v9.3.0 P1-6): Dismissing a live-change banner must persist across checkSession/notifyLiveChanges
        dismissBtn->click();
        QVERIFY(!banner.isVisible());
        QVERIFY(!banner.checkSession(QStringLiteral("s3"), {fPath}, true));
        QVERIFY(!banner.notifyLiveChanges(QStringLiteral("s3"), {fPath}, true));
        QVERIFY(!banner.isVisible());
        const bool origAutoReload = settingsstore::readAutoReloadExternalChanges();
        settingsstore::writeAutoReloadExternalChanges(true);
        QVERIFY(settingsstore::readAutoReloadExternalChanges());
        settingsstore::writeAutoReloadExternalChanges(false);
        QVERIFY(!settingsstore::readAutoReloadExternalChanges());
        settingsstore::writeAutoReloadExternalChanges(origAutoReload);
        banner.clearAll();
        QVERIFY(!banner.isVisible());
    }

    void testBatch1PerfAndUxContracts()
    {
        // 1. In-memory preferences mirror: 1,000 hot reads must incur 0 QSettings opens
        (void)apptheme::isDark();
        (void)apptheme::monoFontSize();
        (void)apptheme::customShortcut(QStringLiteral("recompare"));
        (void)formatregistry::rules();
        const std::uint64_t opensBefore = settingsstore::directOpenCount();
        for (int i = 0; i < 250; ++i) {
            (void)apptheme::isDark();
            (void)apptheme::monoFontSize();
            (void)apptheme::customShortcut(QStringLiteral("recompare"));
            (void)formatregistry::rules();
        }
        QCOMPARE(settingsstore::directOpenCount(), opensBefore);

        // 2. Quote-stripping path normalization (Windows Explorer Ctrl+Shift+C)
        QCOMPARE(workflowux::normalizePathInput(QStringLiteral("  \"C:\\foo\\bar.txt\"  ")),
                 QStringLiteral("C:\\foo\\bar.txt"));
        QCOMPARE(workflowux::normalizePathInput(QStringLiteral("'D:/a b/c.csv'")),
                 QStringLiteral("D:/a b/c.csv"));
        QWidget host;
        auto* lbl = new QLabel(&host);
        auto* edit = new QLineEdit(&host);
        auto* btn = new QPushButton(&host);
        workflowux::configurePathField(lbl, edit, btn, QStringLiteral("测试路径"));
        edit->setText(QStringLiteral("\"C:\\Users\\Demo\\file.bin\""));
        QCOMPARE(edit->text(), QStringLiteral("C:\\Users\\Demo\\file.bin"));

        // 3. DelayedBusyController: < 150ms task must not flash busy indicator
        int busyShows = 0;
        int busyHides = 0;
        workflowux::DelayedBusyController busy(&host, 150);
        busy.start([&](bool vis) {
            if (vis) ++busyShows;
            else ++busyHides;
        });
        QTimer* busyTimer = busy.findChild<QTimer*>();
        QVERIFY(busy.isActive() && !busy.isBusyVisible());
        QVERIFY(busyTimer && busyTimer->isActive() && busyTimer->interval() == 150);
        QCoreApplication::processEvents();
        QCOMPARE(busyShows, 0);
        busy.stop();
        QVERIFY(!busy.isActive() && !busyTimer->isActive());
        QCOMPARE(busyShows, 0);
        QCOMPARE(busyHides, 0);

        // 4. PairedResultView locks fixed row height for O(1) scrolling
        PairedResultView paired;
        QCOMPARE(paired.leftView()->verticalHeader()->sectionResizeMode(0), QHeaderView::Fixed);
        QCOMPARE(paired.rightView()->verticalHeader()->sectionResizeMode(0), QHeaderView::Fixed);

        // 5. CachedOverviewLane DPR-aware caching: hits on same DPR, rebuilds on DPR change
        overviewcache::CachedOverviewLane lane;
        int renders = 0;
        const auto renderFn = [&](QPainter& p) { ++renders; p.fillRect(0, 0, 16, 100, Qt::red); };
        const QPixmap& pm1 = lane.ensure(QSize(16, 100), 1.0, false, renderFn);
        QCOMPARE(renders, 1);
        QCOMPARE(pm1.size(), QSize(16, 100));
        (void)lane.ensure(QSize(16, 100), 1.0, false, renderFn);
        QCOMPARE(renders, 1);
        const QPixmap& pm2 = lane.ensure(QSize(16, 100), 1.5, false, renderFn);
        QCOMPARE(renders, 2);
        QCOMPARE(pm2.size(), QSize(24, 150));
        QCOMPARE(pm2.devicePixelRatio(), 1.5);
    }

    void testSessionRulesDialogApplyScopeDefaults()
    {
        class DummyWorkflow final : public QWidget, public IWorkflowPage {
        public:
            QString workflowId() const override { return workflowid::id(workflowid::kImage); }
            bool isBusy() const override { return false; }
            void requestCancel() override {}
            QJsonObject workflowSessionState() const override
            {
                return {{QStringLiteral("imageTolerance"), tol}, {QStringLiteral("imageLeftPath"), QStringLiteral("C:/tmp/a.png")}};
            }
            bool restoreWorkflowSessionState(const QJsonObject& s, QString*) override
            {
                tol = s.value(QStringLiteral("imageTolerance")).toInt(0);
                return true;
            }
            int tol = 12;
        };

        const QString wfId = workflowid::id(workflowid::kImage);
        const QJsonObject prevDefault = sessiondefaults::loadDefaultState(wfId);
        sessiondefaults::clearDefaultState(wfId);

        DummyWorkflow page;
        SessionRulesDialog dlg(QStringLiteral("测试规则"), &page);
        auto* tab = new QWidget(&dlg);
        dlg.addTab(QStringLiteral("常规"), tab);
        auto* scopeCombo = dlg.findChild<QComboBox*>(QStringLiteral("sessionRulesApplyScope"));
        QVERIFY(scopeCombo != nullptr && scopeCombo->count() == 2);

        dlg.openRules();
        QCOMPARE(dlg.applyScope(), SessionRulesDialog::ApplyScope::CurrentViewOnly);
        dlg.accept();
        QVERIFY(!sessiondefaults::hasDefaultState(wfId));

        QString savedWf;
        QObject::connect(&dlg, &SessionRulesDialog::defaultsUpdated, &dlg, [&](const QString& id) { savedWf = id; });
        dlg.openRules();
        QCOMPARE(dlg.applyScope(), SessionRulesDialog::ApplyScope::CurrentViewOnly);
        dlg.setApplyScope(SessionRulesDialog::ApplyScope::AlsoUpdateDefault);
        dlg.accept();
        QCOMPARE(savedWf, wfId);
        const QJsonObject stored = sessiondefaults::loadDefaultState(wfId);
        QCOMPARE(stored.value(QStringLiteral("imageTolerance")).toInt(-1), 12);
        QVERIFY(!stored.contains(QStringLiteral("imageLeftPath")));

        sessiondefaults::clearDefaultState(wfId);
        if (!prevDefault.isEmpty()) sessiondefaults::saveDefaultState(wfId, prevDefault);
    }

    void testPlainToolTipEscaping()
    {
        QCOMPARE(workflowux::escapePlainToolTip(QString()), QString());
        const QString plainSample = QStringLiteral("D:\\Docs\\a & b\\report.csv");
        QCOMPARE(workflowux::escapePlainToolTip(plainSample), plainSample);
        QVERIFY(!Qt::mightBeRichText(workflowux::escapePlainToolTip(plainSample)));

        const QStringList samples = {
            QStringLiteral("<b>bold</b> & <img src=\"\\\\attacker\\share\\x.png\">"),
            QStringLiteral("a & b < c > d \"quoted\""),
            QStringLiteral("line1\n  line2\n<script>alert(1)</script>")
        };
        for (const QString& raw : samples) {
            const QString escaped = workflowux::escapePlainToolTip(raw);
            QVERIFY2(Qt::mightBeRichText(escaped), qPrintable(escaped));
            QVERIFY(!escaped.contains(QStringLiteral("<img")));
            QVERIFY(!escaped.contains(QStringLiteral("<script")));
            QVERIFY(!escaped.contains(QStringLiteral("<b>")));

            QTextDocument doc;
            doc.setHtml(escaped);
            QCOMPARE(doc.toPlainText(), raw);
        }
    }

    void testV801ComboPopupSegmentedFocusAndThemeZeroReapply()
    {
        // 1. QComboBox popup must not truncate items or show spurious scrollbars/scrollers
        QWidget host;
        auto* lay = new QVBoxLayout(&host);
        auto* combo = new QComboBox(&host);
        combo->addItems({QStringLiteral("仅用于当前视图"),
                         QStringLiteral("同时更新为新建此类会话的默认值"),
                         QStringLiteral("快速比对（大小与修改时间）"),
                         QStringLiteral("内容规则比对")});
        lay->addWidget(combo);
        host.resize(360, 120);
        host.show();
        QCoreApplication::processEvents();

        QCOMPARE(qApp->style()->styleHint(QStyle::SH_ComboBox_Popup, nullptr, combo), 0);
        combo->showPopup();
        QCoreApplication::processEvents();
        QAbstractItemView* popupView = combo->view();
        QVERIFY(popupView != nullptr);
        QVERIFY(popupView->isVisible());
        QVERIFY2(!popupView->verticalScrollBar()->isVisible(),
                 "QComboBox popup with 4 items must not show vertical scrollbar or scroller");
        const QModelIndex lastIdx = combo->model()->index(combo->count() - 1, 0);
        const QRect lastRect = popupView->visualRect(lastIdx);
        QVERIFY2(lastRect.isValid() && lastRect.bottom() <= popupView->viewport()->rect().bottom(),
                 qPrintable(QStringLiteral("Last combo item truncated: itemBottom=%1 viewportBottom=%2")
                                .arg(lastRect.bottom()).arg(popupView->viewport()->rect().bottom())));
        combo->hidePopup();

        // 2. SegmentedGroup buttons must use TabFocus so mouse clicks do not leave dual focus rings
        auto* seg = new SegmentedGroup(&host);
        auto* b1 = new QToolButton(seg);
        b1->setText(QStringLiteral("全部"));
        b1->setCheckable(true);
        b1->setChecked(true);
        auto* b2 = new QToolButton(seg);
        b2->setText(QStringLiteral("差异"));
        b2->setCheckable(true);
        seg->setButtons({b1, b2});
        lay->addWidget(seg);
        QCOMPARE(b1->focusPolicy(), Qt::TabFocus);
        QCOMPARE(b2->focusPolicy(), Qt::TabFocus);

        // 3. PairedResultView must use ScrollPerPixel + Fixed row height
        PairedResultView paired(&host);
        QCOMPARE(paired.leftView()->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
        QCOMPARE(paired.rightView()->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
        QCOMPARE(paired.leftView()->verticalHeader()->sectionResizeMode(0), QHeaderView::Fixed);

        // 4. Same-lightness theme mode change must NOT invalidate styleVersion or re-apply QSS
        apptheme::setMode(apptheme::Mode::Light);
        apptheme::applyThemeToApplication(*qApp, false);
        const quint64 verBefore = apptheme::styleVersion();
        const int countBefore = qApp->property("bfcStyleSheetApplyCount").toInt();
        apptheme::setMode(apptheme::Mode::Light);
        apptheme::applyThemeToApplication(*qApp, false);
        QCOMPARE(apptheme::styleVersion(), verBefore);
        QCOMPARE(qApp->property("bfcStyleSheetApplyCount").toInt(), countBefore);
        // Cross-lightness change must apply QSS exactly once
        apptheme::setMode(apptheme::Mode::Dark);
        apptheme::applyThemeToApplication(*qApp, true);

        // 5. v8.0.1 Batch 3: ResponsiveCommandBar::OverflowOnly & i18n guardrails
        ResponsiveCommandBar bar(QStringLiteral("v801TestBar"), &host);
        auto* coreBtn = new QPushButton(QStringLiteral("核心"), &bar);
        auto* extraBtn = new QPushButton(QStringLiteral("低频动作"), &bar);
        bool extraClicked = false;
        QObject::connect(extraBtn, &QPushButton::clicked, &host, [&extraClicked]() { extraClicked = true; });
        bar.addButton(coreBtn, ResponsiveCommandBar::Essential);
        bar.addButton(extraBtn, ResponsiveCommandBar::OverflowOnly);
        bar.resize(1400, 32);
        bar.show();
        QCoreApplication::processEvents();
        QVERIFY(coreBtn->isVisible());
        QVERIFY(!extraBtn->isVisible());
        auto* moreBtn = bar.findChild<QToolButton*>(QStringLiteral("v801TestBarOverflow"));
        QVERIFY(moreBtn != nullptr && moreBtn->isVisible() && moreBtn->menu() != nullptr);
        QMetaObject::invokeMethod(moreBtn->menu(), "aboutToShow", Qt::DirectConnection);
        QAction* extraAct = nullptr;
        for (QAction* act : moreBtn->menu()->actions()) {
            if (act->isVisible() && act->text() == QStringLiteral("低频动作")) extraAct = act;
        }
        QVERIFY(extraAct != nullptr);
        extraAct->trigger();
        QVERIFY(extraClicked);

        QCOMPARE(i18n::tr("测试文案"), QString::fromUtf8("测试文案"));
        QCOMPARE(i18n::normalizeLanguageCode(QString()), QStringLiteral("auto"));
        QCOMPARE(i18n::normalizeLanguageCode(QStringLiteral("en-US")), QStringLiteral("en_US"));
        QCOMPARE(i18n::normalizeLanguageCode(QStringLiteral("auto")), QStringLiteral("auto"));
        const QString autoEff = i18n::resolveEffectiveLanguage(QStringLiteral("auto"));
        QVERIFY(autoEff == QStringLiteral("zh_CN") || autoEff == QStringLiteral("en_US"));
        QCOMPARE(settingsstore::normalizeSessionFolderPath(QString::fromLatin1(i18n::kDefaultSessionFolderToken)), QString());
        QCOMPARE(settingsstore::normalizeSessionFolderPath(QStringLiteral("default")), QString());
        settingsstore::writeLanguage(QStringLiteral("zh_CN"));
        QCOMPARE(settingsstore::readLanguage(), QStringLiteral("zh_CN"));

        // Embedded compare_en_US.qm runtime loading & bilingual typography test
        {
            i18n::ensureResourcesInitialized();
            QTranslator enTr;
            QVERIFY2(enTr.load(QStringLiteral(":/i18n/compare_en_US.qm")),
                     "Embedded :/i18n/compare_en_US.qm must load cleanly");
            qApp->installTranslator(&enTr);
            i18n::setActiveLanguage(QStringLiteral("en_US"));
            auto restoreZh = qScopeGuard([&enTr]() {
                qApp->removeTranslator(&enTr);
                i18n::setActiveLanguage(QStringLiteral("zh_CN"));
                workflowux::configureApplicationFont(*qApp);
            });
            QVERIFY(i18n::isEnglish());
            workflowux::configureApplicationFont(*qApp);
            const QString enSettings = i18n::tr("设置");
            QVERIFY2(!enSettings.isEmpty() && enSettings != QStringLiteral("设置"),
                     qPrintable(QStringLiteral("Expected English translation for 设置, got: ") + enSettings));
        }
        QVERIFY(!i18n::isEnglish());
        QCOMPARE(qApp->property("bfcStyleSheetApplyCount").toInt(), countBefore + 1);
        apptheme::setMode(apptheme::Mode::Light);
        apptheme::applyThemeToApplication(*qApp, false);

        // Verify BFC_FORCE_THEME environment override takes precedence for harness/CLI captures
        const QByteArray prevForceTheme = qgetenv("BFC_FORCE_THEME");
        auto restoreForceTheme = qScopeGuard([&prevForceTheme]() {
            if (prevForceTheme.isEmpty()) {
                qunsetenv("BFC_FORCE_THEME");
            } else {
                qputenv("BFC_FORCE_THEME", prevForceTheme);
            }
        });
        qputenv("BFC_FORCE_THEME", "dark");
        QCOMPARE(apptheme::currentMode(), apptheme::Mode::Dark);
        qputenv("BFC_FORCE_THEME", "light");
        QCOMPARE(apptheme::currentMode(), apptheme::Mode::Light);
        qunsetenv("BFC_FORCE_THEME");
        QCOMPARE(apptheme::currentMode(), apptheme::Mode::Light);
    }

    void testV91Batch3AppleSurfaceAndDialogs()
    {
        for (const bool dark : {false, true}) {
            const QString qss = apptheme::buildStyleSheet(dark);
            QVERIFY(qss.contains(QStringLiteral("QTextEdit[frameShape=\"0\"]")));
            QVERIFY(qss.contains(QStringLiteral("QWidget QToolButton[autoRaise=\"true\"]")));
            QVERIFY(qss.contains(QStringLiteral("QToolBar QToolButton")));
            QVERIFY(qss.contains(QStringLiteral("QTreeView#helpNav::branch:selected:!active")));
            QVERIFY(qss.contains(QStringLiteral("QTreeView::branch:selected:!active")));
            QVERIFY(qss.contains(QStringLiteral("QListWidget#settingsNav::item:selected:!active")));
            QVERIFY(qss.contains(QStringLiteral("QLabel#paneInfoLabel { color:")));
            QVERIFY(qss.contains(QStringLiteral("border: 0; border-bottom: 1px solid")));
        }

        // QComboBox receives AppleComboItemDelegate via AppleProxyStyle::polish
        QComboBox cb;
        cb.addItems({QStringLiteral("A"), QStringLiteral("B")});
        cb.show();
        QCoreApplication::processEvents();
        QVERIFY(cb.view() && cb.view()->property("bfcAppleComboDelegate").toBool());

        // AppleColorDialog interactive RGB / Hex / Alpha sync & visual audit
        AppleColorDialog colorDlg(QColor(0x12, 0x34, 0x56, 0xCC), true);
        colorDlg.show();
        QCoreApplication::processEvents();
        QCOMPARE(colorDlg.selectedColor(), QColor(0x12, 0x34, 0x56, 0xCC));
        auto* hexEdit = colorDlg.findChild<QLineEdit*>(QStringLiteral("appleColorHexEdit"));
        auto* rSpin = colorDlg.findChild<QSpinBox*>(QStringLiteral("appleColorRSpin"));
        QVERIFY(hexEdit && rSpin);
        rSpin->setValue(0xFE);
        QCOMPARE(colorDlg.selectedColor().red(), 0xFE);
        hexEdit->setText(QStringLiteral("#80112233"));
        QMetaObject::invokeMethod(hexEdit, "editingFinished");
        QCOMPARE(colorDlg.selectedColor(), QColor(0x11, 0x22, 0x33, 0x80));
        QVERIFY(!colorDlg.grab().isNull());

        // QMessageBox Apple Alert badge + icon() & defaultButton preservation
        QMessageBox msg(QMessageBox::Warning, QStringLiteral("提醒"), QStringLiteral("确定继续执行操作？"));
        msg.setInformativeText(QStringLiteral("此操作可在日志中查看详情。"));
        msg.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
        msg.setDefaultButton(QMessageBox::Cancel);
        msg.show();
        QCoreApplication::processEvents();
        QCOMPARE(msg.icon(), QMessageBox::Warning);
        QVERIFY(!msg.iconPixmap().isNull());
        QCOMPARE(msg.standardButton(msg.defaultButton()), QMessageBox::Cancel);
        QVERIFY(msg.button(QMessageBox::Cancel)->property("primaryAction").toBool());

        // QInputDialog Apple sheet styling
        QInputDialog inDlg;
        inDlg.setWindowTitle(QStringLiteral("重命名"));
        inDlg.setLabelText(QStringLiteral("请输入新名称："));
        inDlg.show();
        QCoreApplication::processEvents();
        QVERIFY(inDlg.minimumWidth() >= 360);
        auto* box = inDlg.findChild<QDialogButtonBox*>();
        QVERIFY(box && box->button(QDialogButtonBox::Ok)->property("primaryAction").toBool());

        // Batch 4: Dark-mode diff palette & inline/selection overlay WCAG >= 4.5:1 contrast lock
        const apptheme::Tokens darkTk = apptheme::tokens(true);
        const QColor selBg = apptheme::blendOver(
            QColor(darkTk.accent.red(), darkTk.accent.green(), darkTk.accent.blue(), 87), darkTk.surface);
        const apptheme::DiffColorRole roles[] = {
            apptheme::DiffColorRole::Equal, apptheme::DiffColorRole::Different,
            apptheme::DiffColorRole::LeftOnly, apptheme::DiffColorRole::RightOnly,
            apptheme::DiffColorRole::Conflict, apptheme::DiffColorRole::MinorDiff,
            apptheme::DiffColorRole::Moved
        };
        for (const apptheme::DiffColorRole role : roles) {
            const QColor bg = apptheme::defaultDiffColor(role, true);
            QVERIFY2(contrastRatio(darkTk.textPrimary, bg) >= 4.5, "Dark diff fill contrast < 4.5:1");
            const QColor selOver = apptheme::blendOver(
                QColor(darkTk.accent.red(), darkTk.accent.green(), darkTk.accent.blue(), 87), bg);
            QVERIFY2(contrastRatio(darkTk.textPrimary, selOver) >= 4.5, "Dark diff + selection contrast < 4.5:1");
        }
        const QColor darkMinorInline = apptheme::blendOver(
            QColor(darkTk.accent.red(), darkTk.accent.green(), darkTk.accent.blue(), 40),
            apptheme::defaultDiffColor(apptheme::DiffColorRole::MinorDiff, true));
        const QColor darkDiffInline = apptheme::blendOver(
            QColor(darkTk.danger.red(), darkTk.danger.green(), darkTk.danger.blue(), 46),
            apptheme::defaultDiffColor(apptheme::DiffColorRole::Different, true));
        QVERIFY2(contrastRatio(darkTk.accentText, darkMinorInline) >= 4.5, "Dark minor inline text < 4.5:1");
        QVERIFY2(contrastRatio(darkTk.dangerText, darkDiffInline) >= 4.5, "Dark diff inline text < 4.5:1");
        QVERIFY2(contrastRatio(darkTk.textPrimary, selBg) >= 4.5, "Dark selection contrast < 4.5:1");
        // v9.1.0 Batch 6 regression: INACTIVE_SELECT_BG WCAG >= 4.5:1 in Light/Dark + #helpNav show-decoration-selected:0
        const QRegularExpression inactRe(QStringLiteral("QTreeView::item:selected:!active\\s*\\{\\s*background:\\s*(#[0-9A-Fa-f]{6})"));
        for (const bool isDk : {false, true}) {
            const QString qss = apptheme::buildStyleSheet(isDk);
            const auto m = inactRe.match(qss);
            QVERIFY2(m.hasMatch(), "QTreeView inactive selection rule missing");
            QVERIFY2(contrastRatio(apptheme::tokens(isDk).textPrimary, QColor(m.captured(1))) >= 4.5,
                     "INACTIVE_SELECT_BG contrast < 4.5:1");
            QVERIFY2(qss.contains(QStringLiteral("QTreeView#helpNav, QAbstractItemView#helpNav {"))
                         && qss.contains(QStringLiteral("show-decoration-selected: 0;")),
                     "#helpNav must suppress decoration-selected orphan pill");
        }
    }
};

int main(int argc, char** argv)
{
    bfctest::BfcUiTestApp uiApp(argc, argv);
    if (!uiApp.isValid()) {
        return 1;
    }
    AppThemeKitTest tc;
    return QTest::qExec(&tc, argc, argv);
}
#include "test_apptheme_kit.moc"
