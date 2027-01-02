#ifndef MEDIACOVERPANEL_H
#define MEDIACOVERPANEL_H

#include "mediacover.h"

#include <QFrame>
#include <QImage>

class QLabel;
class QPushButton;
class QToolButton;

class MediaCoverPanel : public QFrame {
    Q_OBJECT

public:
    explicit MediaCoverPanel(QWidget* parent = nullptr);

    void setCovers(const mediacompare::CoverArtInfo& leftInfo,
                   const QImage& leftThumb,
                   const mediacompare::CoverArtInfo& rightInfo,
                   const QImage& rightThumb);
    void clearCovers();
    bool hasAnyCover() const { return hasAnyCover_; }
    QToolButton* closeButton() const { return closeButton_; }

signals:
    void compareCoversRequested(const QByteArray& leftBytes,
                                const QString& leftFormat,
                                const QByteArray& rightBytes,
                                const QString& rightFormat);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void openFullImagePreview(bool rightSide);
    void exportCover(bool rightSide);

    QLabel* leftThumbLabel_;
    QLabel* leftMetaLabel_;
    QLabel* diffBadgeLabel_;
    QLabel* rightThumbLabel_;
    QLabel* rightMetaLabel_;
    QPushButton* compareBtn_ = nullptr;
    QPushButton* exportBtn_ = nullptr;
    QToolButton* closeButton_ = nullptr;
    mediacompare::CoverArtInfo leftInfo_;
    mediacompare::CoverArtInfo rightInfo_;
    bool hasAnyCover_ = false;
};

#endif // MEDIACOVERPANEL_H
