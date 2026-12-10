#ifndef MEDIACOVERPANEL_H
#define MEDIACOVERPANEL_H

#include "mediacover.h"

#include <QFrame>
#include <QImage>

class QLabel;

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

private:
    QLabel* leftThumbLabel_;
    QLabel* leftMetaLabel_;
    QLabel* diffBadgeLabel_;
    QLabel* rightThumbLabel_;
    QLabel* rightMetaLabel_;
    bool hasAnyCover_ = false;
};

#endif // MEDIACOVERPANEL_H
