#ifndef BFC_FOLDERBATCHPROGRESSDRAWER_H
#define BFC_FOLDERBATCHPROGRESSDRAWER_H

#include "folderoperation.h"

#include <QElapsedTimer>
#include <QFrame>
#include <QVector>

class QLabel;
class QProgressBar;
class QPushButton;
class QStandardItemModel;
class QTableView;
class QToolButton;
class QWidget;

class FolderBatchProgressDrawer final : public QFrame {
    Q_OBJECT

public:
    explicit FolderBatchProgressDrawer(QWidget* parent = nullptr);

    void beginBatch(const folderoperation::Plan& plan);
    void updateProgress(const folderoperation::Progress& progress);
    void setPaused(bool paused);
    void finishBatch(const folderoperation::Plan& executedPlan,
                     const folderoperation::Result& result);

    int issueCount() const { return issues_.size(); }
    bool isRunning() const { return running_; }

signals:
    void pauseRequested();
    void cancelRequested();
    void retryOperationsRequested(const folderoperation::Plan& retryPlan);

private:
    void populateIssues(const QVector<folderoperation::Operation>& issues);
    void triggerRetry(bool selectedOnly);
    void updateIssueButtons();
    static QString formatEtaSeconds(double seconds);

    QLabel* titleLabel_ = nullptr;
    QLabel* metricsLabel_ = nullptr;
    QPushButton* pauseBtn_ = nullptr;
    QPushButton* cancelBtn_ = nullptr;
    QToolButton* closeBtn_ = nullptr;

    QProgressBar* overallBar_ = nullptr;
    QLabel* overallLabel_ = nullptr;
    QProgressBar* currentFileBar_ = nullptr;
    QLabel* currentFileLabel_ = nullptr;

    QWidget* issuesContainer_ = nullptr;
    QTableView* issuesTable_ = nullptr;
    QStandardItemModel* issuesModel_ = nullptr;
    QPushButton* retryAllBtn_ = nullptr;
    QPushButton* retrySelectedBtn_ = nullptr;

    folderoperation::Plan lastPlan_;
    QVector<folderoperation::Operation> issues_;
    QElapsedTimer timer_;
    qint64 pausedMsTotal_ = 0;
    qint64 pauseStartedMs_ = -1;
    qint64 lastSampleMs_ = 0;
    quint64 lastSampleBytes_ = 0;
    double smoothedBytesPerSec_ = 0.0;
    bool running_ = false;
    bool paused_ = false;
};

#endif // BFC_FOLDERBATCHPROGRESSDRAWER_H
