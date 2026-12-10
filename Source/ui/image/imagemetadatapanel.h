#ifndef IMAGEMETADATAPANEL_H
#define IMAGEMETADATAPANEL_H

#include "imagemetadata.h"

#include <QFrame>

class QLabel;
class QTreeWidget;

class ImageMetadataPanel : public QFrame {
    Q_OBJECT

public:
    explicit ImageMetadataPanel(QWidget* parent = nullptr);

    void setMetadata(const imagecompare::ImageMetadata& left,
                     const imagecompare::ImageMetadata& right,
                     const QString& leftColorSpaceFallback = QString(),
                     const QString& rightColorSpaceFallback = QString());
    void clearMetadata();
    int differenceCount() const { return diffCount_; }

private:
    QLabel* titleLabel_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    int diffCount_ = 0;
};

#endif // IMAGEMETADATAPANEL_H
