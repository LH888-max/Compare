#include "preferencesbus.h"
#include "apptheme.h"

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
