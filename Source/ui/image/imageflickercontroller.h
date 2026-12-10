#ifndef IMAGEFLICKERCONTROLLER_H
#define IMAGEFLICKERCONTROLLER_H

#include <QObject>

class QTimer;

class ImageFlickerController : public QObject {
    Q_OBJECT

public:
    explicit ImageFlickerController(QObject* parent = nullptr);

    void setActive(bool active);
    bool isActive() const { return active_; }

    void setPlaying(bool playing);
    bool isPlaying() const { return playing_; }
    void togglePlaying();

    void setIntervalMs(int ms);
    int intervalMs() const { return intervalMs_; }

    bool showingRight() const { return showingRight_; }
    void stepOnce();
    void resetToLeft();

signals:
    void showingSideChanged(bool showingRight);
    void stateChanged();

private:
    void syncTimer();

    QTimer* timer_ = nullptr;
    bool active_ = false;
    bool playing_ = true;
    bool showingRight_ = false;
    int intervalMs_ = 500;
};

#endif // IMAGEFLICKERCONTROLLER_H
