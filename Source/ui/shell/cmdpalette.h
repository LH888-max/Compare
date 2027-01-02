#ifndef CMDPALETTE_H
#define CMDPALETTE_H

#include "apptheme.h"

#include <QDialog>
#include <QString>
#include <QVector>

#include <functional>

class QEvent;
class QGraphicsDropShadowEffect;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPropertyAnimation;

struct CmdItem {
    QString id;
    QString title;
    QString category;
    QString keywords;
    QString shortcut;
    apptheme::IconId icon = apptheme::IconId::Search;
    std::function<void()> run;
};

class CmdPalette : public QDialog {
    Q_OBJECT

public:
    explicit CmdPalette(QWidget* parent = nullptr);

    void setItems(const QVector<CmdItem>& items);
    void openCentered(QWidget* anchor);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void applyTheme();
    void rebuildList(const QString& query);
    void runCurrent();

    QLineEdit* searchEdit_;
    QListWidget* listWidget_;
    QLabel* searchIconLabel_ = nullptr;
    QGraphicsDropShadowEffect* shadowEffect_ = nullptr;
    QPropertyAnimation* showAnim_ = nullptr;
    QVector<CmdItem> items_;
    QVector<int> visibleIndices_;
};

#endif // CMDPALETTE_H
