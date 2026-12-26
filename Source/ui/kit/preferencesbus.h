#ifndef PREFERENCESBUS_H
#define PREFERENCESBUS_H

#include <QFont>
#include <QObject>

class PreferencesBus final : public QObject {
    Q_OBJECT

public:
    static PreferencesBus& instance();

    void notifyThemeChanged();
    void notifyPaletteChanged();
    void notifyFontChanged();
    void notifyShortcutsChanged();
    void notifyFormatsChanged();
    void notifySessionListChanged();
    void notifyAllChanged();

signals:
    void themeChanged(bool dark);
    void paletteChanged();
    void fontChanged(const QFont& monoFont);
    void shortcutsChanged();
    void formatsChanged();
    void sessionListChanged();
    void preferencesChanged();

private:
    explicit PreferencesBus(QObject* parent = nullptr);
};

#endif // PREFERENCESBUS_H
