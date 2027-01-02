#include "mediacoverpanel.h"
#include "apptheme.h"
#include "formatutils.h"
#include "toastwidget.h"
#include "i18n.h"

#include <QBuffer>
#include <QDialog>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QToolButton>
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
    leftThumbLabel_->setCursor(Qt::PointingHandCursor);
    rightThumbLabel_->setCursor(Qt::PointingHandCursor);
    leftThumbLabel_->setToolTip(i18n::tr("点击查看大图；右键可导出左侧封面"));
    rightThumbLabel_->setToolTip(i18n::tr("点击查看大图；右键可导出右侧封面"));
    leftThumbLabel_->installEventFilter(this);
    rightThumbLabel_->installEventFilter(this);

    compareBtn_ = new QPushButton(i18n::tr("图像对比"), this);
    compareBtn_->setObjectName(QStringLiteral("mediaCoverCompareBtn"));
    compareBtn_->setProperty("compactAction", true);
    compareBtn_->setToolTip(i18n::tr("在图像对比页中像素级对比左右专辑封面"));
    compareBtn_->setEnabled(false);
    connect(compareBtn_, &QPushButton::clicked, this, [this]() {
        if (leftInfo_.present && rightInfo_.present) {
            emit compareCoversRequested(leftInfo_.imageBytes, leftInfo_.imageFormat,
                                        rightInfo_.imageBytes, rightInfo_.imageFormat);
        }
    });

    exportBtn_ = new QPushButton(i18n::tr("导出封面"), this);
    exportBtn_->setObjectName(QStringLiteral("mediaCoverExportBtn"));
    exportBtn_->setProperty("compactAction", true);
    exportBtn_->setEnabled(false);
    connect(exportBtn_, &QPushButton::clicked, this, [this]() {
        if (leftInfo_.present && rightInfo_.present) {
            QMenu menu(this);
            menu.addAction(i18n::tr("导出左侧封面..."), this, [this]() { exportCover(false); });
            menu.addAction(i18n::tr("导出右侧封面..."), this, [this]() { exportCover(true); });
            menu.exec(exportBtn_->mapToGlobal(QPoint(0, exportBtn_->height())));
        } else if (leftInfo_.present) {
            exportCover(false);
        } else if (rightInfo_.present) {
            exportCover(true);
        }
    });

    closeButton_ = new QToolButton(this);
    closeButton_->setObjectName(QStringLiteral("mediaCoverCloseBtn"));
    closeButton_->setAutoRaise(true);
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    closeButton_->setIconSize(QSize(13, 13));
    closeButton_->setFixedSize(22, 22);
    closeButton_->setToolTip(i18n::tr("收起封面图对照面板"));
    closeButton_->setAccessibleName(i18n::tr("关闭封面面板"));

    auto* centerCol = new QVBoxLayout();
    centerCol->setContentsMargins(0, 0, 0, 0);
    centerCol->setSpacing(6);
    centerCol->addWidget(diffBadgeLabel_, 0, Qt::AlignHCenter);
    auto* btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(0, 0, 0, 0);
    btnRow->setSpacing(6);
    btnRow->addWidget(compareBtn_);
    btnRow->addWidget(exportBtn_);
    centerCol->addLayout(btnRow);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 6, 8, 6);
    row->setSpacing(12);
    row->addStretch(1);
    row->addWidget(leftMetaLabel_, 1);
    row->addWidget(leftThumbLabel_);
    row->addLayout(centerCol);
    row->addWidget(rightThumbLabel_);
    row->addWidget(rightMetaLabel_, 1);
    row->addStretch(1);
    row->addWidget(closeButton_, 0, Qt::AlignTop);

    clearCovers();
}

void MediaCoverPanel::setCovers(const mediacompare::CoverArtInfo& leftInfo,
                                const QImage& leftThumb,
                                const mediacompare::CoverArtInfo& rightInfo,
                                const QImage& rightThumb)
{
    leftInfo_ = leftInfo;
    rightInfo_ = rightInfo;
    hasAnyCover_ = leftInfo.present || rightInfo.present;
    if (compareBtn_) compareBtn_->setEnabled(leftInfo.present && rightInfo.present);
    if (exportBtn_) exportBtn_->setEnabled(hasAnyCover_);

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
    leftInfo_ = {};
    rightInfo_ = {};
    hasAnyCover_ = false;
    if (compareBtn_) compareBtn_->setEnabled(false);
    if (exportBtn_) exportBtn_->setEnabled(false);
    leftThumbLabel_->setPixmap(QPixmap());
    leftThumbLabel_->setText(i18n::tr("无封面"));
    rightThumbLabel_->setPixmap(QPixmap());
    rightThumbLabel_->setText(i18n::tr("无封面"));
    leftMetaLabel_->setText(i18n::tr("左侧封面\n无内嵌封面"));
    rightMetaLabel_->setText(i18n::tr("右侧封面\n无内嵌封面"));
    diffBadgeLabel_->setText(i18n::tr("两侧均无内嵌封面"));
}

bool MediaCoverPanel::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == leftThumbLabel_ || watched == rightThumbLabel_)
        && event && event->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(event);
        const bool isRight = (watched == rightThumbLabel_);
        const auto& info = isRight ? rightInfo_ : leftInfo_;
        if (!info.present) return false;
        if (me->button() == Qt::LeftButton) {
            openFullImagePreview(isRight);
            return true;
        }
        if (me->button() == Qt::RightButton) {
            QMenu menu(this);
            menu.addAction(i18n::tr("查看大图"), this, [this, isRight]() { openFullImagePreview(isRight); });
            menu.addAction(i18n::tr("导出封面图片..."), this, [this, isRight]() { exportCover(isRight); });
            if (leftInfo_.present && rightInfo_.present) {
                menu.addSeparator();
                menu.addAction(i18n::tr("在图像对比页中对比封面"), this, [this]() {
                    emit compareCoversRequested(leftInfo_.imageBytes, leftInfo_.imageFormat,
                                                rightInfo_.imageBytes, rightInfo_.imageFormat);
                });
            }
            menu.exec(me->globalPosition().toPoint());
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

void MediaCoverPanel::openFullImagePreview(bool rightSide)
{
    const auto& info = rightSide ? rightInfo_ : leftInfo_;
    if (!info.present || info.imageBytes.isEmpty()) return;
    QByteArray copy = info.imageBytes;
    QBuffer buf(&copy);
    buf.open(QIODevice::ReadOnly);
    QImageReader reader(&buf);
    reader.setAutoTransform(true);
    const QImage img = reader.read();
    if (img.isNull()) return;

    QDialog dlg(this);
    dlg.setWindowTitle(rightSide ? i18n::tr("右侧专辑封面预览") : i18n::tr("左侧专辑封面预览"));
    dlg.resize(qBound(360, img.width() + 48, 760), qBound(360, img.height() + 96, 760));
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(16, 14, 16, 14);
    lay->setSpacing(10);
    auto* picLbl = new QLabel(&dlg);
    picLbl->setAlignment(Qt::AlignCenter);
    const QSize maxSz(680, 620);
    picLbl->setPixmap(QPixmap::fromImage(img).scaled(maxSz, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    lay->addWidget(picLbl, 1);
    auto* bottom = new QHBoxLayout();
    auto* meta = new QLabel(
        QStringLiteral("%1 × %2 · %3 · %4")
            .arg(img.width()).arg(img.height())
            .arg(info.imageFormat.isEmpty() ? QStringLiteral("IMAGE") : info.imageFormat)
            .arg(formatutils::formatBytes(info.imageBytes.size(), formatutils::ByteUnitStyle::Short)),
        &dlg);
    meta->setProperty("role", QStringLiteral("mutedHint"));
    auto* saveBtn = new QPushButton(i18n::tr("导出封面..."), &dlg);
    connect(saveBtn, &QPushButton::clicked, &dlg, [this, rightSide]() { exportCover(rightSide); });
    auto* closeBtn = new QPushButton(i18n::tr("关闭"), &dlg);
    closeBtn->setDefault(true);
    connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    bottom->addWidget(meta, 1);
    bottom->addWidget(saveBtn);
    bottom->addWidget(closeBtn);
    lay->addLayout(bottom);
    dlg.exec();
}

void MediaCoverPanel::exportCover(bool rightSide)
{
    const auto& info = rightSide ? rightInfo_ : leftInfo_;
    if (!info.present || info.imageBytes.isEmpty()) return;
    const QString ext = info.imageFormat.compare(QStringLiteral("JPEG"), Qt::CaseInsensitive) == 0
        ? QStringLiteral("jpg")
        : (info.imageFormat.compare(QStringLiteral("WEBP"), Qt::CaseInsensitive) == 0
               ? QStringLiteral("webp") : QStringLiteral("png"));
    const QString defaultName = (rightSide ? QStringLiteral("right_cover.") : QStringLiteral("left_cover.")) + ext;
    const QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("导出专辑封面"), defaultName,
        i18n::tr("图像文件 (*.png *.jpg *.jpeg *.webp);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || f.write(info.imageBytes) != info.imageBytes.size()) {
        QMessageBox::warning(this, i18n::tr("导出封面失败"), f.errorString());
        return;
    }
    ToastWidget::showToast(this, i18n::tr("专辑封面已导出：") + path);
}
