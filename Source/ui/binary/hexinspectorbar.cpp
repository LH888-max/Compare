#include "hexinspectorbar.h"
#include "apptheme.h"
#include "apptheme_tokens.h"
#include "hexviewwidget.h"
#include "i18n.h"

#include <QDateTime>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QStringList>
#include <QTimeZone>
#include <QToolButton>
#include <QVBoxLayout>
#include <cstring>

namespace {

struct DecodedField {
    QString value;
    bool valid = false;
};

struct DecodedInspectorFields {
    bool valid = false;
    QString offsetHeader;
    DecodedField int8;
    DecodedField int16;
    DecodedField int32;
    DecodedField int64;
    DecodedField flt;
    DecodedField ascii;
    DecodedField utf8;
    QString utf16Label;
    DecodedField utf16;
    DecodedField bits;
    DecodedField unixTime;
    DecodedField fileTime;
    DecodedField guid;
    QString plainSummary;
};

DecodedInspectorFields decodeBytesAt(HexViewWidget* view,
                                     bool isRightSide,
                                     quint64 pos,
                                     quint64 selLen,
                                     bool bigEndian)
{
    DecodedInspectorFields out;
    out.utf16Label = bigEndian ? QStringLiteral("UTF-16BE") : QStringLiteral("UTF-16LE");
    if (!view || !view->hasLoadedFile() || pos >= view->availableLogicalBytes()) {
        return out;
    }
    const QByteArray raw = view->readBytesAt(pos, 16);
    if (raw.isEmpty()) {
        return out;
    }
    out.valid = true;

    const auto readU16 = [&](const uchar* p) -> quint16 {
        return bigEndian
            ? static_cast<quint16>((quint16(p[0]) << 8) | p[1])
            : static_cast<quint16>((quint16(p[1]) << 8) | p[0]);
    };
    const auto readU32 = [&](const uchar* p) -> quint32 {
        return bigEndian
            ? ((quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3])
            : ((quint32(p[3]) << 24) | (quint32(p[2]) << 16) | (quint32(p[1]) << 8) | p[0]);
    };
    const auto readU64 = [&](const uchar* p) -> quint64 {
        quint64 v = 0;
        if (bigEndian) {
            for (int i = 0; i < 8; ++i) v = (v << 8) | p[i];
        } else {
            for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
        }
        return v;
    };

    const uchar* p = reinterpret_cast<const uchar*>(raw.constData());
    const qint8 i8 = static_cast<qint8>(p[0]);
    const quint8 u8 = p[0];

    out.offsetHeader = QStringLiteral("%1 0x%2%3")
                           .arg(isRightSide ? QStringLiteral("B") : QStringLiteral("A"),
                                view->offsetText(pos),
                                selLen > 1 ? i18n::tr(" [%1B]").arg(selLen) : QString());
    out.int8 = {QStringLiteral("%1 / %2").arg(i8).arg(u8), true};

    QString bits;
    bits.reserve(9);
    for (int bit = 7; bit >= 0; --bit) {
        bits.append(((u8 >> bit) & 1u) ? QLatin1Char('1') : QLatin1Char('0'));
        if (bit == 4) bits.append(QLatin1Char('_'));
    }
    out.bits = {bits, true};

    QStringList parts;
    parts << out.offsetHeader
          << QStringLiteral("i8:%1 u8:%2").arg(i8).arg(u8);

    if (raw.size() >= 2) {
        const quint16 u16 = readU16(p);
        out.int16 = {QStringLiteral("%1 / %2").arg(static_cast<qint16>(u16)).arg(u16), true};
        parts << QStringLiteral("i16:%1 u16:%2").arg(static_cast<qint16>(u16)).arg(u16);
    }
    if (raw.size() >= 4) {
        const quint32 u32 = readU32(p);
        float f32 = 0.0f;
        std::memcpy(&f32, &u32, sizeof(float));
        out.int32 = {QStringLiteral("%1 / %2").arg(static_cast<qint32>(u32)).arg(u32), true};
        out.flt = {QStringLiteral("%1").arg(f32, 0, 'g', 5), true};
        parts << QStringLiteral("i32:%1 u32:%2 f32:%3")
                     .arg(static_cast<qint32>(u32)).arg(u32).arg(f32, 0, 'g', 5);
        if (u32 >= 946684800u && u32 <= 4102444800u) {
            const QDateTime dt = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(u32), QTimeZone::utc());
            out.unixTime = {dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), true};
            parts << QStringLiteral("UTC:%1").arg(out.unixTime.value);
        }
    }
    if (raw.size() >= 8) {
        const quint64 u64 = readU64(p);
        double f64 = 0.0;
        std::memcpy(&f64, &u64, sizeof(double));
        out.int64 = {QStringLiteral("%1 / %2").arg(static_cast<qint64>(u64)).arg(u64), true};
        out.flt.value += QStringLiteral(" / %1").arg(f64, 0, 'g', 6);
        parts << QStringLiteral("i64:%1 u64:%2 f64:%3")
                     .arg(static_cast<qint64>(u64)).arg(u64).arg(f64, 0, 'g', 6);

        constexpr quint64 kFileTimeEpochDiff = 116444736000000000ULL;
        constexpr quint64 kMaxFileTimeUnixSecs = 7258118400ULL;
        if (u64 >= kFileTimeEpochDiff) {
            const quint64 unixSecs = (u64 - kFileTimeEpochDiff) / 10000000ULL;
            if (unixSecs <= kMaxFileTimeUnixSecs) {
                const QDateTime ft = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(unixSecs), QTimeZone::utc());
                out.fileTime = {ft.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), true};
                parts << QStringLiteral("FILETIME:%1").arg(out.fileTime.value);
            }
        }
    }
    if (raw.size() >= 16) {
        const quint32 d1 = (quint32(p[3]) << 24) | (quint32(p[2]) << 16) | (quint32(p[1]) << 8) | p[0];
        const quint16 d2 = static_cast<quint16>((quint16(p[5]) << 8) | p[4]);
        const quint16 d3 = static_cast<quint16>((quint16(p[7]) << 8) | p[6]);
        const QString guidVal = QStringLiteral("{%1-%2-%3-%4%5-%6%7%8%9%10%11}")
            .arg(d1, 8, 16, QLatin1Char('0'))
            .arg(d2, 4, 16, QLatin1Char('0'))
            .arg(d3, 4, 16, QLatin1Char('0'))
            .arg(p[8], 2, 16, QLatin1Char('0'))
            .arg(p[9], 2, 16, QLatin1Char('0'))
            .arg(p[10], 2, 16, QLatin1Char('0'))
            .arg(p[11], 2, 16, QLatin1Char('0'))
            .arg(p[12], 2, 16, QLatin1Char('0'))
            .arg(p[13], 2, 16, QLatin1Char('0'))
            .arg(p[14], 2, 16, QLatin1Char('0'))
            .arg(p[15], 2, 16, QLatin1Char('0'))
            .toUpper();
        out.guid = {guidVal, true};
        parts << (QStringLiteral("GUID:") + guidVal);
    }

    QString ascii;
    for (int i = 0; i < qMin(raw.size(), 4); ++i) {
        const uchar c = p[i];
        ascii.append((c >= 32 && c <= 126) ? QChar(c) : QLatin1Char('.'));
    }
    out.ascii = {QStringLiteral("\"%1\"").arg(ascii), true};
    parts << (QStringLiteral("ASCII:") + out.ascii.value);

    const auto formatCodePoint = [](char32_t cp) -> QString {
        const QString hex = QStringLiteral("U+%1")
            .arg(static_cast<quint32>(cp), cp > 0xFFFF ? 5 : 4, 16, QLatin1Char('0')).toUpper();
        if (cp < 0x20 || cp == 0x7F) {
            return i18n::tr("<控制>(%1)").arg(hex);
        }
        return QStringLiteral("'%1'(%2)").arg(QString::fromUcs4(&cp, 1), hex);
    };

    {
        char32_t cp = 0;
        bool valid = false;
        const uchar b0 = p[0];
        if (b0 < 0x80) {
            cp = b0;
            valid = true;
        } else if ((b0 & 0xE0) == 0xC0 && raw.size() >= 2) {
            const uchar b1 = p[1];
            if ((b1 & 0xC0) == 0x80) {
                cp = (char32_t(b0 & 0x1F) << 6) | char32_t(b1 & 0x3F);
                valid = (cp >= 0x80);
            }
        } else if ((b0 & 0xF0) == 0xE0 && raw.size() >= 3) {
            const uchar b1 = p[1], b2 = p[2];
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80) {
                cp = (char32_t(b0 & 0x0F) << 12) | (char32_t(b1 & 0x3F) << 6) | char32_t(b2 & 0x3F);
                valid = (cp >= 0x800 && !(cp >= 0xD800 && cp <= 0xDFFF));
            }
        } else if ((b0 & 0xF8) == 0xF0 && raw.size() >= 4) {
            const uchar b1 = p[1], b2 = p[2], b3 = p[3];
            if ((b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                cp = (char32_t(b0 & 0x07) << 18) | (char32_t(b1 & 0x3F) << 12)
                    | (char32_t(b2 & 0x3F) << 6) | char32_t(b3 & 0x3F);
                valid = (cp >= 0x10000 && cp <= 0x10FFFF);
            }
        }
        if (valid) {
            out.utf8 = {formatCodePoint(cp), true};
            parts << (QStringLiteral("UTF-8:") + out.utf8.value);
        } else {
            parts << (QStringLiteral("UTF-8:") + i18n::tr("无效"));
        }
    }

    if (raw.size() >= 2) {
        const quint16 u0 = readU16(p);
        bool valid16 = false;
        char32_t cp16 = 0;
        if (u0 < 0xD800 || u0 > 0xDFFF) {
            cp16 = static_cast<char32_t>(u0);
            valid16 = true;
        } else if (u0 >= 0xD800 && u0 <= 0xDBFF && raw.size() >= 4) {
            const quint16 u1 = readU16(p + 2);
            if (u1 >= 0xDC00 && u1 <= 0xDFFF) {
                cp16 = 0x10000u + ((char32_t(u0 - 0xD800u) << 10) | char32_t(u1 - 0xDC00u));
                valid16 = true;
            }
        }
        if (valid16) {
            out.utf16 = {formatCodePoint(cp16), true};
            parts << QStringLiteral("%1:%2").arg(out.utf16Label, out.utf16.value);
        } else {
            parts << QStringLiteral("%1:%2").arg(out.utf16Label, i18n::tr("无效"));
        }
    }

    parts << (QStringLiteral("Bits:") + out.bits.value);
    out.plainSummary = parts.join(QStringLiteral(" | "));
    return out;
}

QLabel* makeCellLabel(QWidget* parent, bool isHeaderName = false)
{
    auto* lbl = new QLabel(parent);
    lbl->setTextFormat(Qt::RichText);
    lbl->setWordWrap(false);
    lbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    lbl->setMinimumWidth(0);
    if (isHeaderName) {
        lbl->setProperty("role", QStringLiteral("mutedHint"));
    } else {
        lbl->setFont(apptheme::monoFont(8));
        lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    return lbl;
}

void setCellValue(QLabel* cell,
                  const DecodedField& field,
                  bool highlightDiff,
                  const QString& diffHex,
                  const QString& mutedHex)
{
    if (!cell) return;
    if (!field.valid) {
        cell->setText(QStringLiteral("<span style=\"color:%1;\">—</span>").arg(mutedHex));
        cell->setToolTip(QString());
        return;
    }
    const QString escaped = field.value.toHtmlEscaped();
    if (highlightDiff) {
        cell->setText(QStringLiteral("<span style=\"color:%1;font-weight:600;\">%2</span>").arg(diffHex, escaped));
    } else {
        cell->setText(escaped);
    }
    cell->setToolTip(field.value);
}

} // namespace

HexInspectorBar::HexInspectorBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("hexDataInspector"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 6, 10, 6);
    root->setSpacing(4);

    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(8);

    auto* title = new QLabel(i18n::tr("数据解析"), this);
    title->setProperty("paneHeader", true);

    endianButton_ = new QToolButton(this);
    endianButton_->setObjectName(QStringLiteral("hexInspectorEndianButton"));
    endianButton_->setProperty("compactAction", true);
    endianButton_->setText(QStringLiteral("LE"));
    endianButton_->setToolTip(i18n::tr("切换小端 (LE) / 大端 (BE) 字节序"));
    endianButton_->setAutoRaise(true);
    connect(endianButton_, &QToolButton::clicked, this, [this]() {
        bigEndian_ = !bigEndian_;
        endianButton_->setText(bigEndian_ ? QStringLiteral("BE") : QStringLiteral("LE"));
        if (lastSource_) {
            updateFromView(lastSource_, lastRightSide_);
        }
    });

    moreTypesButton_ = new QToolButton(this);
    moreTypesButton_->setObjectName(QStringLiteral("hexInspectorMoreTypesButton"));
    moreTypesButton_->setProperty("compactAction", true);
    moreTypesButton_->setCheckable(true);
    moreTypesButton_->setChecked(false);
    moreTypesButton_->setAutoRaise(true);
    moreTypesButton_->setText(i18n::tr("更多类型"));
    moreTypesButton_->setToolTip(i18n::tr("展开或收起 FILETIME 与 GUID 解析"));
    connect(moreTypesButton_, &QToolButton::toggled, this, [this]() {
        updateExtendedVisibility();
    });

    leftRowLabel_ = new QLabel(i18n::tr("A —"), this);
    leftRowLabel_->setObjectName(QStringLiteral("hexInspectorLeftRow"));
    leftRowLabel_->setFont(apptheme::monoFont(8));
    leftRowLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    leftRowLabel_->setProperty("role", QStringLiteral("mutedHint"));

    rightRowLabel_ = new QLabel(i18n::tr("B —"), this);
    rightRowLabel_->setObjectName(QStringLiteral("hexInspectorRightRow"));
    rightRowLabel_->setFont(apptheme::monoFont(8));
    rightRowLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightRowLabel_->setProperty("role", QStringLiteral("mutedHint"));
    rightRowLabel_->setVisible(false);

    diffBadge_ = new QLabel(this);
    diffBadge_->setObjectName(QStringLiteral("hexInspectorDiffBadge"));
    diffBadge_->setProperty("role", QStringLiteral("mutedHint"));

    closeButton_ = new QToolButton(this);
    closeButton_->setObjectName(QStringLiteral("hexInspectorCloseButton"));
    closeButton_->setAutoRaise(true);
    closeButton_->setProperty("compactAction", true);
    closeButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    closeButton_->setIconSize(QSize(12, 12));
    closeButton_->setToolTip(i18n::tr("隐藏数据解析面板"));
    closeButton_->setAccessibleName(i18n::tr("隐藏数据解析面板"));

    topRow->addWidget(title);
    topRow->addWidget(endianButton_);
    topRow->addWidget(moreTypesButton_);
    topRow->addSpacing(6);
    topRow->addWidget(leftRowLabel_);
    topRow->addWidget(rightRowLabel_);
    topRow->addSpacing(6);
    topRow->addWidget(diffBadge_);
    topRow->addStretch(1);
    topRow->addWidget(closeButton_);
    root->addLayout(topRow);

    auto* grid = new QGridLayout();
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(2);

    const QStringList leftHeaders = {
        QStringLiteral("Int8 / u8"),
        QStringLiteral("Int16 / u16"),
        QStringLiteral("Int32 / u32"),
        QStringLiteral("Int64 / u64"),
        QStringLiteral("Float / Double")
    };
    const QStringList rightHeaders = {
        QStringLiteral("ASCII"),
        QStringLiteral("UTF-8"),
        QStringLiteral("UTF-16LE"),
        QStringLiteral("Bits"),
        QStringLiteral("Unix UTC")
    };

    // Column headers for both halves
    const auto addColHead = [&](int col, const QString& text) {
        auto* h = new QLabel(text, this);
        h->setProperty("role", QStringLiteral("mutedHint"));
        grid->addWidget(h, 0, col);
    };
    addColHead(0, i18n::tr("类型"));
    addColHead(1, i18n::tr("左侧 A"));
    addColHead(2, i18n::tr("右侧 B"));
    addColHead(3, i18n::tr("类型"));
    addColHead(4, i18n::tr("左侧 A"));
    addColHead(5, i18n::tr("右侧 B"));

    coreRows_.resize(10);
    for (int i = 0; i < 5; ++i) {
        const int r = i + 1;
        coreRows_[i].nameLabel = makeCellLabel(this, true);
        coreRows_[i].nameLabel->setText(leftHeaders.at(i));
        coreRows_[i].leftValue = makeCellLabel(this);
        coreRows_[i].rightValue = makeCellLabel(this);
        grid->addWidget(coreRows_[i].nameLabel, r, 0);
        grid->addWidget(coreRows_[i].leftValue, r, 1);
        grid->addWidget(coreRows_[i].rightValue, r, 2);

        const int j = i + 5;
        coreRows_[j].nameLabel = makeCellLabel(this, true);
        coreRows_[j].nameLabel->setText(rightHeaders.at(i));
        coreRows_[j].leftValue = makeCellLabel(this);
        coreRows_[j].rightValue = makeCellLabel(this);
        grid->addWidget(coreRows_[j].nameLabel, r, 3);
        grid->addWidget(coreRows_[j].leftValue, r, 4);
        grid->addWidget(coreRows_[j].rightValue, r, 5);
    }
    grid->setColumnStretch(0, 0);
    grid->setColumnStretch(1, 2);
    grid->setColumnStretch(2, 2);
    grid->setColumnStretch(3, 0);
    grid->setColumnStretch(4, 2);
    grid->setColumnStretch(5, 2);
    root->addLayout(grid);

    extendedContainer_ = new QWidget(this);
    extendedContainer_->setObjectName(QStringLiteral("hexInspectorExtendedRows"));
    auto* extGrid = new QGridLayout(extendedContainer_);
    extGrid->setContentsMargins(0, 2, 0, 0);
    extGrid->setHorizontalSpacing(10);
    extGrid->setVerticalSpacing(2);
    const QStringList extNames = {QStringLiteral("FILETIME"), QStringLiteral("GUID")};
    extendedRows_.resize(2);
    for (int i = 0; i < 2; ++i) {
        extendedRows_[i].nameLabel = makeCellLabel(extendedContainer_, true);
        extendedRows_[i].nameLabel->setText(extNames.at(i));
        extendedRows_[i].leftValue = makeCellLabel(extendedContainer_);
        extendedRows_[i].rightValue = makeCellLabel(extendedContainer_);
        extGrid->addWidget(extendedRows_[i].nameLabel, i, 0);
        extGrid->addWidget(extendedRows_[i].leftValue, i, 1);
        extGrid->addWidget(extendedRows_[i].rightValue, i, 2);
    }
    extGrid->setColumnStretch(0, 0);
    extGrid->setColumnStretch(1, 1);
    extGrid->setColumnStretch(2, 1);
    extendedContainer_->setVisible(false);
    root->addWidget(extendedContainer_);

    reset();
}

void HexInspectorBar::bindViews(HexViewWidget* leftView, HexViewWidget* rightView)
{
    leftView_ = leftView;
    rightView_ = rightView;
}

void HexInspectorBar::setOffsetMapper(OffsetMapper mapper)
{
    offsetMapper_ = std::move(mapper);
}

void HexInspectorBar::updateExtendedVisibility()
{
    if (extendedContainer_ && moreTypesButton_) {
        extendedContainer_->setVisible(moreTypesButton_->isChecked());
    }
}

void HexInspectorBar::reset()
{
    lastSource_.clear();
    differingFieldCount_ = 0;
    setProperty("inspectorDiffFieldCount", 0);
    diffBadge_->setText(i18n::tr("选择任意字节查看解析"));
    leftRowLabel_->setText(i18n::tr("A —"));
    leftRowLabel_->setToolTip(QString());
    rightRowLabel_->setText(i18n::tr("B —"));
    rightRowLabel_->setToolTip(QString());
    rightRowLabel_->setVisible(false);

    const apptheme::Tokens tk = apptheme::tokens(apptheme::isAppDarkPalette());
    const QString mutedHex = tk.textMuted.name();
    const DecodedField empty;
    for (const FieldRow& row : coreRows_) {
        setCellValue(row.leftValue, empty, false, QString(), mutedHex);
        setCellValue(row.rightValue, empty, false, QString(), mutedHex);
    }
    for (const FieldRow& row : extendedRows_) {
        setCellValue(row.leftValue, empty, false, QString(), mutedHex);
        setCellValue(row.rightValue, empty, false, QString(), mutedHex);
    }
}

void HexInspectorBar::applyPreferences()
{
    const QFont mono = apptheme::monoFont(8);
    leftRowLabel_->setFont(mono);
    rightRowLabel_->setFont(mono);
    for (const FieldRow& row : coreRows_) {
        if (row.leftValue) row.leftValue->setFont(mono);
        if (row.rightValue) row.rightValue->setFont(mono);
    }
    for (const FieldRow& row : extendedRows_) {
        if (row.leftValue) row.leftValue->setFont(mono);
        if (row.rightValue) row.rightValue->setFont(mono);
    }
    if (lastSource_) {
        updateFromView(lastSource_, lastRightSide_);
    } else {
        reset();
    }
}

void HexInspectorBar::changeEvent(QEvent* event)
{
    QFrame::changeEvent(event);
    if (event && event->type() == QEvent::PaletteChange) {
        if (lastSource_) updateFromView(lastSource_, lastRightSide_);
        else reset();
    }
}

void HexInspectorBar::updateFromView(HexViewWidget* source, bool isRightSide)
{
    lastSource_ = source;
    lastRightSide_ = isRightSide;
    if (!source || !source->hasSelection()) {
        reset();
        return;
    }

    const quint64 pos = source->selectionStart();
    const quint64 selLen = source->selectionLength();

    HexViewWidget* leftV = leftView_ ? leftView_.data() : (!isRightSide ? source : nullptr);
    HexViewWidget* rightV = rightView_ ? rightView_.data() : (isRightSide ? source : nullptr);

    quint64 leftPos = pos;
    quint64 rightPos = pos;
    if (offsetMapper_) {
        if (isRightSide) {
            leftPos = offsetMapper_(true, pos);
        } else {
            rightPos = offsetMapper_(false, pos);
        }
    } else if (leftV && rightV) {
        if (isRightSide && leftV->hasSelection()) leftPos = leftV->selectionStart();
        if (!isRightSide && rightV->hasSelection()) rightPos = rightV->selectionStart();
    }

    const DecodedInspectorFields leftF = decodeBytesAt(leftV, false, leftPos, !isRightSide ? selLen : 1, bigEndian_);
    const DecodedInspectorFields rightF = decodeBytesAt(rightV, true, rightPos, isRightSide ? selLen : 1, bigEndian_);
    const DecodedInspectorFields& activeF = isRightSide ? rightF : leftF;

    if (!activeF.valid) {
        reset();
        diffBadge_->setText(i18n::tr("当前位置无可读字节"));
        return;
    }

    const bool dark = apptheme::isAppDarkPalette();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QString diffHex = tk.dangerText.name();
    const QString mutedHex = tk.textMuted.name();
    const bool compareBoth = leftF.valid && rightF.valid;

    coreRows_[7].nameLabel->setText(activeF.utf16Label);

    int diffCount = 0;
    auto bindPair = [&](const FieldRow& row, const DecodedField& a, const DecodedField& b) {
        const bool bothInvalid = !a.valid && !b.valid;
        const bool isDiff = compareBoth && !bothInvalid && (a.valid != b.valid || a.value != b.value);
        if (isDiff) {
            ++diffCount;
        }
        setCellValue(row.leftValue, a, isDiff && a.valid, diffHex, mutedHex);
        setCellValue(row.rightValue, b, isDiff && b.valid, diffHex, mutedHex);
    };

    bindPair(coreRows_[0], leftF.int8, rightF.int8);
    bindPair(coreRows_[1], leftF.int16, rightF.int16);
    bindPair(coreRows_[2], leftF.int32, rightF.int32);
    bindPair(coreRows_[3], leftF.int64, rightF.int64);
    bindPair(coreRows_[4], leftF.flt, rightF.flt);
    bindPair(coreRows_[5], leftF.ascii, rightF.ascii);
    bindPair(coreRows_[6], leftF.utf8, rightF.utf8);
    bindPair(coreRows_[7], leftF.utf16, rightF.utf16);
    bindPair(coreRows_[8], leftF.bits, rightF.bits);
    bindPair(coreRows_[9], leftF.unixTime, rightF.unixTime);
    bindPair(extendedRows_[0], leftF.fileTime, rightF.fileTime);
    bindPair(extendedRows_[1], leftF.guid, rightF.guid);

    differingFieldCount_ = compareBoth ? diffCount : 0;
    setProperty("inspectorDiffFieldCount", differingFieldCount_);

    if (compareBoth) {
        leftRowLabel_->setText(leftF.offsetHeader);
        leftRowLabel_->setToolTip(leftF.plainSummary);
        rightRowLabel_->setText(rightF.offsetHeader);
        rightRowLabel_->setToolTip(rightF.plainSummary);
        rightRowLabel_->setVisible(true);
        diffBadge_->setText(differingFieldCount_ > 0
            ? i18n::tr("差异 %1 项").arg(differingFieldCount_)
            : i18n::tr("完全一致"));
    } else {
        leftRowLabel_->setText(activeF.offsetHeader);
        leftRowLabel_->setToolTip(activeF.plainSummary);
        rightRowLabel_->setVisible(false);
        diffBadge_->setText(i18n::tr("单侧视图"));
    }
}
