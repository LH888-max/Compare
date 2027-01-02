#include "mediacomparepage_model.h"

#include "apptheme_tokens.h"
#include "pairedresultview.h"
#include "i18n.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QPalette>
#include <QSet>

#include <algorithm>

namespace mediacomparepage_detail {

QString friendlyTagName(const QString& rawKey)
{
    const QString k = rawKey.trimmed();
    if (k == QLatin1String("ID3v2/TIT2") || k.compare(QStringLiteral("Vorbis/TITLE"), Qt::CaseInsensitive) == 0
        || k == QStringLiteral("MP4/\u00A9nam") || k == QLatin1String("RIFF/INAM")) {
        return i18n::tr("标题");
    }
    if (k == QLatin1String("ID3v2/TPE1") || k.compare(QStringLiteral("Vorbis/ARTIST"), Qt::CaseInsensitive) == 0
        || k == QStringLiteral("MP4/\u00A9ART") || k == QLatin1String("RIFF/IART")) {
        return i18n::tr("艺术家");
    }
    if (k == QLatin1String("ID3v2/TALB") || k.compare(QStringLiteral("Vorbis/ALBUM"), Qt::CaseInsensitive) == 0
        || k == QStringLiteral("MP4/\u00A9alb") || k == QLatin1String("RIFF/IPRD")) {
        return i18n::tr("专辑");
    }
    if (k == QLatin1String("ID3v2/TPE2") || k.compare(QStringLiteral("Vorbis/ALBUMARTIST"), Qt::CaseInsensitive) == 0) {
        return i18n::tr("专辑艺术家");
    }
    if (k == QLatin1String("ID3v2/TDRC") || k == QLatin1String("ID3v2/TYER")
        || k.compare(QStringLiteral("Vorbis/DATE"), Qt::CaseInsensitive) == 0
        || k == QStringLiteral("MP4/\u00A9day") || k == QLatin1String("RIFF/ICRD")) {
        return i18n::tr("年份");
    }
    if (k == QLatin1String("ID3v2/TRCK") || k.compare(QStringLiteral("Vorbis/TRACKNUMBER"), Qt::CaseInsensitive) == 0) {
        return i18n::tr("音轨号");
    }
    if (k == QLatin1String("ID3v2/TPOS") || k.compare(QStringLiteral("Vorbis/DISCNUMBER"), Qt::CaseInsensitive) == 0) {
        return i18n::tr("光盘号");
    }
    if (k == QLatin1String("ID3v2/TCON") || k.compare(QStringLiteral("Vorbis/GENRE"), Qt::CaseInsensitive) == 0
        || k == QStringLiteral("MP4/\u00A9gen")) {
        return i18n::tr("流派");
    }
    if (k == QLatin1String("ID3v2/TCOM") || k.compare(QStringLiteral("Vorbis/COMPOSER"), Qt::CaseInsensitive) == 0) {
        return i18n::tr("作曲家");
    }
    if (k == QLatin1String("ID3v2/COMM") || k.compare(QStringLiteral("Vorbis/COMMENT"), Qt::CaseInsensitive) == 0
        || k == QLatin1String("RIFF/ICMT")) {
        return i18n::tr("备注");
    }
    if (k == QLatin1String("ID3v2/TSSE") || k == QLatin1String("FLAC/Vendor") || k == QLatin1String("Vorbis/Vendor")) {
        return i18n::tr("编码器");
    }
    if (k == QLatin1String("ID3v2/APIC")) return i18n::tr("内嵌封面");
    if (k == QLatin1String("ID3v1/Title")) return i18n::tr("标题 (ID3v1)");
    if (k == QLatin1String("ID3v1/Artist")) return i18n::tr("艺术家 (ID3v1)");
    if (k == QLatin1String("ID3v1/Album")) return i18n::tr("专辑 (ID3v1)");
    if (k == QLatin1String("ID3v1/Year")) return i18n::tr("年份 (ID3v1)");
    if (k == QLatin1String("ID3v1/Comment")) return i18n::tr("备注 (ID3v1)");
    if (k == QLatin1String("ID3v1/Genre")) return i18n::tr("流派 (ID3v1)");
    return k;
}

} // namespace mediacomparepage_detail

MediaResultModel::MediaResultModel(QObject* parent)
    : QAbstractTableModel(parent),
      result_(nullptr),
      sortColumn_(0),
      sortOrder_(Qt::AscendingOrder)
{
}

int MediaResultModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : fields_.size();
}

int MediaResultModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : 4;
}

bool MediaResultModel::valuesEqual(const QString& left, const QString& right) const
{
    const QString a = ignoreTrimWhitespace_ ? left.trimmed() : left;
    const QString b = ignoreTrimWhitespace_ ? right.trimmed() : right;
    return QString::compare(a, b, ignoreCase_ ? Qt::CaseInsensitive : Qt::CaseSensitive) == 0;
}

int MediaResultModel::differenceCount() const
{
    if (!result_) return 0;
    int count = 0;
    for (const QString& field : fields_) {
        const bool hasLeft = result_->left.fields.contains(field);
        const bool hasRight = result_->right.fields.contains(field);
        if (!hasLeft || !hasRight
            || !valuesEqual(result_->left.fields.value(field), result_->right.fields.value(field))) {
            ++count;
        }
    }
    return count;
}

QVariant MediaResultModel::data(const QModelIndex& index, int role) const
{
    if (!result_ || !index.isValid() || index.row() < 0
        || index.row() >= fields_.size() || index.column() < 0
        || index.column() >= 4) {
        return QVariant();
    }
    const QString& field = fields_.at(index.row());
    const bool hasLeft = result_->left.fields.contains(field);
    const bool hasRight = result_->right.fields.contains(field);
    const QString leftValue = result_->left.fields.value(field);
    const QString rightValue = result_->right.fields.value(field);
    const bool equal = hasLeft && hasRight && valuesEqual(leftValue, rightValue);
    if (role == PairedResultView::OverviewColorRole) {
        if (equal) return QVariant();
        const bool dark = apptheme::isAppDarkPalette();
        if (hasLeft && !hasRight) return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark).darker(dark ? 65 : 135);
        if (!hasLeft && hasRight) return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark).darker(dark ? 65 : 135);
        return apptheme::diffColor(apptheme::DiffColorRole::Different, dark).darker(dark ? 65 : 135);
    }
    if (role == Qt::BackgroundRole) {
        if (equal) return QVariant();
        const bool dark = apptheme::isAppDarkPalette();
        if ((index.column() == 1 && !hasLeft) || (index.column() == 2 && !hasRight)) {
            return apptheme::missingHatchBrush(dark);
        }
        if (hasLeft && !hasRight) {
            return apptheme::diffColor(apptheme::DiffColorRole::LeftOnly, dark);
        }
        if (!hasLeft && hasRight) {
            return apptheme::diffColor(apptheme::DiffColorRole::RightOnly, dark);
        }
        return apptheme::diffColor(apptheme::DiffColorRole::Different, dark);
    }
    if (role == Qt::UserRole + 1) {
        return !equal;
    }
    if (role == Qt::UserRole) {
        return field;
    }
    if (role == Qt::ToolTipRole) {
        if (index.column() == 0) {
            const QString friendly = mediacomparepage_detail::friendlyTagName(field);
            return (friendly != field)
                ? i18n::tr("%1（原始标签键：%2）").arg(friendly, field)
                : field;
        }
        if (index.column() <= 2) {
            return displayValue(field, index.column());
        }
    }
    if (role != Qt::DisplayRole) {
        return QVariant();
    }
    return displayValue(field, index.column());
}

QVariant MediaResultModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return QVariant();
    }
    static const char* headers[] = {i18n::trNoop("标签"), i18n::trNoop("值"), i18n::trNoop("值"), i18n::trNoop("状态")};
    return section >= 0 && section < 4 ? i18n::tr(headers[section]) : QVariant();
}

void MediaResultModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= 4) {
        return;
    }
    beginResetModel();
    sortColumn_ = column;
    sortOrder_ = order;
    sortFields();
    endResetModel();
}

void MediaResultModel::refresh(const mediacompare::MediaCompareResult* result,
                               bool differencesOnly,
                               const QString& filterText,
                               bool ignoreCase,
                               bool ignoreTrimWhitespace)
{
    beginResetModel();
    result_ = result && result->ok ? result : nullptr;
    ignoreCase_ = ignoreCase;
    ignoreTrimWhitespace_ = ignoreTrimWhitespace;
    fields_.clear();
    if (result_) {
        QSet<QString> fieldSet;
        for (auto it = result_->left.fields.constBegin();
             it != result_->left.fields.constEnd(); ++it) {
            fieldSet.insert(it.key());
        }
        for (auto it = result_->right.fields.constBegin();
             it != result_->right.fields.constEnd(); ++it) {
            fieldSet.insert(it.key());
        }
        fields_ = fieldSet.values();
        fields_.sort(Qt::CaseInsensitive);
        if (differencesOnly) {
            for (int i = fields_.size() - 1; i >= 0; --i) {
                const QString& field = fields_.at(i);
                const bool hasLeft = result_->left.fields.contains(field);
                const bool hasRight = result_->right.fields.contains(field);
                if (hasLeft == hasRight
                    && (!hasLeft || valuesEqual(result_->left.fields.value(field),
                                                result_->right.fields.value(field)))) {
                    fields_.removeAt(i);
                }
            }
        }
        const QString needle = filterText.trimmed();
        if (!needle.isEmpty()) {
            for (int i = fields_.size() - 1; i >= 0; --i) {
                const QString& field = fields_.at(i);
                const QString friendly = mediacomparepage_detail::friendlyTagName(field);
                const QString lv = result_->left.fields.value(field);
                const QString rv = result_->right.fields.value(field);
                if (!field.contains(needle, Qt::CaseInsensitive)
                    && !friendly.contains(needle, Qt::CaseInsensitive)
                    && !lv.contains(needle, Qt::CaseInsensitive)
                    && !rv.contains(needle, Qt::CaseInsensitive)) {
                    fields_.removeAt(i);
                }
            }
        }
        sortFields();
    }
    endResetModel();
}

QVariant MediaResultModel::displayValue(const QString& field, int column) const
{
    const bool hasLeft = result_->left.fields.contains(field);
    const bool hasRight = result_->right.fields.contains(field);
    const QString leftValue = result_->left.fields.value(field);
    const QString rightValue = result_->right.fields.value(field);
    const bool equal = hasLeft && hasRight && valuesEqual(leftValue, rightValue);
    switch (column) {
    case 0: return mediacomparepage_detail::friendlyTagName(field);
    case 1: return !hasLeft ? QString() : leftValue.isEmpty() ? i18n::tr("(空)") : leftValue;
    case 2: return !hasRight ? QString() : rightValue.isEmpty() ? i18n::tr("(空)") : rightValue;
    case 3: return equal ? i18n::tr("相同") : i18n::tr("不同");
    default: return QVariant();
    }
}

void MediaResultModel::sortFields()
{
    const int column = sortColumn_;
    const Qt::SortOrder order = sortOrder_;
    std::stable_sort(fields_.begin(), fields_.end(),
                     [this, column, order](const QString& left,
                                           const QString& right) {
        const int comparison = QString::localeAwareCompare(
            displayValue(left, column).toString(),
            displayValue(right, column).toString());
        return order == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
    });
}
