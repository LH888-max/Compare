#ifndef PREFERENCESBUS_H
#define PREFERENCESBUS_H

#include <QFont>
#include <QObject>
#include <QPair>
#include <QString>
#include <functional>

class QWidget;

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
    void requestHelp(const QString& topicId, const QString& anchor = QString());

    static void bindHelpShortcut(QWidget* target,
                                 const QString& topicId,
                                 const QString& anchor = QString());
    static void bindHelpShortcut(QWidget* target,
                                 std::function<QPair<QString, QString>()> resolver);

signals:
    void themeChanged(bool dark);
    void paletteChanged();
    void fontChanged(const QFont& monoFont);
    void shortcutsChanged();
    void formatsChanged();
    void sessionListChanged();
    void preferencesChanged();
    void helpRequested(const QString& topicId, const QString& anchor);

private:
    explicit PreferencesBus(QObject* parent = nullptr);
};

#endif // PREFERENCESBUS_H
