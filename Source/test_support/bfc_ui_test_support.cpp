#include "bfc_ui_test_support.h"

#include "apptheme.h"
#include "iworkflowpage.h"
#include "workflowux.h"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPlainTextEdit>
#include <QSettings>
#include <QWheelEvent>
#include <QWidget>

namespace bfctest {

ScopedSettingsSandbox::ScopedSettingsSandbox()
{
    if (dir_.isValid()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir_.path());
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
    workflowux::configureApplicationFont(app);
    apptheme::setMode(dark ? apptheme::Mode::Dark : apptheme::Mode::Light);
    app.setPalette(apptheme::buildPalette(dark));
    app.setStyleSheet(apptheme::buildStyleSheet(dark));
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

        apptheme::setMode(apptheme::Mode::Light);
        apptheme::setMonoFontSize(savedSize);
        if (auto* qapp = qobject_cast<QApplication*>(QCoreApplication::instance())) {
            qapp->setPalette(apptheme::buildPalette(false));
            qapp->setStyleSheet(apptheme::buildStyleSheet(false));
        }
        page->applyPreferences();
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

} // namespace bfctest
