#include "imagemetadatapanel.h"

#include "apptheme_tokens.h"
#include "formatutils.h"
#include "i18n.h"

#include <QColor>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPalette>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace {


QString dashIfEmpty(const QString& value)
{
    return value.trimmed().isEmpty() ? QStringLiteral("—") : value;
}

QString formatDimensions(const imagecompare::ImageMetadata& m)
{
    if (!m.valid || m.width <= 0 || m.height <= 0) return QStringLiteral("—");
    return i18n::tr("%1 × %2 px").arg(m.width).arg(m.height);
}

QString formatSize(const imagecompare::ImageMetadata& m)
{
    if (!m.valid) return QStringLiteral("—");
    return formatutils::formatBytes(static_cast<quint64>(qMax<qint64>(0, m.fileSize)),
                                    formatutils::ByteUnitStyle::Short);
}

QString formatDepth(const imagecompare::ImageMetadata& m)
{
    if (!m.valid) return QStringLiteral("—");
    if (m.bitDepth > 0 && !m.pixelFormat.isEmpty()) {
        return i18n::tr("%1 位 · %2%3")
            .arg(m.bitDepth)
            .arg(m.pixelFormat)
            .arg(m.hasAlpha ? i18n::tr("（含 Alpha）") : QString());
    }
    return dashIfEmpty(m.pixelFormat);
}

QString formatDpi(const imagecompare::ImageMetadata& m)
{
    if (!m.valid || (m.dpiX <= 0 && m.dpiY <= 0)) return QStringLiteral("—");
    return i18n::tr("%1 × %2 DPI").arg(m.dpiX).arg(m.dpiY);
}

} // namespace

ImageMetadataPanel::ImageMetadataPanel(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("imageMetadataPanel"));
    setProperty("surfacePane", true);
    setMaximumHeight(200);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 6, 8, 6);
    root->setSpacing(4);

    auto* header = new QHBoxLayout;
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(8);
    titleLabel_ = new QLabel(i18n::tr("图像元数据与 EXIF 对照"), this);
    titleLabel_->setProperty("paneHeader", true);
    summaryLabel_ = new QLabel(i18n::tr("等待比较"), this);
    summaryLabel_->setObjectName(QStringLiteral("imageMetadataDiffSummary"));
    header->addWidget(titleLabel_);
    header->addStretch(1);
    header->addWidget(summaryLabel_);
    root->addLayout(header);

    tree_ = new QTreeWidget(this);
    tree_->setObjectName(QStringLiteral("imageMetadataTable"));
    tree_->setColumnCount(3);
    tree_->setHeaderLabels({i18n::tr("属性"), i18n::tr("左侧 A"), i18n::tr("右侧 B")});
    tree_->setRootIsDecorated(false);
    tree_->setAlternatingRowColors(true);
    tree_->setUniformRowHeights(true);
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->header()->setStretchLastSection(true);
    tree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    root->addWidget(tree_, 1);
}

void ImageMetadataPanel::setMetadata(const imagecompare::ImageMetadata& left,
                                     const imagecompare::ImageMetadata& right,
                                     const QString& leftColorSpaceFallback,
                                     const QString& rightColorSpaceFallback)
{
    tree_->clear();
    diffCount_ = 0;
    const bool dark = apptheme::isDarkPalette(this);
    const QColor diffBg = apptheme::diffColor(apptheme::DiffColorRole::Different, dark);

    const QString leftCs = !left.colorSpace.isEmpty() ? left.colorSpace : leftColorSpaceFallback;
    const QString rightCs = !right.colorSpace.isEmpty() ? right.colorSpace : rightColorSpaceFallback;

    const auto addRow = [&](const QString& label, const QString& valA, const QString& valB) {
        auto* item = new QTreeWidgetItem(tree_);
        item->setText(0, label);
        item->setText(1, valA);
        item->setText(2, valB);
        const bool isDiff = (valA != valB);
        if (isDiff) {
            ++diffCount_;
            QFont bold = item->font(0);
            bold.setBold(true);
            for (int c = 0; c < 3; ++c) {
                item->setBackground(c, diffBg);
                item->setFont(c, bold);
            }
        }
    };

    addRow(i18n::tr("图像尺寸"), formatDimensions(left), formatDimensions(right));
    addRow(i18n::tr("文件大小"), formatSize(left), formatSize(right));
    addRow(i18n::tr("图像格式"), dashIfEmpty(left.format), dashIfEmpty(right.format));
    if (left.pageCount > 1 || right.pageCount > 1) {
        addRow(i18n::tr("页数 / 帧数"), QString::number(left.pageCount), QString::number(right.pageCount));
    }
    addRow(i18n::tr("色深与像素格式"), formatDepth(left), formatDepth(right));
    addRow(i18n::tr("分辨率 (DPI)"), formatDpi(left), formatDpi(right));
    addRow(i18n::tr("色彩空间 / ICC"), dashIfEmpty(leftCs), dashIfEmpty(rightCs));
    addRow(i18n::tr("EXIF 方向"), dashIfEmpty(left.exifOrientation), dashIfEmpty(right.exifOrientation));
    addRow(i18n::tr("拍摄时间"), dashIfEmpty(left.exifDateTime), dashIfEmpty(right.exifDateTime));
    addRow(i18n::tr("相机型号"), dashIfEmpty(left.cameraModel), dashIfEmpty(right.cameraModel));
    addRow(i18n::tr("软件信息"), dashIfEmpty(left.exifSoftware), dashIfEmpty(right.exifSoftware));

    if (!left.valid && !right.valid) {
        summaryLabel_->setText(i18n::tr("等待比较"));
    } else if (diffCount_ == 0) {
        summaryLabel_->setText(i18n::tr("元数据一致"));
    } else {
        summaryLabel_->setText(i18n::tr("元数据差异 %1 项").arg(diffCount_));
    }
}

void ImageMetadataPanel::clearMetadata()
{
    tree_->clear();
    diffCount_ = 0;
    summaryLabel_->setText(i18n::tr("等待比较"));
}
