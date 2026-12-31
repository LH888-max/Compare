#include "preferencesbus.h"
#include "apptheme_tokens.h"

#include <QDialog>
#include <QKeySequence>
#include <QShortcut>
#include <QWidget>

PreferencesBus& PreferencesBus::instance()
{
    static PreferencesBus bus;
    return bus;
}

PreferencesBus::PreferencesBus(QObject* parent)
    : QObject(parent)
{
}

void PreferencesBus::notifyThemeChanged()
{
    emit themeChanged(apptheme::isDark());
    emit preferencesChanged();
}

void PreferencesBus::notifyPaletteChanged()
{
    emit paletteChanged();
    emit preferencesChanged();
}

void PreferencesBus::notifyFontChanged()
{
    emit fontChanged(apptheme::monoFont());
    emit preferencesChanged();
}

void PreferencesBus::notifyShortcutsChanged()
{
    emit shortcutsChanged();
    emit preferencesChanged();
}

void PreferencesBus::notifyFormatsChanged()
{
    emit formatsChanged();
    emit preferencesChanged();
}

void PreferencesBus::notifySessionListChanged()
{
    emit sessionListChanged();
}

void PreferencesBus::notifyAllChanged()
{
    emit formatsChanged();
    emit themeChanged(apptheme::isDark());
    emit paletteChanged();
    emit fontChanged(apptheme::monoFont());
    emit shortcutsChanged();
    emit preferencesChanged();
}

void PreferencesBus::requestHelp(const QString& topicId, const QString& anchor)
{
    emit helpRequested(topicId, anchor);
}

void PreferencesBus::bindHelpShortcut(QWidget* target,
                                      const QString& topicId,
                                      const QString& anchor)
{
    bindHelpShortcut(target, [topicId, anchor]() {
        return qMakePair(topicId, anchor);
    });
}

void PreferencesBus::bindHelpShortcut(QWidget* target,
                                      std::function<QPair<QString, QString>()> resolver)
{
    if (!target || !resolver) {
        return;
    }
    auto* shortcut = new QShortcut(QKeySequence(QKeySequence::HelpContents), target);
    shortcut->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(shortcut, &QShortcut::activated, target, [resolver = std::move(resolver)]() {
        const QPair<QString, QString> dest = resolver();
        PreferencesBus::instance().requestHelp(dest.first, dest.second);
    });
}
