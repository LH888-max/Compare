#include "imagecomparepage.h"
#include "imagesessionstate.h"
#include "bfc_ui_test_support.h"

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QEventLoop>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool isInside(const QWidget& container, const QWidget* child)
{
    if (!child || !child->isVisibleTo(&container)) {
        return false;
    }
    const QRect childRect(child->mapTo(&container, QPoint(0, 0)), child->size());
    return container.rect().contains(childRect);
}

} // namespace

int main(int argc, char* argv[])
{
    bfctest::BfcUiTestApp testApp(argc, argv);
    if (!require(testApp.isValid(), "UI test sandbox should initialize")) {
        return 1;
    }
    QApplication& app = testApp.app();
    {
        ImageComparePage contractPage{QString{}, QString{}};
        QString contractError;
        bfctest::PageContractOptions contractOptions;
        contractOptions.checkCtrlWheelZoom = false;
        contractOptions.expectZoomable = false;
        if (!require(bfctest::verifyWorkflowPageContract(&contractPage, &contractPage, &contractError, contractOptions),
                     contractError.toUtf8().constData())) {
            return 1;
        }
    }
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    const QString leftPath = directory.filePath(QStringLiteral("left.png"));
    const QString rightPath = directory.filePath(QStringLiteral("right.png"));
    QImage left(800, 600, QImage::Format_ARGB32);
    left.fill(qRgba(20, 30, 40, 255));
    QImage right = left;
    for (int y = 80; y < 120; ++y) {
        for (int x = 100; x < 140; ++x) {
            right.setPixel(x, y, qRgba(200, 30, 40, 255));
        }
    }
    for (int y = 430; y < 490; ++y) {
        for (int x = 650; x < 720; ++x) {
            right.setPixel(x, y, qRgba(200, 30, 40, 255));
        }
    }
    if (!require(left.save(leftPath, "PNG") && right.save(rightPath, "PNG"),
                 "image UI fixtures should be saved")) {
        return 1;
    }

    ImageComparePage dialog(leftPath, rightPath);
    dialog.resize(760, 520);
    dialog.show();
    app.processEvents();
    QLineEdit* leftEdit = dialog.findChild<QLineEdit*>(QStringLiteral("imageLeftPath"));
    QLineEdit* rightEdit = dialog.findChild<QLineEdit*>(QStringLiteral("imageRightPath"));
    QCheckBox* alpha = dialog.findChild<QCheckBox*>(QStringLiteral("imageCompareAlpha"));
    QPushButton* start = dialog.findChild<QPushButton*>(QStringLiteral("imageStartButton"));
    QPushButton* cancel = dialog.findChild<QPushButton*>(QStringLiteral("imageCancelButton"));
    QLabel* status = dialog.findChild<QLabel*>(QStringLiteral("imageStatus"));
    QLabel* leftMetadata = dialog.findChild<QLabel*>(QStringLiteral("imageLeftMetadata"));
    QLabel* rightMetadata = dialog.findChild<QLabel*>(QStringLiteral("imageRightMetadata"));
    QLabel* leftPreview = dialog.findChild<QLabel*>(QStringLiteral("imageLeftPreview"));
    QLabel* rightPreview = dialog.findChild<QLabel*>(QStringLiteral("imageRightPreview"));
    QLabel* differencePreview = dialog.findChild<QLabel*>(
        QStringLiteral("imageDifferencePreview"));
    QPushButton* zoomIn = dialog.findChild<QPushButton*>(QStringLiteral("imageZoomIn"));
    QPushButton* fit = dialog.findChild<QPushButton*>(QStringLiteral("imageFit"));
    QPushButton* rotateRight = dialog.findChild<QPushButton*>(
        QStringLiteral("imageRotateRight"));
    QPushButton* flipHorizontal = dialog.findChild<QPushButton*>(
        QStringLiteral("imageFlipHorizontal"));
    QPushButton* flipVertical = dialog.findChild<QPushButton*>(
        QStringLiteral("imageFlipVertical"));
    QPushButton* previousRegion = dialog.findChild<QPushButton*>(
        QStringLiteral("imagePreviousRegion"));
    QPushButton* nextRegion = dialog.findChild<QPushButton*>(
        QStringLiteral("imageNextRegion"));
    QPushButton* saveDifference = dialog.findChild<QPushButton*>(
        QStringLiteral("imageSaveDifference"));
    QPushButton* differenceMode = dialog.findChild<QPushButton*>(
        QStringLiteral("imageDifferenceMode"));
    QPushButton* swap = dialog.findChild<QPushButton*>(QStringLiteral("imageSwap"));
    QLabel* regionState = dialog.findChild<QLabel*>(QStringLiteral("imageRegionState"));
    QToolButton* overflow = dialog.findChild<QToolButton*>(
        QStringLiteral("imagePreviewCommandBarOverflow"));
    QLabel* previewState = dialog.findChild<QLabel*>(QStringLiteral("imagePreviewState"));
    QScrollArea* leftScroll = dialog.findChild<QScrollArea*>(QStringLiteral("imageLeftScroll"));
    QScrollArea* rightScroll = dialog.findChild<QScrollArea*>(QStringLiteral("imageRightScroll"));
    QScrollArea* differenceScroll = dialog.findChild<QScrollArea*>(
        QStringLiteral("imageDifferenceScroll"));
    if (!require(leftEdit && rightEdit && alpha && start && cancel && status
                 && leftMetadata && rightMetadata
                 && leftPreview && rightPreview && differencePreview
                 && zoomIn && fit && rotateRight && flipHorizontal && flipVertical && previewState
                 && previousRegion && nextRegion && saveDifference && regionState
                 && differenceMode && swap && overflow
                 && leftScroll && rightScroll && differenceScroll,
                 "image dialog controls should be discoverable")) {
        return 1;
    }
    if (!require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                 "image comparison should start through the dialog")) {
        return 1;
    }
    int failures = 0;
    failures += !require(dialog.width() == 760 && dialog.height() == 520,
                         "image dialog should keep the requested compact size");
    failures += !require(differenceMode->isChecked() && differenceMode->isEnabled(),
                         "picture task modes should expose honest enabled boundaries");
    QMetaObject::invokeMethod(overflow->parent(), "syncOverflowActions", Qt::DirectConnection);
    bool hasHorizontalFlip = false;
    bool hasVerticalFlip = false;
    for (QAction* action : overflow->menu()->actions()) {
        hasHorizontalFlip = hasHorizontalFlip
            || (action->isVisible() && action->text().contains(QString::fromUtf8("水平翻转")));
        hasVerticalFlip = hasVerticalFlip
            || (action->isVisible() && action->text().contains(QString::fromUtf8("垂直翻转")));
    }
    failures += !require(isInside(dialog, start) && isInside(dialog, zoomIn)
                         && isInside(dialog, overflow)
                         && !flipHorizontal->isVisible() && !flipVertical->isVisible()
                         && hasHorizontalFlip && hasVerticalFlip,
                         "image actions should remain visible or keyboard-accessible in overflow");
    failures += !require(previewState->width() >= previewState->sizeHint().width(),
                         "image preview state should remain fully readable");
    failures += !require(!leftEdit->isEnabled() && !rightEdit->isEnabled()
                         && !start->isEnabled() && cancel->isEnabled(),
                         "image controls should lock while comparison is running");

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(5000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    poll.setInterval(20);
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        if (start->isEnabled()
            && status->text().contains(QString::fromUtf8("图像比较完成"))) {
            loop.quit();
        }
    });
    timeout.start();
    poll.start();
    loop.exec();
    timeout.stop();
    poll.stop();

    failures += !require(start->isEnabled()
                         && status->text().contains(QString::fromUtf8("差异像素 5800 / 480000")),
                         "background image metrics should reach the dialog");
    const auto hasSizeUnit = [](const QString& text) {
        return text.contains(QStringLiteral("B")) || text.contains(QString::fromUtf8("字节"));
    };
    failures += !require(leftMetadata->text().contains(QStringLiteral("800 × 600"))
                         && hasSizeUnit(leftMetadata->text())
                         && rightMetadata->text().contains(QStringLiteral("800 × 600"))
                         && hasSizeUnit(rightMetadata->text()),
                         "picture paths should expose real dimensions and file sizes");
    failures += !require(previousRegion->isEnabled() && nextRegion->isEnabled()
                         && saveDifference->isEnabled()
                         && dialog.property("imageDifferenceRegionCount").toInt() == 2
                         && dialog.property("imageCurrentDifferenceRegion").toInt() == 1
                         && regionState->text().contains(QString::fromUtf8("区域 1 / 2"))
                         && regionState->text().contains(QString::fromUtf8("块 4×3")),
                         "image differences should expose a bounded region overview at the first region");
    failures += !require(!leftPreview->pixmap().isNull()
                         && !rightPreview->pixmap().isNull()
                         && !differencePreview->pixmap().isNull(),
                         "left, right and difference previews should render");
    failures += !require(zoomIn->isEnabled() && fit->isEnabled()
                         && rotateRight->isEnabled() && flipHorizontal->isEnabled(),
                         "preview transform controls should enable after comparison");
    rotateRight->click();
    flipHorizontal->click();
    zoomIn->click();
    failures += !require(dialog.property("imageRotationDegrees").toInt() == 90
                         && dialog.property("imageFlipHorizontal").toBool()
                         && !dialog.property("imageFitToWindow").toBool()
                         && dialog.property("imageZoomPercent").toInt() == 125,
                         "preview transformations should update one shared state");
    failures += !require(
        dialog.property("imageCurrentTransformedDifferenceRegion").toRect()
            == QRect(480, 660, 42, 40),
        "90 degree rotation and horizontal flip should map the current region exactly");
    failures += !require(previewState->text().contains(QString::fromUtf8("90°"))
                         && previewState->text().contains(QString::fromUtf8("横翻"))
                         && !leftPreview->pixmap().isNull()
                         && !rightPreview->pixmap().isNull()
                         && !differencePreview->pixmap().isNull(),
                         "all three previews should rerender with the shared transform");
    app.processEvents();
    failures += !require(differenceScroll->horizontalScrollBar()->value() > 0
                         && differenceScroll->verticalScrollBar()->value() > 0,
                         "the first region should remain centered after rotation, flipping and zooming");
    nextRegion->click();
    app.processEvents();
    failures += !require(dialog.property("imageCurrentDifferenceRegion").toInt() == 2
                         && regionState->text().contains(QString::fromUtf8("区域 2 / 2")),
                         "next region should cycle in deterministic scan order after transformations");
    previousRegion->click();
    app.processEvents();
    failures += !require(dialog.property("imageCurrentDifferenceRegion").toInt() == 1
                         && regionState->text().contains(QString::fromUtf8("区域 1 / 2"))
                         && differenceScroll->horizontalScrollBar()->value() > 0
                         && differenceScroll->verticalScrollBar()->value() > 0,
                         "previous region should return to and center the first transformed region");
    rotateRight->click();
    failures += !require(
        dialog.property("imageCurrentTransformedDifferenceRegion").toRect()
            == QRect(100, 480, 40, 42),
        "180 degree rotation should map the horizontally flipped region exactly");
    rotateRight->click();
    failures += !require(
        dialog.property("imageCurrentTransformedDifferenceRegion").toRect()
            == QRect(78, 100, 42, 40),
        "270 degree rotation should map the horizontally flipped region exactly");
    rotateRight->click();
    flipVertical->click();
    failures += !require(
        dialog.property("imageCurrentTransformedDifferenceRegion").toRect()
            == QRect(660, 480, 40, 42),
        "combined horizontal and vertical flips should map the current region exactly");
    flipVertical->click();
    rotateRight->click();
    failures += !require(leftScroll->horizontalScrollBar()->maximum() > 0
                         && leftScroll->verticalScrollBar()->maximum() > 0,
                         "zoomed previews should expose both scroll axes");
    leftScroll->horizontalScrollBar()->setValue(
        leftScroll->horizontalScrollBar()->maximum() / 2);
    leftScroll->verticalScrollBar()->setValue(
        leftScroll->verticalScrollBar()->maximum() / 2);
    failures += !require(rightScroll->horizontalScrollBar()->value()
                             == leftScroll->horizontalScrollBar()->value()
                         && differenceScroll->horizontalScrollBar()->value()
                             == qMin(leftScroll->horizontalScrollBar()->value(),
                                     differenceScroll->horizontalScrollBar()->maximum())
                         && rightScroll->verticalScrollBar()->value()
                             == leftScroll->verticalScrollBar()->value()
                         && differenceScroll->verticalScrollBar()->value()
                             == qMin(leftScroll->verticalScrollBar()->value(),
                                     differenceScroll->verticalScrollBar()->maximum()),
                         "scrolling the left preview should align the other previews");
    differenceScroll->horizontalScrollBar()->setValue(0);
    differenceScroll->verticalScrollBar()->setValue(0);
    differenceScroll->horizontalScrollBar()->setValue(
        differenceScroll->horizontalScrollBar()->maximum());
    differenceScroll->verticalScrollBar()->setValue(
        differenceScroll->verticalScrollBar()->maximum());
    failures += !require(leftScroll->horizontalScrollBar()->value()
                             == qMin(differenceScroll->horizontalScrollBar()->value(),
                                     leftScroll->horizontalScrollBar()->maximum())
                         && rightScroll->horizontalScrollBar()->value()
                             == qMin(differenceScroll->horizontalScrollBar()->value(),
                                     rightScroll->horizontalScrollBar()->maximum())
                         && leftScroll->verticalScrollBar()->value()
                             == qMin(differenceScroll->verticalScrollBar()->value(),
                                     leftScroll->verticalScrollBar()->maximum())
                         && rightScroll->verticalScrollBar()->value()
                             == qMin(differenceScroll->verticalScrollBar()->value(),
                                     rightScroll->verticalScrollBar()->maximum()),
                         "scrolling the difference preview should align both source previews");
    fit->click();
    failures += !require(dialog.property("imageFitToWindow").toBool()
                         && dialog.property("imageZoomPercent").toInt() == 100,
                         "fit should restore synchronized fit-to-window mode");
    const QString originalLeftPath = leftEdit->text();
    const QString originalRightPath = rightEdit->text();
    swap->click();
    failures += !require(QTest::qWaitFor([&]() { return !dialog.busy(); }, 5000),
                         "image compare should settle after swapping sides");
    failures += !require(leftEdit->text() == originalRightPath
                         && rightEdit->text() == originalLeftPath
                         && leftMetadata->text().contains(QStringLiteral("800 × 600"))
                         && rightMetadata->text().contains(QStringLiteral("800 × 600")),
                         "swap should exchange the real input paths with their metadata");
    swap->click();
    failures += !require(QTest::qWaitFor([&]() { return !dialog.busy(); }, 5000),
                         "image compare should settle after swapping sides back");
    // v6.6.0-3 + v9.4.0: verify 2-top-1-bottom default layout, layout toggle, and removed duplicate metadata row
    auto* diffSplitter = dialog.findChild<QSplitter*>(QStringLiteral("imageDifferenceSplitter"));
    auto* layoutToggle = dialog.findChild<QPushButton*>(QStringLiteral("imageLayoutToggle"));
    auto* metaRow = dialog.findChild<QWidget*>(QStringLiteral("imageMetadataRow"));
    failures += !require(diffSplitter && diffSplitter->orientation() == Qt::Vertical
                         && layoutToggle && !layoutToggle->isChecked()
                         && metaRow == nullptr,
                         "image compare should default to 2-top-1-bottom layout without duplicate metadata row");
    if (layoutToggle && diffSplitter) {
        layoutToggle->click();
        app.processEvents();
        failures += !require(diffSplitter->orientation() == Qt::Horizontal && diffSplitter->count() == 3,
                             "toggling image layout should switch to 3-column horizontal mode");
        layoutToggle->click();
        app.processEvents();
        failures += !require(diffSplitter->orientation() == Qt::Vertical && diffSplitter->count() == 2,
                             "toggling image layout again should restore 2-top-1-bottom mode");
    }
    const QSize compactLeftFitSize = leftPreview->pixmap().size();
    const QSize compactRightFitSize = rightPreview->pixmap().size();
    const QSize compactDifferenceFitSize = differencePreview->pixmap().size();
    dialog.resize(1100, 700);
    failures += !require(
        QTest::qWaitFor([&]() {
            return leftPreview->pixmap().width() > compactLeftFitSize.width()
                && leftPreview->pixmap().height() > compactLeftFitSize.height()
                && rightPreview->pixmap().width() > compactRightFitSize.width()
                && rightPreview->pixmap().height() > compactRightFitSize.height()
                && differencePreview->pixmap().width() > compactDifferenceFitSize.width()
                && differencePreview->pixmap().height() > compactDifferenceFitSize.height();
        }, 2000),
        "fit mode should rerender all previews for the resized window");
    dialog.resize(760, 520);
    fit->click();
    app.processEvents();
    const QString captureDir = qEnvironmentVariable("IMAGE_REGION_CAPTURE_DIR");
    if (!captureDir.isEmpty()) {
        failures += !require(dialog.grab().save(
                                 captureDir
                                     + QStringLiteral("/V3.32_IMAGE_REGIONS_150.png")),
                             "image region navigation screenshot should be saved");
    }
    const QString savedDifferencePath = directory.filePath(
        QStringLiteral("saved-difference.png"));
    failures += !require(QMetaObject::invokeMethod(
                             &dialog,
                             "saveDiffImage",
                             Qt::DirectConnection,
                             Q_ARG(QString, savedDifferencePath))
                         && dialog.property("imageLastDifferenceSavePath").toString()
                                == savedDifferencePath
                         && QImage(savedDifferencePath).size() == QSize(800, 600)
                         && QImage(savedDifferencePath).pixel(100, 80)
                                == qRgba(255, 45, 45, 255)
                         && QImage(savedDifferencePath).pixel(650, 430)
                                == qRgba(255, 45, 45, 255),
                         "GUI export should atomically save the raw PNG difference image");

    rightEdit->setText(leftPath);
    failures += !require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                         "equal-image comparison should restart through the dialog");
    timeout.start();
    poll.start();
    loop.exec();
    timeout.stop();
    poll.stop();
    const QString equalDifferencePath = directory.filePath(
        QStringLiteral("equal-difference.png"));
    failures += !require(dialog.property("imageDifferenceRegionCount").toInt() == 0
                         && dialog.property("imageCurrentDifferenceRegion").toInt() == 0
                         && regionState->text().contains(QString::fromUtf8("0 / 0"))
                         && !previousRegion->isEnabled() && !nextRegion->isEnabled()
                         && saveDifference->isEnabled()
                         && QMetaObject::invokeMethod(
                             &dialog,
                             "saveDiffImage",
                             Qt::DirectConnection,
                             Q_ARG(QString, equalDifferencePath))
                         && QImage(equalDifferencePath).size() == QSize(800, 600),
                         "equal images should show zero regions, disable navigation and still save PNG");
    QPushButton* splitMode = dialog.findChild<QPushButton*>(QStringLiteral("imageSplitMode"));
    QPushButton* onionMode = dialog.findChild<QPushButton*>(QStringLiteral("imageOnionMode"));
    QWidget* blendCanvas = dialog.findChild<QWidget*>(QStringLiteral("imageInteractiveCanvas"));
    QLabel* pixelInfo = dialog.findChild<QLabel*>(QStringLiteral("imagePixelInfo"));
    QCheckBox* ignoreColorCheck = dialog.findChild<QCheckBox*>(QStringLiteral("imageIgnoreColorCheck"));
    QPushButton* ignoreColorBtn = dialog.findChild<QPushButton*>(QStringLiteral("imageIgnoreColorButton"));
    failures += !require(splitMode && onionMode && blendCanvas && pixelInfo && ignoreColorCheck && ignoreColorBtn,
                         "V5.5/F3a-1 image compare should expose blend modes, pixel inspector, and ignore color controls");
    if (splitMode && onionMode && blendCanvas) {
        splitMode->click();
        app.processEvents();
        failures += !require(dialog.property("imageViewMode").toInt() == 1
                             && blendCanvas->isVisible(),
                             "clicking Split mode should activate the interactive split slider canvas");
        onionMode->click();
        app.processEvents();
        failures += !require(dialog.property("imageViewMode").toInt() == 2
                             && blendCanvas->isVisible(),
                             "clicking Onion Skin mode should activate the translucent overlay canvas");
        differenceMode->click();
        app.processEvents();
        failures += !require(dialog.property("imageViewMode").toInt() == 0
                             && !blendCanvas->isVisible(),
                             "clicking Difference mode should return to side-by-side heat map view");
    }

    // F3a-1: Pixel inspector + ignore color mask + session persistence
    rightEdit->setText(rightPath);
    failures += !require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                         "image comparison with diff should restart for F3a-1 checks");
    timeout.start();
    poll.start();
    loop.exec();
    timeout.stop();
    poll.stop();
    dialog.inspectPixel(100, 80);
    failures += !require(pixelInfo && pixelInfo->text().contains(QStringLiteral("(100, 80)"))
                             && pixelInfo->text().contains(QStringLiteral("180"))
                             && pixelInfo->text().contains(QString::fromUtf8("差异")),
                         "pixel inspector should show exact coordinates, delta, and diff state");
    dialog.setIgnoreColor(QColor(200, 30, 40, 255), true);
    const QJsonObject savedState = dialog.sessionState();
    failures += !require(savedState.value(QStringLiteral("imageIgnoreColorEnabled")).toBool()
                             && savedState.value(QStringLiteral("imageIgnoreColor")).toString().toLower() == QStringLiteral("#ffc81e28"),
                         "sessionState should persist ignore color settings");
    failures += !require(QMetaObject::invokeMethod(&dialog, "startCompare", Qt::DirectConnection),
                         "ignore color comparison should run through the dialog");
    timeout.start();
    poll.start();
    loop.exec();
    timeout.stop();
    poll.stop();
    dialog.inspectPixel(100, 80);
    failures += !require(dialog.property("imageDifferenceRegionCount").toInt() == 0
                             && dialog.property("imageIgnoredPixels").toULongLong() == 5800
                             && status->text().contains(QString::fromUtf8("已忽略像素 5800"))
                             && pixelInfo && pixelInfo->text().contains(QString::fromUtf8("已忽略")),
                         "ignore color mask should exclude matching changed pixels and report ignored count");
    QString restoreErr;
    dialog.setIgnoreColor(QColor(0, 0, 0, 255), false);
    failures += !require(dialog.restoreState(savedState, &restoreErr)
                             && ignoreColorCheck && ignoreColorCheck->isChecked()
                             && ignoreColorBtn && ignoreColorBtn->text() == QStringLiteral("#C81E28"),
                         "restoreState should round-trip ignore color settings");

    // v6.2.0-3: Auto-Align, single-side independent rotation in real diff, Flicker mode, and Metadata panel
    {
        const auto waitIdle = [&](ImageComparePage& dlg, int timeoutMs = 5000) {
            QEventLoop wLoop;
            QTimer wLimit;
            wLimit.setSingleShot(true);
            wLimit.setInterval(timeoutMs);
            QObject::connect(&wLimit, &QTimer::timeout, &wLoop, &QEventLoop::quit);
            QTimer wPoll;
            wPoll.setInterval(20);
            QObject::connect(&wPoll, &QTimer::timeout, [&]() {
                if (!dlg.busy()) wLoop.quit();
            });
            wLimit.start();
            wPoll.start();
            wLoop.exec();
        };

        // 1. Auto-align shifted textured pair
        QImage alignA(140, 100, QImage::Format_ARGB32);
        alignA.fill(qRgba(25, 30, 42, 255));
        for (int y = 20; y < 80; ++y) {
            for (int x = 25; x < 115; ++x) {
                alignA.setPixel(x, y, qRgba(30 + (x * 4) % 190, 40 + (y * 6) % 170, ((x + y) * 5) % 255, 255));
            }
        }
        QImage alignB(140, 100, QImage::Format_ARGB32);
        alignB.fill(qRgba(25, 30, 42, 255));
        for (int y = 0; y < 100; ++y) {
            for (int x = 0; x < 140; ++x) {
                const int sx = x + 12;
                const int sy = y - 8;
                if (sx >= 0 && sx < 140 && sy >= 0 && sy < 100) {
                    alignB.setPixel(x, y, alignA.pixel(sx, sy));
                }
            }
        }
        alignA.setDotsPerMeterX(2835);  // ~72 DPI
        alignA.setDotsPerMeterY(2835);
        alignB.setDotsPerMeterX(11811); // ~300 DPI
        alignB.setDotsPerMeterY(11811);
        const QString alignPathA = directory.filePath(QStringLiteral("align_a.png"));
        const QString alignPathB = directory.filePath(QStringLiteral("align_b.png"));
        failures += !require(alignA.save(alignPathA, "PNG") && alignB.save(alignPathB, "PNG"),
                             "auto-align UI fixtures should be saved");

        ImageComparePage proDlg(alignPathA, alignPathB);
        proDlg.resize(1100, 680);
        proDlg.show();
        app.processEvents();
        auto* offX = proDlg.findChild<QSpinBox*>(QStringLiteral("imageOffsetX"));
        auto* offY = proDlg.findChild<QSpinBox*>(QStringLiteral("imageOffsetY"));
        auto* autoAlignBtn = proDlg.findChild<QPushButton*>(QStringLiteral("imageAutoAlignButton"));
        auto* flickerBtn = proDlg.findChild<QPushButton*>(QStringLiteral("imageFlickerMode"));
        auto* flickerBar = proDlg.findChild<QWidget*>(QStringLiteral("imageFlickerBar"));
        auto* flickerPlayPause = proDlg.findChild<QPushButton*>(QStringLiteral("imageFlickerPlayPause"));
        auto* flickerStep = proDlg.findChild<QPushButton*>(QStringLiteral("imageFlickerStep"));
        auto* metaToggle = proDlg.findChild<QPushButton*>(QStringLiteral("imageMetadataToggle"));
        auto* metaPanel = proDlg.findChild<QWidget*>(QStringLiteral("imageMetadataPanel"));
        auto* metaTree = proDlg.findChild<QTreeWidget*>(QStringLiteral("imageMetadataTable"));
        auto* metaSummary = proDlg.findChild<QLabel*>(QStringLiteral("imageMetadataDiffSummary"));
        auto* proStatus = proDlg.findChild<QLabel*>(QStringLiteral("imageStatus"));
        failures += !require(offX && offY && autoAlignBtn && flickerBtn && flickerBar
                                 && flickerPlayPause && flickerStep && metaToggle
                                 && metaPanel && metaTree && metaSummary && proStatus,
                             "v6.2.0-3 pro visual controls should be discoverable");

        autoAlignBtn->click();
        waitIdle(proDlg);
        // runAutoAlign chains into startCompare(); wait until compare completes too
        waitIdle(proDlg);
        failures += !require(offX->value() == 12 && offY->value() == -8
                                 && proDlg.property("imageLastAutoAlignOffset").toPoint() == QPoint(12, -8)
                                 && proStatus->text().contains(QString::fromUtf8("图像比较完成")),
                             "one-click Auto-Align should compute exact (12, -8) offset and recompare");

        // 2. Metadata panel shows DPI difference between 72 DPI and 300 DPI fixtures
        metaToggle->click();
        app.processEvents();
        failures += !require(metaPanel->isVisible() && metaTree->topLevelItemCount() >= 8
                                 && metaSummary->text().contains(QString::fromUtf8("元数据差异")),
                             "metadata panel should open and highlight DPI/size differences");

        // 3. Flicker mode interval toggle + manual single-step pause
        flickerBtn->click();
        app.processEvents();
        proDlg.setFlickerIntervalMs(150);
        failures += !require(proDlg.property("imageViewMode").toInt() == 3
                                 && flickerBar->isVisible(),
                             "Flicker mode should activate flicker bar on interactive canvas");
        const bool initialSide = proDlg.property("imageFlickerShowingRight").toBool();
        QEventLoop flickWait;
        QTimer flickCap;
        flickCap.setSingleShot(true);
        flickCap.setInterval(800);
        QObject::connect(&flickCap, &QTimer::timeout, &flickWait, &QEventLoop::quit);
        QTimer flickPoll;
        flickPoll.setInterval(25);
        QObject::connect(&flickPoll, &QTimer::timeout, [&]() {
            if (proDlg.property("imageFlickerShowingRight").toBool() != initialSide) flickWait.quit();
        });
        flickCap.start();
        flickPoll.start();
        flickWait.exec();
        const bool afterTickSide = proDlg.property("imageFlickerShowingRight").toBool();
        failures += !require(afterTickSide != initialSide,
                             "Flicker timer should alternate between A and B automatically");
        flickerStep->click();
        app.processEvents();
        failures += !require(proDlg.property("imageFlickerShowingRight").toBool() != afterTickSide
                                 && flickerPlayPause->text() == QString::fromUtf8("继续"),
                             "single-step flicker should toggle side and pause automatic timer");

        // 4. Single-side rotation participating in real pixel diff (zeroing 90-deg rotated image diff)
        QImage asymA(80, 50, QImage::Format_ARGB32);
        asymA.fill(qRgba(20, 28, 40, 255));
        for (int y = 5; y < 22; ++y) {
            for (int x = 8; x < 34; ++x) {
                asymA.setPixel(x, y, qRgba(210, 60 + y * 5, 40 + x * 4, 255));
            }
        }
        const QImage asymRot90 = imagecompare::applySideTransform(asymA, 90, false, false);
        const QString rLeft = directory.filePath(QStringLiteral("ui_rot_a.png"));
        const QString rRight = directory.filePath(QStringLiteral("ui_rot_b.png"));
        failures += !require(asymA.save(rLeft, "PNG") && asymRot90.save(rRight, "PNG"),
                             "rotated UI fixtures should be saved");
        proDlg.setInputPath(false, rLeft);
        proDlg.setInputPath(true, rRight);
        offX->setValue(0);
        offY->setValue(0);
        proDlg.runCompare();
        waitIdle(proDlg);
        failures += !require(proDlg.property("imageDifferingPixels").toULongLong() > 0,
                             "unrotated 90-deg fixture should show differing pixels");
        proDlg.setSideTransform(true, 270, false, false, true);
        waitIdle(proDlg);
        failures += !require(proDlg.property("imageDifferingPixels").toULongLong() == 0
                                 && proStatus->text().contains(QString::fromUtf8("差异像素 0")),
                             "single-side 270-deg rotation should participate in real diff and yield 0 differing pixels");

        // Verify sessionState/restoreState round-trip for new fields + zoom/fit fix
        const QJsonObject proState = proDlg.sessionState();
        failures += !require(proState.value(QStringLiteral("imageRightRotation")).toInt() == 270
                                 && proState.value(QStringLiteral("imageFlickerIntervalMs")).toInt() == 150,
                             "sessionState should include per-side rotation and flicker interval");
        QJsonObject zoomState = proState;
        zoomState.insert(QStringLiteral("imageFitToWindow"), false);
        zoomState.insert(QStringLiteral("imageZoomPercent"), 200);
        QString proRestoreErr;
        failures += !require(proDlg.restoreState(zoomState, &proRestoreErr)
                                 && !proDlg.property("imageFitToWindow").toBool()
                                 && proDlg.property("imageZoomPercent").toInt() == 200,
                             "restoreState should restore zoomPercent and fitToWindow accurately");

        // v6.6.0-2: different-height images must share fit scale and top-align
        QImage tallImg(400, 300, QImage::Format_ARGB32);
        QImage shortImg(400, 240, QImage::Format_ARGB32);
        tallImg.fill(qRgba(60, 80, 100, 255));
        shortImg.fill(qRgba(60, 80, 100, 255));
        const QString tallPath = directory.filePath(QStringLiteral("tall_400x300.png"));
        const QString shortPath = directory.filePath(QStringLiteral("short_400x240.png"));
        failures += !require(tallImg.save(tallPath, "PNG") && shortImg.save(shortPath, "PNG"),
                             "different-height fixtures should be saved");
        proDlg.setSideTransform(true, 0, false, false, false);
        proDlg.setInputPath(false, tallPath);
        proDlg.setInputPath(true, shortPath);
        if (auto* diffModeBtn = proDlg.findChild<QPushButton*>(QStringLiteral("imageDifferenceMode"))) {
            diffModeBtn->click();
        }
        if (auto* fitBtn = proDlg.findChild<QPushButton*>(QStringLiteral("imageFit"))) {
            fitBtn->click();
        }
        proDlg.runCompare();
        waitIdle(proDlg);
        auto* pLeftLbl = proDlg.findChild<QLabel*>(QStringLiteral("imageLeftPreview"));
        auto* pRightLbl = proDlg.findChild<QLabel*>(QStringLiteral("imageRightPreview"));
        failures += !require(pLeftLbl && pRightLbl
                             && (pLeftLbl->alignment() & Qt::AlignTop) != 0
                             && (pRightLbl->alignment() & Qt::AlignTop) != 0
                             && !pLeftLbl->pixmap().isNull() && !pRightLbl->pixmap().isNull()
                             && qAbs(pLeftLbl->pixmap().width() - pRightLbl->pixmap().width()) <= 1
                             && pRightLbl->pixmap().height() < pLeftLbl->pixmap().height(),
                             "different-height images must top-align and use unified fit scale");
        auto* mismatchBanner = proDlg.findChild<QLabel*>(QStringLiteral("imageSizeMismatchBanner"));
        auto* tolSlider = proDlg.findChild<QSlider*>(QStringLiteral("imageQuickToleranceSlider"));
        auto* tolSpin = proDlg.findChild<QSpinBox*>(QStringLiteral("imageTolerance"));
        auto* regionList = proDlg.findChild<QListWidget*>(QStringLiteral("imageRegionList"));
        failures += !require(mismatchBanner && !mismatchBanner->isHidden()
                             && mismatchBanner->text().contains(QString::fromUtf8("400×300"))
                             && mismatchBanner->text().contains(QString::fromUtf8("400×240")),
                             "size mismatch banner must appear when image dimensions differ");
        failures += !require(tolSlider && tolSpin && regionList && regionList->count() > 0,
                             "image diff workbench quick tolerance slider and region list must exist and populate");
        if (tolSlider && tolSpin) {
            tolSlider->setValue(18);
            failures += !require(tolSpin->value() == 18, "quick tolerance slider must sync to tolerance spinbox");
            tolSpin->setValue(0);
            failures += !require(tolSlider->value() == 0, "tolerance spinbox must sync back to quick tolerance slider");
        }
        // v7.8.0 Track D: Bidirectional channelCombo_ kernel recompare + perceptual ToggleSwitch + session persistence
        {
            QImage chUiA(64, 64, QImage::Format_ARGB32);
            chUiA.fill(qRgba(20, 30, 40, 255));
            QImage chUiB = chUiA;
            for (int y = 10; y < 20; ++y) {
                for (int x = 10; x < 20; ++x) {
                    chUiB.setPixel(x, y, qRgba(220, 30, 40, 255)); // 100 pixels changed ONLY in Red
                }
            }
            const QString chUiPathA = directory.filePath(QStringLiteral("ui_ch_a.png"));
            const QString chUiPathB = directory.filePath(QStringLiteral("ui_ch_b.png"));
            failures += !require(chUiA.save(chUiPathA, "PNG") && chUiB.save(chUiPathB, "PNG"),
                                 "channel UI fixtures should be saved");

            auto* chCombo = proDlg.findChild<QComboBox*>(QStringLiteral("imageChannelCombo"));
            auto* percToggle = proDlg.findChild<QCheckBox*>(QStringLiteral("imagePerceptualTolerance"));
            auto* percQuick = proDlg.findChild<QCheckBox*>(QStringLiteral("imageQuickPerceptualToggle"));
            failures += !require(chCombo && percToggle && percQuick,
                                 "channel combo and perceptual tolerance Apple ToggleSwitch controls should be discoverable");

            proDlg.setInputPath(false, chUiPathA);
            proDlg.setInputPath(true, chUiPathB);
            proDlg.runCompare();
            waitIdle(proDlg);
            failures += !require(proDlg.property("imageDifferingPixels").toULongLong() == 100,
                                 "RGBA channel compare should detect all 100 Red-changed pixels");

            if (chCombo) {
                chCombo->setCurrentIndex(2); // Green channel -> must trigger real kernel recompare and report 0 diffs!
                waitIdle(proDlg);
                failures += !require(proDlg.property("imageDifferingPixels").toULongLong() == 0
                                         && proDlg.property("imageDifferenceRegionCount").toInt() == 0
                                         && proStatus->text().contains(QString::fromUtf8("差异像素 0")),
                                     "switching imageChannelCombo to Green must re-run core diff and report 0 differing pixels");

                chCombo->setCurrentIndex(1); // Red channel -> must restore 100 differing pixels!
                waitIdle(proDlg);
                failures += !require(proDlg.property("imageDifferingPixels").toULongLong() == 100
                                         && proDlg.property("imageDifferenceRegionCount").toInt() == 1
                                         && proStatus->text().contains(QString::fromUtf8("仅 R 通道")),
                                     "switching imageChannelCombo to Red must re-run core diff and detect 100 differing pixels");
                chCombo->setCurrentIndex(0);
                waitIdle(proDlg);
            }

            // Perceptual ToggleSwitch: syncs quick toggle <-> rule toggle, suppresses ΔE < 2.3 jitter, persists in sessionState
            QImage uiJitA(32, 32, QImage::Format_ARGB32);
            uiJitA.fill(qRgba(12, 12, 18, 255));
            QImage uiJitB(32, 32, QImage::Format_ARGB32);
            uiJitB.fill(qRgba(12, 12, 21, 255)); // ΔB = 3, ΔE < 2.3
            const QString uiJitPathA = directory.filePath(QStringLiteral("ui_jit_a.png"));
            const QString uiJitPathB = directory.filePath(QStringLiteral("ui_jit_b.png"));
            failures += !require(uiJitA.save(uiJitPathA, "PNG") && uiJitB.save(uiJitPathB, "PNG"),
                                 "UI perceptual jitter fixtures should be saved");
            proDlg.setInputPath(false, uiJitPathA);
            proDlg.setInputPath(true, uiJitPathB);
            proDlg.runCompare();
            waitIdle(proDlg);
            failures += !require(proDlg.property("imageDifferingPixels").toULongLong() == 1024,
                                 "strict mode should count all 1024 jittered pixels before enabling perceptual toggle");
            if (percQuick && percToggle) {
                percQuick->setChecked(true);
                failures += !require(percToggle->isChecked(),
                                     "quick perceptual ToggleSwitch must sync to advanced perceptual ToggleSwitch");
                failures += !require(QTest::qWaitFor([&]() {
                    return !proDlg.busy() && proDlg.property("imageDifferingPixels").toULongLong() == 0;
                }, 5000),
                                     "enabling perceptual ToggleSwitch must re-run kernel diff and suppress ΔE < 2.3 jitter");
                const QJsonObject percState = proDlg.sessionState();
                failures += !require(percState.value(QStringLiteral("imagePerceptualTolerance")).toBool(false),
                                     "sessionState must persist imagePerceptualTolerance");
                percToggle->setChecked(false);
                failures += !require(!percQuick->isChecked(),
                                     "advanced perceptual ToggleSwitch must sync back to quick toggle");
                QString percRestoreErr;
                failures += !require(proDlg.restoreState(percState, &percRestoreErr)
                                         && percToggle->isChecked() && percQuick->isChecked(),
                                     "restoreState must round-trip imagePerceptualTolerance across both toggles");
            }
        }

        // v7.9.0: collapsible image sidebars keep viewport primary
        {
            auto* diffModeBtn = proDlg.findChild<QPushButton*>(QStringLiteral("imageModeDiff"));
            if (diffModeBtn) {
                diffModeBtn->click();
                app.processEvents();
            }
            auto* leftPanel = proDlg.findChild<QWidget*>(QStringLiteral("imageQuickControlPanel"));
            auto* rightPanel = proDlg.findChild<QWidget*>(QStringLiteral("imageRegionInspectorPanel"));
            auto* leftToggle = proDlg.findChild<QPushButton*>(QStringLiteral("imageLeftSidebarToggle"));
            auto* rightToggle = proDlg.findChild<QPushButton*>(QStringLiteral("imageRightSidebarToggle"));
            failures += !require(leftPanel && rightPanel && leftToggle && rightToggle,
                                 "image workbench collapsible sidebar panels and toggles must exist");
            if (leftPanel && rightPanel && leftToggle && rightToggle) {
                failures += !require(leftPanel->isHidden() && rightPanel->isHidden()
                                     && !leftToggle->isChecked() && !rightToggle->isChecked(),
                                     "v9.4.0 BC5 restraint: sidebars should default to hidden state");
                leftToggle->click();
                app.processEvents();
                failures += !require(!leftPanel->isHidden() && leftToggle->isChecked(),
                                     "clicking left sidebar toggle must expand left panel");
                leftToggle->click();
                app.processEvents();
                failures += !require(leftPanel->isHidden() && !leftToggle->isChecked(),
                                     "clicking left sidebar toggle again must collapse left panel");
                rightToggle->click();
                app.processEvents();
                failures += !require(!rightPanel->isHidden() && rightToggle->isChecked(),
                                     "clicking right sidebar toggle must expand right panel");
                rightToggle->click();
                app.processEvents();
                failures += !require(rightPanel->isHidden() && !rightToggle->isChecked(),
                                     "clicking right sidebar toggle again must collapse right panel");
            }
        }

        // v7.11.0 Batch 2: floating zoom Navigator, >16 MP hint banner, and ImageSessionState round-trip
        {
            auto* nav = proDlg.findChild<QWidget*>(QStringLiteral("imageZoomNavigator"));
            auto* downBanner = proDlg.findChild<QLabel*>(QStringLiteral("imageDownsampledBanner"));
            auto* zIn = proDlg.findChild<QPushButton*>(QStringLiteral("imageZoomIn"));
            auto* fitBtn = proDlg.findChild<QPushButton*>(QStringLiteral("imageFit"));
            failures += !require(nav && downBanner && zIn && fitBtn,
                                 "v7.11.0 image zoom Navigator and >16 MP hint banner must exist");
            if (nav && downBanner && zIn && fitBtn) {
                failures += !require(!downBanner->isVisible(),
                                     "<=16 MP image must keep downsampled hint banner hidden");
                fitBtn->click();
                app.processEvents();
                failures += !require(!nav->isVisible(),
                                     "zoom Navigator must stay hidden in fit-to-window mode");
                for (int k = 0; k < 20; ++k) zIn->click();
                app.processEvents();
                failures += !require(nav->isVisible() && !nav->grab().isNull(),
                                     "zoom Navigator must auto-appear when zoomed beyond viewport");
                // v7.11.0 P1-5 regression: pan/scroll and 90-deg rotation must keep Navigator valid without thrashing
                auto* diffScroll = proDlg.findChild<QScrollArea*>(QStringLiteral("imageDiffScroll"));
                if (diffScroll && diffScroll->horizontalScrollBar()) {
                    for (int s = 1; s <= 5; ++s) {
                        diffScroll->horizontalScrollBar()->setValue(s * 10);
                        app.processEvents();
                    }
                    failures += !require(nav->isVisible() && !nav->grab().isNull(),
                                         "zoom Navigator must remain valid during scroll/pan");
                }
                if (auto* rotRight = proDlg.findChild<QPushButton*>(QStringLiteral("imageRotateRight"))) {
                    rotRight->click();
                    app.processEvents();
                    failures += !require(nav->isVisible() && !nav->grab().isNull(),
                                         "zoom Navigator must remain valid under 90-degree rotation");
                }
                fitBtn->click();
                app.processEvents();
                failures += !require(!nav->isVisible(),
                                     "zoom Navigator must auto-hide after returning to fit-to-window");
            }
            ImageSessionState st;
            st.tolerance = 9;
            st.perceptualTolerance = true;
            st.zoomPercent = 250;
            st.fitToWindow = false;
            const ImageSessionState rt = ImageSessionState::fromJson(st.toJson());
            failures += !require(rt.tolerance == 9 && rt.perceptualTolerance
                                     && rt.zoomPercent == 250 && !rt.fitToWindow,
                                 "ImageSessionState JSON round-trip must preserve typed fields");
        }

        // v9.1.0 Batch 2: Region pixel measurement (coords / size / DeltaRGB / DeltaE / Loupe) + Multi-frame TIFF switcher
        {
            proDlg.setMeasureMode(true);
            proDlg.setLoupeEnabled(true);
            app.processEvents();
            const QString meas = proDlg.measureRegion(QRect(0, 0, 16, 16));
            failures += !require(meas.contains(QStringLiteral("16×16"))
                                     && meas.contains(QStringLiteral("ΔRGB"))
                                     && meas.contains(QStringLiteral("ΔE")),
                                 "measureRegion must compute coordinates, dimensions, DeltaRGB, and CIE Lab DeltaE");
            auto* loupe = proDlg.findChild<QWidget*>(QStringLiteral("imageLoupeOverlay"));
            failures += !require(loupe != nullptr, "ImageLoupeOverlay must exist");
            proDlg.setLoupeEnabled(false);
            proDlg.setMeasureMode(false);

            // Minimal 2-page uncompressed 2x2 RGB TIFF helper to test multi-frame compare bar end-to-end
            auto write2PageTiff = [](const QString& path, uchar r0, uchar g0, uchar b0, uchar r1, uchar g1, uchar b1) {
                QByteArray t;
                auto u16 = [&](quint16 v) { t.append(char(v & 0xFF)); t.append(char((v >> 8) & 0xFF)); };
                auto u32 = [&](quint32 v) {
                    t.append(char(v & 0xFF)); t.append(char((v >> 8) & 0xFF));
                    t.append(char((v >> 16) & 0xFF)); t.append(char((v >> 24) & 0xFF));
                };
                auto addTag = [&](quint16 tag, quint16 type, quint32 cnt, quint32 val) {
                    u16(tag); u16(type); u32(cnt); u32(val);
                };
                // Header (8B) -> IFD0 at 8 (11 tags = 2 + 132 + 4 = 138B -> ends at 146)
                // BPS0 (6B) at 146..152, Pixels0 (12B) at 152..164
                // IFD1 at 164 (138B -> ends at 302), BPS1 (6B) at 302..308, Pixels1 (12B) at 308..320
                t.append("II", 2); u16(42); u32(8);
                auto writeIfd = [&](quint32 bpsOff, quint32 pixOff, quint32 nextIfd) {
                    u16(11);
                    addTag(256, 4, 1, 2);       // ImageWidth = 2
                    addTag(257, 4, 1, 2);       // ImageLength = 2
                    addTag(258, 3, 3, bpsOff);  // BitsPerSample = 8,8,8
                    addTag(259, 3, 1, 1);       // Compression = None
                    addTag(262, 3, 1, 2);       // Photometric = RGB
                    addTag(273, 4, 1, pixOff);  // StripOffsets
                    addTag(277, 3, 1, 3);       // SamplesPerPixel = 3
                    addTag(278, 4, 1, 2);       // RowsPerStrip = 2
                    addTag(279, 4, 1, 12);      // StripByteCounts = 12
                    addTag(284, 3, 1, 1);       // PlanarConfig = Chunky
                    addTag(296, 3, 1, 1);       // ResolutionUnit = None
                    u32(nextIfd);
                };
                writeIfd(146, 152, 164);
                u16(8); u16(8); u16(8);
                for (int i = 0; i < 4; ++i) { t.append(char(r0)); t.append(char(g0)); t.append(char(b0)); }
                writeIfd(302, 308, 0);
                u16(8); u16(8); u16(8);
                for (int i = 0; i < 4; ++i) { t.append(char(r1)); t.append(char(g1)); t.append(char(b1)); }
                QFile f(path);
                return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(t) == t.size();
            };
            const QString tifA = directory.filePath(QStringLiteral("mp_a.tif"));
            const QString tifB = directory.filePath(QStringLiteral("mp_b.tif"));
            failures += !require(write2PageTiff(tifA, 10, 20, 30, 40, 50, 60)
                                     && write2PageTiff(tifB, 10, 20, 30, 200, 10, 10),
                                 "write 2-page TIFF fixtures");
            proDlg.openWorkflowPair(tifA, tifB, true);
            waitIdle(proDlg, 5000);
            failures += !require(!proDlg.busy(), "multi-page TIFF compare should finish");
            auto* frameBar = proDlg.findChild<QWidget*>(QStringLiteral("imageFrameBar"));
            failures += !require(frameBar && frameBar->isVisible()
                                     && proDlg.totalFrameCount() == 2
                                     && proDlg.currentFrameIndex() == 1,
                                 "multi-page TIFF compare must show frame bar and auto-land on differing frame #2 (index 1)");
            const bool sel0 = proDlg.selectFrame(0);
            waitIdle(proDlg, 5000);
            failures += !require(sel0 && !proDlg.busy()
                                     && proDlg.currentFrameIndex() == 0
                                     && proDlg.property("imageDifferingPixels").toULongLong() == 0,
                                 "selectFrame(0) must switch to identical frame 0 with 0 differing pixels");
            const bool nextDiff = proDlg.nextDifferingFrame();
            waitIdle(proDlg, 5000);
            failures += !require(nextDiff && !proDlg.busy()
                                     && proDlg.currentFrameIndex() == 1
                                     && proDlg.property("imageDifferingPixels").toULongLong() == 4,
                                 "nextDifferingFrame must jump back to differing frame 1 with 4 differing pixels");
        }

        // v9.3.0 Batch 2: Interactive ROI ("仅比较选中区域"), ignore masks, and mismatched-dimension adaptive scaling
        {
            QImage baseImg(64, 64, QImage::Format_ARGB32);
            baseImg.fill(qRgba(40, 80, 120, 255));
            QImage patchImg = baseImg;
            for (int y = 40; y < 56; ++y) {
                for (int x = 40; x < 56; ++x) {
                    patchImg.setPixel(x, y, qRgba(240, 30, 30, 255));
                }
            }
            const QString roiA = directory.filePath(QStringLiteral("roi_a.png"));
            const QString roiB = directory.filePath(QStringLiteral("roi_b.png"));
            failures += !require(baseImg.save(roiA, "PNG") && patchImg.save(roiB, "PNG"),
                                 "save ROI/mask test fixtures");
            proDlg.openWorkflowPair(roiA, roiB, true);
            waitIdle(proDlg, 5000);
            failures += !require(!proDlg.busy()
                                     && proDlg.property("imageDifferingPixels").toULongLong() == 256,
                                 "full image comparison must detect all 256 differing patch pixels");

            // ROI outside differing patch -> 0 differing pixels
            proDlg.setCompareRoi(QRect(0, 0, 32, 32), true);
            waitIdle(proDlg, 5000);
            failures += !require(!proDlg.busy()
                                     && proDlg.property("imageDifferingPixels").toULongLong() == 0,
                                 "ROI excluding differing patch must report 0 differing pixels");

            // Clear ROI -> add ignore mask covering the patch -> 0 differing pixels
            proDlg.clearRegionMasks(true);
            waitIdle(proDlg, 5000);
            failures += !require(proDlg.property("imageDifferingPixels").toULongLong() == 256,
                                 "clearing region masks must restore full-image diff detection");
            proDlg.addIgnoreMask(QRect(38, 38, 20, 20), true);
            waitIdle(proDlg, 5000);
            failures += !require(!proDlg.busy()
                                     && proDlg.property("imageDifferingPixels").toULongLong() == 0,
                                 "ignore mask covering differing patch must suppress all 256 differing pixels");
            proDlg.clearRegionMasks(false);

            // Mismatched dimensions + adaptive scale-to-fit (64x64 vs 128x128 solid identical color)
            QImage bigSame(128, 128, QImage::Format_ARGB32);
            bigSame.fill(qRgba(40, 80, 120, 255));
            const QString scaledB = directory.filePath(QStringLiteral("scaled_128.png"));
            failures += !require(bigSame.save(scaledB, "PNG"), "save 128x128 solid fixture");
            proDlg.openWorkflowPair(roiA, scaledB, true);
            waitIdle(proDlg, 5000);
            failures += !require(proDlg.property("imageDifferingPixels").toULongLong() > 0,
                                 "unscaled 64x64 vs 128x128 must report size mismatch differences");
            proDlg.setScaleToFitMismatch(true, true);
            waitIdle(proDlg, 5000);
            auto* mismatchBanner = proDlg.findChild<QLabel*>(QStringLiteral("imageSizeMismatchBanner"));
            failures += !require(!proDlg.busy() && proDlg.isScaleToFitMismatch()
                                     && proDlg.property("imageDifferingPixels").toULongLong() == 0
                                     && mismatchBanner && mismatchBanner->isVisible(),
                                 "scaleToFitMismatch must scale right image to left size and report 0 differing pixels");
            proDlg.setScaleToFitMismatch(false, false);
        }

        proDlg.hide();
    }

    dialog.hide();
    app.processEvents();

    if (failures == 0) {
        std::cout << "All image compare dialog tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
