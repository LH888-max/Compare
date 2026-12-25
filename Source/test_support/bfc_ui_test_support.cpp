#include "bfc_ui_test_support.h"

#include "apptheme.h"
#include "iworkflowpage.h"
#include "settingsstore.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMetaMethod>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStyle>
#include <QTabBar>
#include <QTest>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace bfctest {

ScopedSettingsSandbox::ScopedSettingsSandbox()
{
    if (dir_.isValid()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir_.path());
        settingsstore::installExternalConverterBackend();
        apptheme::invalidateCaches();
    }
}

ScopedSettingsSandbox::~ScopedSettingsSandbox()
{
    apptheme::invalidateCaches();
}

bool ScopedSettingsSandbox::isValid() const
{
    return dir_.isValid();
}

QString ScopedSettingsSandbox::settingsDirPath() const
{
    return dir_.path();
}

BfcUiTestApp::BfcUiTestApp(int& argc, char** argv, bool applyProductionTheme)
    : sandbox_(),
      app_(std::make_unique<QApplication>(argc, argv))
{
    if (applyProductionTheme && app_) {
        applyProductionStyle(*app_, false);
    }
}

BfcUiTestApp::~BfcUiTestApp() = default;

QApplication& BfcUiTestApp::app()
{
    return *app_;
}

bool BfcUiTestApp::isValid() const
{
    return sandbox_.isValid() && app_ != nullptr;
}

QString BfcUiTestApp::settingsDirPath() const
{
    return sandbox_.settingsDirPath();
}

void BfcUiTestApp::applyProductionStyle(QApplication& app, bool dark)
{
    apptheme::setMode(dark ? apptheme::Mode::Dark : apptheme::Mode::Light);
    apptheme::applyApplicationStyle(app);
}

namespace {

bool fail(QString* out, const QString& message)
{
    if (out) {
        *out = message;
    }
    return false;
}

QWidget* findZoomableChild(QWidget* root)
{
    if (!root) {
        return nullptr;
    }
    const QList<QWidget*> all = root->findChildren<QWidget*>();
    for (QWidget* w : all) {
        if (w && w->property("bfcZoomTarget").toBool()) {
            return w;
        }
    }
    return nullptr;
}

} // namespace

bool verifyWorkflowPageContract(QWidget* pageWidget,
                                IWorkflowPage* page,
                                QString* failureReason,
                                const PageContractOptions& options)
{
    if (!pageWidget || !page) {
        return fail(failureReason, QStringLiteral("page widget or IWorkflowPage pointer is null"));
    }
    if (page->workflowId().trimmed().isEmpty()) {
        return fail(failureReason, QStringLiteral("workflowId() must not be empty"));
    }
    if (page->isBusy()) {
        return fail(failureReason, QStringLiteral("newly created page should not be busy"));
    }

    // Idle cancel must be safe.
    page->requestCancel();

    if (options.checkSessionRoundTrip) {
        const QJsonObject initial = page->workflowSessionState();
        QString restoreError;
        if (!page->restoreWorkflowSessionState(initial, &restoreError)) {
            return fail(failureReason,
                        QStringLiteral("restoreWorkflowSessionState failed: ") + restoreError);
        }
        const QJsonObject roundTripped = page->workflowSessionState();
        if (roundTripped != initial) {
            return fail(
                failureReason,
                QStringLiteral("sessionState round-trip mismatch:\ninitial=%1\nrestored=%2")
                    .arg(QString::fromUtf8(QJsonDocument(initial).toJson(QJsonDocument::Compact)),
                         QString::fromUtf8(QJsonDocument(roundTripped).toJson(QJsonDocument::Compact))));
        }
    }

    if (options.checkPreferencesRefresh) {
        const apptheme::Mode savedMode = apptheme::currentMode();
        const int savedSize = apptheme::monoFontSize();

        apptheme::setMode(apptheme::Mode::Dark);
        apptheme::setMonoFontSize(12);
        if (auto* qapp = qobject_cast<QApplication*>(QCoreApplication::instance())) {
            qapp->setPalette(apptheme::buildPalette(true));
            qapp->setStyleSheet(apptheme::buildStyleSheet(true));
        }
        page->applyPreferences();
        QCoreApplication::processEvents();

        if (options.checkUiAudit) {
            const bool wasVisible = pageWidget->isVisible();
            const QSize savedGeom = pageWidget->size();
            pageWidget->resize(1280, 760);
            if (!wasVisible) {
                pageWidget->show();
            }
            QCoreApplication::processEvents();
            const UiAuditReport darkAudit = auditWidgetTree(pageWidget);
            if (!darkAudit.ok()) {
                if (!wasVisible) {
                    pageWidget->hide();
                }
                pageWidget->resize(savedGeom);
                apptheme::setMonoFontSize(savedSize);
                apptheme::setMode(savedMode);
                return fail(failureReason,
                            QStringLiteral("UI audit failed (dark) on '%1':\n%2")
                                .arg(page->workflowId(), darkAudit.summary()));
            }
            if (!wasVisible) {
                pageWidget->hide();
            }
            pageWidget->resize(savedGeom);
        }

        apptheme::setMode(apptheme::Mode::Light);
        apptheme::setMonoFontSize(savedSize);
        if (auto* qapp = qobject_cast<QApplication*>(QCoreApplication::instance())) {
            qapp->setPalette(apptheme::buildPalette(false));
            qapp->setStyleSheet(apptheme::buildStyleSheet(false));
        }
        page->applyPreferences();
        QCoreApplication::processEvents();

        if (options.checkUiAudit) {
            const bool wasVisible = pageWidget->isVisible();
            const QSize savedGeom = pageWidget->size();
            pageWidget->resize(1280, 760);
            if (!wasVisible) {
                pageWidget->show();
            }
            QCoreApplication::processEvents();
            const UiAuditReport lightAudit = auditWidgetTree(pageWidget);
            if (!lightAudit.ok()) {
                if (!wasVisible) {
                    pageWidget->hide();
                }
                pageWidget->resize(savedGeom);
                apptheme::setMode(savedMode);
                return fail(failureReason,
                            QStringLiteral("UI audit failed (light) on '%1':\n%2")
                                .arg(page->workflowId(), lightAudit.summary()));
            }
            if (!wasVisible) {
                pageWidget->hide();
            }
            pageWidget->resize(savedGeom);
        }

        apptheme::setMode(savedMode);
        QCoreApplication::processEvents();
    }

    if (options.checkCtrlWheelZoom) {
        QWidget* zoomTarget = findZoomableChild(pageWidget);
        if (!zoomTarget) {
            if (options.expectZoomable) {
                return fail(failureReason,
                            QStringLiteral("expected a child widget with property bfcZoomTarget=true on workflow '%1'")
                                .arg(page->workflowId()));
            }
        } else {
            const int beforeSize = zoomTarget->font().pointSize() > 0
                ? zoomTarget->font().pointSize()
                : apptheme::monoFontSize();
            QWidget* receiver = zoomTarget;
            if (auto* area = qobject_cast<QAbstractScrollArea*>(zoomTarget)) {
                if (area->viewport()) {
                    receiver = area->viewport();
                }
            }
            const QPointF pos(10.0, 10.0);
            const QPointF globalPos = receiver->mapToGlobal(pos.toPoint());
            QWheelEvent wheelUp(pos, globalPos, QPoint(), QPoint(0, 120),
                                Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(receiver, &wheelUp);
            QCoreApplication::processEvents();
            const int afterSize = zoomTarget->font().pointSize();
            if (afterSize <= beforeSize) {
                return fail(failureReason,
                            QStringLiteral("Ctrl+Wheel zoom did not increase font size on %1 (before=%2, after=%3)")
                                .arg(zoomTarget->objectName().isEmpty()
                                         ? QString::fromLatin1(zoomTarget->metaObject()->className())
                                         : zoomTarget->objectName())
                                .arg(beforeSize)
                                .arg(afterSize));
            }
            // Reset zoom back down so subsequent test steps see normal font size.
            QWheelEvent wheelDown(pos, globalPos, QPoint(), QPoint(0, -120),
                                  Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(receiver, &wheelDown);
            QCoreApplication::processEvents();
        }
    }

    return true;
}

namespace {

double linearizeSrgbChannel(int channel255)
{
    const double s = std::clamp(channel255 / 255.0, 0.0, 1.0);
    return (s <= 0.03928) ? (s / 12.92) : std::pow((s + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const QColor& c)
{
    return 0.2126 * linearizeSrgbChannel(c.red())
        + 0.7152 * linearizeSrgbChannel(c.green())
        + 0.0722 * linearizeSrgbChannel(c.blue());
}

QString widgetLabelPath(const QWidget* w)
{
    if (!w) {
        return QStringLiteral("<null>");
    }
    const QString cls = QString::fromLatin1(w->metaObject()->className());
    return w->objectName().isEmpty() ? cls : QStringLiteral("%1#%2").arg(cls, w->objectName());
}

bool hasLegacyMnemonic(const QString& text)
{
    static const QRegularExpression re(QStringLiteral("[\\x{4E00}-\\x{9FFF}]\\([SFERNVTH]\\)"));
    return re.match(text).hasMatch();
}

} // namespace

QString UiAuditReport::summary() const
{
    if (issues.isEmpty()) {
        return QStringLiteral("UI audit OK (%1 widgets scanned)").arg(widgetsScanned);
    }
    QStringList lines;
    lines.reserve(issues.size() + 1);
    lines << QStringLiteral("UI audit found %1 issue(s) across %2 widget(s):")
                 .arg(issues.size())
                 .arg(widgetsScanned);
    for (const UiAuditIssue& issue : issues) {
        lines << QStringLiteral("  [%1] %2: %3").arg(issue.category, issue.widgetPath, issue.detail);
    }
    return lines.join(QLatin1Char('\n'));
}

double contrastRatio(const QColor& fg, const QColor& bg)
{
    QColor effectiveFg = fg;
    if (fg.alpha() < 255) {
        const double a = fg.alpha() / 255.0;
        effectiveFg = QColor(
            qRound(fg.red() * a + bg.red() * (1.0 - a)),
            qRound(fg.green() * a + bg.green() * (1.0 - a)),
            qRound(fg.blue() * a + bg.blue() * (1.0 - a)));
    }
    const double l1 = relativeLuminance(effectiveFg);
    const double l2 = relativeLuminance(bg);
    const double lighter = std::max(l1, l2);
    const double darker = std::min(l1, l2);
    return (lighter + 0.05) / (darker + 0.05);
}

UiAuditReport auditWidgetTree(QWidget* root, const UiAuditOptions& options)
{
    UiAuditReport report;
    if (!root) {
        return report;
    }

    QList<QWidget*> all = root->findChildren<QWidget*>();
    all.prepend(root);

    for (QWidget* w : std::as_const(all)) {
        if (!w || (w != root && w->isWindow()) || !w->isVisibleTo(root)) {
            continue;
        }
        ++report.widgetsScanned;
        const QString path = widgetLabelPath(w);

        if (options.checkZeroSizeInteractive) {
            const bool interactive = qobject_cast<QAbstractButton*>(w) != nullptr
                || qobject_cast<QLineEdit*>(w) != nullptr
                || qobject_cast<QComboBox*>(w) != nullptr;
            if (interactive && (w->width() <= 0 || w->height() <= 0)) {
                report.issues.append({QStringLiteral("ZeroSize"), path,
                                      QStringLiteral("size=%1x%2").arg(w->width()).arg(w->height())});
            }
        }

        if (options.checkChildBounds && w != root && w->parentWidget() && w->parentWidget()->isVisibleTo(root)) {
            QWidget* parent = w->parentWidget();
            if (!qobject_cast<QAbstractScrollArea*>(parent) && parent->objectName() != QStringLiteral("qt_scrollarea_viewport")) {
                const QRect pr = parent->rect();
                const QRect g = w->geometry();
                if (g.left() < pr.left() - options.clippingTolerancePx
                    || g.top() < pr.top() - options.clippingTolerancePx
                    || g.right() > pr.right() + options.clippingTolerancePx
                    || g.bottom() > pr.bottom() + options.clippingTolerancePx) {
                    report.issues.append({QStringLiteral("OutOfBounds"), path,
                                          QStringLiteral("child=(%1,%2 %3x%4) parent=(%5x%6)")
                                              .arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height())
                                              .arg(pr.width()).arg(pr.height())});
                }
            }
        }

        if (options.checkTextClipping) {
            if (const auto* lbl = qobject_cast<const QLabel*>(w)) {
                const QString t = lbl->text();
                if (!t.isEmpty() && !lbl->wordWrap() && lbl->textFormat() != Qt::RichText
                    && !lbl->property("bfcElidedLabel").toBool()
                    && !t.contains(QLatin1Char('<')) && !t.contains(QLatin1Char('\n'))) {
                    const int needed = lbl->fontMetrics().horizontalAdvance(t);
                    const int avail = lbl->contentsRect().width();
                    if (avail > 0 && needed > avail + options.clippingTolerancePx) {
                        report.issues.append({QStringLiteral("TextClipped"), path,
                                              QStringLiteral("text='%1' needed=%2px avail=%3px")
                                                  .arg(t.left(32)).arg(needed).arg(avail)});
                    }
                }
            } else if (const auto* btn = qobject_cast<const QPushButton*>(w)) {
                const QString t = btn->text();
                if (!t.isEmpty() && !t.contains(QLatin1Char('\n'))) {
                    const int needed = btn->fontMetrics().horizontalAdvance(t);
                    const int avail = btn->contentsRect().width();
                    if (avail > 0 && needed > avail + options.clippingTolerancePx) {
                        report.issues.append({QStringLiteral("TextClipped"), path,
                                              QStringLiteral("button='%1' needed=%2px avail=%3px")
                                                  .arg(t.left(32)).arg(needed).arg(avail)});
                    }
                }
            }
        }

        if (options.checkLegacyMnemonics) {
            QString textToCheck;
            if (const auto* btn = qobject_cast<const QAbstractButton*>(w)) {
                textToCheck = btn->text();
            } else if (const auto* lbl = qobject_cast<const QLabel*>(w)) {
                textToCheck = lbl->text();
            }
            if (!textToCheck.isEmpty() && hasLegacyMnemonic(textToCheck)) {
                report.issues.append({QStringLiteral("LegacyMnemonic"), path,
                                      QStringLiteral("text='%1'").arg(textToCheck.left(40))});
            }
        }

        if (options.checkSiblingOverlap) {
            QList<QWidget*> directVisible;
            for (QObject* childObj : std::as_const(w->children())) {
                auto* cw = qobject_cast<QWidget*>(childObj);
                if (!cw || !cw->isVisibleTo(root) || cw->isWindow()) {
                    continue;
                }
                if (cw->property("bfcOverlayWidget").toBool()
                    || cw->objectName().contains(QStringLiteral("Overlay"), Qt::CaseInsensitive)
                    || cw->objectName().contains(QStringLiteral("Toast"), Qt::CaseInsensitive)) {
                    continue;
                }
                directVisible.append(cw);
            }
            for (int i = 0; i < directVisible.size(); ++i) {
                for (int j = i + 1; j < directVisible.size(); ++j) {
                    const QRect inter = directVisible[i]->geometry().intersected(directVisible[j]->geometry());
                    if (inter.width() > options.overlapTolerancePx && inter.height() > options.overlapTolerancePx) {
                        report.issues.append({QStringLiteral("SiblingOverlap"), path,
                                              QStringLiteral("%1 overlaps %2 by %3x%4px")
                                                  .arg(widgetLabelPath(directVisible[i]),
                                                       widgetLabelPath(directVisible[j]))
                                                  .arg(inter.width()).arg(inter.height())});
                    }
                }
            }
        }
    }

    return report;
}

int runShardedQTest(QObject& testObject, int argc, char** argv)
{
    int shardIndex = -1;
    int shardTotal = 0;
    QStringList filteredArgs;
    for (int i = 0; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--bfc-shard") && i + 1 < argc) {
            const QString spec = QString::fromLocal8Bit(argv[++i]);
            const QStringList parts = spec.split(QLatin1Char('/'));
            if (parts.size() == 2) {
                shardIndex = parts[0].toInt();
                shardTotal = parts[1].toInt();
            }
            continue;
        }
        if (arg.startsWith(QStringLiteral("--bfc-shard="))) {
            const QString spec = arg.mid(12);
            const QStringList parts = spec.split(QLatin1Char('/'));
            if (parts.size() == 2) {
                shardIndex = parts[0].toInt();
                shardTotal = parts[1].toInt();
            }
            continue;
        }
        filteredArgs.append(arg);
    }

    if (shardTotal <= 1 || shardIndex < 0 || shardIndex >= shardTotal) {
        return QTest::qExec(&testObject, argc, argv);
    }

    const QMetaObject* mo = testObject.metaObject();
    QStringList allSlots;
    for (int i = mo->methodOffset(); i < mo->methodCount(); ++i) {
        const QMetaMethod m = mo->method(i);
        if (m.methodType() != QMetaMethod::Slot || m.access() != QMetaMethod::Private || m.parameterCount() != 0) {
            continue;
        }
        const QString name = QString::fromLatin1(m.name());
        if (name == QStringLiteral("initTestCase") || name == QStringLiteral("initTestCase_data")
            || name == QStringLiteral("cleanupTestCase") || name == QStringLiteral("init")
            || name == QStringLiteral("cleanup") || name.endsWith(QStringLiteral("_data"))) {
            continue;
        }
        allSlots.append(name);
    }

    int picked = 0;
    for (int i = 0; i < allSlots.size(); ++i) {
        if ((i % shardTotal) == shardIndex) {
            filteredArgs.append(allSlots.at(i));
            ++picked;
        }
    }
    if (picked == 0) {
        return 0;
    }
    return QTest::qExec(&testObject, filteredArgs);
}

} // namespace bfctest
