#include "mediacoverpanel.h"
#include "formatutils.h"
#include "i18n.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QVBoxLayout>

namespace {


QString describeCover(const QString& sideTitle, const mediacompare::CoverArtInfo& info)
{
    if (!info.present) {
        return sideTitle + i18n::tr("\n无内嵌封面");
    }
    QStringList parts;
    if (!info.imageFormat.isEmpty()) parts.append(info.imageFormat);
    if (info.width > 0 && info.height > 0) {
        parts.append(QStringLiteral("%1×%2").arg(info.width).arg(info.height));
    }
    parts.append(formatutils::formatBytes(static_cast<qint64>(info.imageBytes.size()),
                                          formatutils::ByteUnitStyle::Iec, -1));
    if (!info.containerFormat.isEmpty()) parts.append(info.containerFormat);
    return sideTitle + QLatin1Char('\n') + parts.join(QStringLiteral(" · "));
}

QLabel* makeThumbLabel(const QString& objectName, QWidget* parent)
{
    auto* lbl = new QLabel(parent);
    lbl->setObjectName(objectName);
    lbl->setFixedSize(88, 88);
    lbl->setAlignment(Qt::AlignCenter);
    lbl->setFrameShape(QFrame::NoFrame);
    lbl->setProperty("unifiedGroup", true);
    lbl->setText(i18n::tr("无封面"));
    return lbl;
}

} // namespace

MediaCoverPanel::MediaCoverPanel(QWidget* parent)
    : QFrame(parent),
      leftThumbLabel_(makeThumbLabel(QStringLiteral("mediaLeftCoverThumb"), this)),
      leftMetaLabel_(new QLabel(this)),
      diffBadgeLabel_(new QLabel(this)),
      rightThumbLabel_(makeThumbLabel(QStringLiteral("mediaRightCoverThumb"), this)),
      rightMetaLabel_(new QLabel(this))
{
    setObjectName(QStringLiteral("mediaCoverPanel"));
    setFrameShape(QFrame::NoFrame);
    setProperty("appleInspector", true);

    leftMetaLabel_->setObjectName(QStringLiteral("mediaLeftCoverInfo"));
    leftMetaLabel_->setWordWrap(true);
    rightMetaLabel_->setObjectName(QStringLiteral("mediaRightCoverInfo"));
    rightMetaLabel_->setWordWrap(true);
    diffBadgeLabel_->setObjectName(QStringLiteral("mediaCoverDiffBadge"));
    diffBadgeLabel_->setAlignment(Qt::AlignCenter);
    diffBadgeLabel_->setWordWrap(true);

    leftMetaLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    rightMetaLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 6, 10, 6);
    row->setSpacing(12);
    row->addStretch(1);
    row->addWidget(leftMetaLabel_, 1);
    row->addWidget(leftThumbLabel_);
    row->addWidget(diffBadgeLabel_);
    row->addWidget(rightThumbLabel_);
    row->addWidget(rightMetaLabel_, 1);
    row->addStretch(1);

    clearCovers();
}

void MediaCoverPanel::setCovers(const mediacompare::CoverArtInfo& leftInfo,
                                const QImage& leftThumb,
                                const mediacompare::CoverArtInfo& rightInfo,
                                const QImage& rightThumb)
{
    hasAnyCover_ = leftInfo.present || rightInfo.present;

    auto applyThumb = [](QLabel* label, const mediacompare::CoverArtInfo& info, const QImage& img) {
        if (info.present && !img.isNull()) {
            const qreal dpr = qMax(1.0, label->devicePixelRatioF());
            const QSize targetLogical = label->size() - QSize(4, 4);
            QPixmap pm = QPixmap::fromImage(img).scaled(
                targetLogical * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            pm.setDevicePixelRatio(dpr);
            label->setPixmap(pm);
            label->setText(QString());
        } else {
            label->setPixmap(QPixmap());
            label->setText(info.present ? i18n::tr("封面数据") : i18n::tr("无封面"));
        }
    };
    applyThumb(leftThumbLabel_, leftInfo, leftThumb);
    applyThumb(rightThumbLabel_, rightInfo, rightThumb);

    leftMetaLabel_->setText(describeCover(i18n::tr("左侧封面"), leftInfo));
    rightMetaLabel_->setText(describeCover(i18n::tr("右侧封面"), rightInfo));

    if (!leftInfo.present && !rightInfo.present) {
        diffBadgeLabel_->setText(i18n::tr("两侧均无内嵌封面"));
    } else if (leftInfo.present && !rightInfo.present) {
        diffBadgeLabel_->setText(i18n::tr("仅左侧有封面"));
    } else if (!leftInfo.present && rightInfo.present) {
        diffBadgeLabel_->setText(i18n::tr("仅右侧有封面"));
    } else if (leftInfo.sha256Hex == rightInfo.sha256Hex && !leftInfo.sha256Hex.isEmpty()) {
        diffBadgeLabel_->setText(i18n::tr("封面完全相同"));
    } else {
        diffBadgeLabel_->setText(i18n::tr("封面不同"));
    }
}

void MediaCoverPanel::clearCovers()
{
    hasAnyCover_ = false;
    leftThumbLabel_->setPixmap(QPixmap());
    leftThumbLabel_->setText(i18n::tr("无封面"));
    rightThumbLabel_->setPixmap(QPixmap());
    rightThumbLabel_->setText(i18n::tr("无封面"));
    leftMetaLabel_->setText(i18n::tr("左侧封面\n无内嵌封面"));
    rightMetaLabel_->setText(i18n::tr("右侧封面\n无内嵌封面"));
    diffBadgeLabel_->setText(i18n::tr("两侧均无内嵌封面"));
}
