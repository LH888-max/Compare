#include "hexinspectorbar.h"
#include "apptheme_tokens.h"
#include "hexviewwidget.h"
#include "i18n.h"

#include <QDateTime>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QStringList>
#include <QTimeZone>
#include <QToolButton>
#include <QVBoxLayout>
#include <cstring>

namespace {

struct DecodedInspectorFields {
    bool valid = false;
    QString offsetHeader;
    QString int8Text;
    QString int16Text;
    QString int32Text;
    QString int64Text;
    QString floatText;
    QString asciiText;
    QString utf8Text;
    QString utf16Label;
    QString utf16Text;
    QString unixTimeText;
    QString fileTimeText;
    QString guidText;
    QString bitsText;
    QString plainSummary;
};

DecodedInspectorFields decodeBytesAt(HexViewWidget* view,
                                     bool isRightSide,
                                     quint64 pos,
                                     quint64 selLen,
                                     bool bigEndian)
{
    DecodedInspectorFields out;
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
    out.int8Text = QStringLiteral("i8:%1 u8:%2").arg(i8).arg(u8);

    QString bits;
    bits.reserve(9);
    for (int bit = 7; bit >= 0; --bit) {
        bits.append(((u8 >> bit) & 1u) ? QLatin1Char('1') : QLatin1Char('0'));
        if (bit == 4) bits.append(QLatin1Char('_'));
    }
    out.bitsText = QStringLiteral("Bits:%1").arg(bits);

    QStringList parts;
    parts << out.offsetHeader << out.int8Text;

    if (raw.size() >= 2) {
        const quint16 u16 = readU16(p);
        out.int16Text = QStringLiteral("i16:%1 u16:%2").arg(static_cast<qint16>(u16)).arg(u16);
        parts << out.int16Text;
    }
    if (raw.size() >= 4) {
        const quint32 u32 = readU32(p);
        float f32 = 0.0f;
        std::memcpy(&f32, &u32, sizeof(float));
        out.int32Text = QStringLiteral("i32:%1 u32:%2").arg(static_cast<qint32>(u32)).arg(u32);
        out.floatText = QStringLiteral("f32:%1").arg(f32, 0, 'g', 5);
        parts << QStringLiteral("i32:%1 u32:%2 f32:%3")
                     .arg(static_cast<qint32>(u32)).arg(u32).arg(f32, 0, 'g', 5);
        if (u32 >= 946684800u && u32 <= 4102444800u) { // 2000-01-01 .. 2100-01-01 UTC
            const QDateTime dt = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(u32), QTimeZone::utc());
            out.unixTimeText = QStringLiteral("UTC:%1").arg(dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
        } else {
            out.unixTimeText = QStringLiteral("UTC:—");
        }
    }
    if (raw.size() >= 8) {
        const quint64 u64 = readU64(p);
        double f64 = 0.0;
        std::memcpy(&f64, &u64, sizeof(double));
        out.int64Text = QStringLiteral("i64:%1 u64:%2").arg(static_cast<qint64>(u64)).arg(u64);
        if (!out.floatText.isEmpty()) out.floatText += QStringLiteral(" ");
        out.floatText += QStringLiteral("f64:%1").arg(f64, 0, 'g', 6);
        parts << QStringLiteral("i64:%1 u64:%2 f64:%3")
                     .arg(static_cast<qint64>(u64)).arg(u64).arg(f64, 0, 'g', 6);

        // Windows FILETIME (100-ns intervals since 1601-01-01 UTC)
        constexpr quint64 kFileTimeEpochDiff = 116444736000000000ULL;
        constexpr quint64 kMaxFileTimeUnixSecs = 7258118400ULL; // 2200-01-01 UTC
        if (u64 >= kFileTimeEpochDiff) {
            const quint64 unixSecs = (u64 - kFileTimeEpochDiff) / 10000000ULL;
            if (unixSecs <= kMaxFileTimeUnixSecs) {
                const QDateTime ft = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(unixSecs), QTimeZone::utc());
                out.fileTimeText = QStringLiteral("FILETIME:%1").arg(ft.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
            } else {
                out.fileTimeText = QStringLiteral("FILETIME:—");
            }
        } else {
            out.fileTimeText = QStringLiteral("FILETIME:—");
        }
    }
    if (raw.size() >= 16) {
        // Microsoft mixed-endian GUID layout: Data1(u32 LE)-Data2(u16 LE)-Data3(u16 LE)-Data4(8B BE)
        const quint32 d1 = (quint32(p[3]) << 24) | (quint32(p[2]) << 16) | (quint32(p[1]) << 8) | p[0];
        const quint16 d2 = static_cast<quint16>((quint16(p[5]) << 8) | p[4]);
        const quint16 d3 = static_cast<quint16>((quint16(p[7]) << 8) | p[6]);
        out.guidText = QStringLiteral("GUID:{%1-%2-%3-%4%5-%6%7%8%9%10%11}")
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
        parts << out.guidText;
    }

    QString ascii;
    for (int i = 0; i < qMin(raw.size(), 4); ++i) {
        const uchar c = p[i];
        ascii.append((c >= 32 && c <= 126) ? QChar(c) : QLatin1Char('.'));
    }
    out.asciiText = QStringLiteral("ASCII:\"%1\"").arg(ascii);
    parts << out.asciiText;

    const auto formatCodePoint = [](char32_t cp) -> QString {
        const QString hex = QStringLiteral("U+%1")
            .arg(static_cast<quint32>(cp), cp > 0xFFFF ? 5 : 4, 16, QLatin1Char('0')).toUpper();
        if (cp < 0x20 || cp == 0x7F) {
            return i18n::tr("<控制>(%1)").arg(hex);
        }
        return QStringLiteral("'%1'(%2)").arg(QString::fromUcs4(&cp, 1), hex);
    };

    QString utf8Val = i18n::tr("无效");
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
        if (valid) utf8Val = formatCodePoint(cp);
    }
    out.utf8Text = QStringLiteral("UTF-8:%1").arg(utf8Val);
    parts << out.utf8Text;

    out.utf16Label = bigEndian ? QStringLiteral("UTF-16BE") : QStringLiteral("UTF-16LE");
    if (raw.size() >= 2) {
        QString utf16Val = i18n::tr("无效");
        const quint16 u0 = readU16(p);
        if (u0 < 0xD800 || u0 > 0xDFFF) {
            utf16Val = formatCodePoint(static_cast<char32_t>(u0));
        } else if (u0 >= 0xD800 && u0 <= 0xDBFF && raw.size() >= 4) {
            const quint16 u1 = readU16(p + 2);
            if (u1 >= 0xDC00 && u1 <= 0xDFFF) {
                const char32_t cp = 0x10000u + ((char32_t(u0 - 0xD800u) << 10) | char32_t(u1 - 0xDC00u));
                utf16Val = formatCodePoint(cp);
            }
        }
        out.utf16Text = QStringLiteral("%1:%2").arg(out.utf16Label, utf16Val);
        parts << out.utf16Text;
    }

    parts << out.bitsText;
    if (!out.unixTimeText.isEmpty() && !out.unixTimeText.endsWith(QStringLiteral("—"))) {
        parts << out.unixTimeText;
    }
    if (!out.fileTimeText.isEmpty() && !out.fileTimeText.endsWith(QStringLiteral("—"))) {
        parts << out.fileTimeText;
    }
    out.plainSummary = parts.join(QStringLiteral(" | "));
    return out;
}

QString formatRichRow(const DecodedInspectorFields& self,
                      const DecodedInspectorFields& peer,
                      const QString& diffColorHex,
                      const QString& mutedColorHex,
                      int* diffCountOut)
{
    if (!self.valid) {
        return QStringLiteral("<span style=\"color:%1;\">%2</span>")
            .arg(mutedColorHex, i18n::tr("当前偏移无可读字节").toHtmlEscaped());
    }
    const bool comparePeer = peer.valid;
    int diffs = 0;
    QStringList segs;
    segs << QStringLiteral("<b>%1</b>").arg(self.offsetHeader.toHtmlEscaped());

    const auto appendField = [&](const QString& a, const QString& b) {
        if (a.isEmpty()) return;
        const bool isDiff = comparePeer && !b.isEmpty() && (a != b);
        if (isDiff) {
            ++diffs;
            segs << QStringLiteral("<span style=\"color:%1;font-weight:600;\">%2</span>")
                        .arg(diffColorHex, a.toHtmlEscaped());
        } else {
            segs << a.toHtmlEscaped();
        }
    };

    appendField(self.int8Text, peer.int8Text);
    appendField(self.int16Text, peer.int16Text);
    appendField(self.int32Text, peer.int32Text);
    appendField(self.int64Text, peer.int64Text);
    appendField(self.floatText, peer.floatText);
    appendField(self.asciiText, peer.asciiText);
    appendField(self.utf8Text, peer.utf8Text);
    appendField(self.utf16Text, peer.utf16Text);
    appendField(self.unixTimeText, peer.unixTimeText);
    appendField(self.fileTimeText, peer.fileTimeText);
    appendField(self.guidText, peer.guidText);
    appendField(self.bitsText, peer.bitsText);

    if (diffCountOut) *diffCountOut = diffs;
    return segs.join(QStringLiteral(" <span style=\"color:%1;\">|</span> ").arg(mutedColorHex));
}

} // namespace

HexInspectorBar::HexInspectorBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("hexDataInspector"));
    setMinimumHeight(46);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 4, 10, 4);
    root->setSpacing(2);

    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(8);

    auto* title = new QLabel(i18n::tr("数据解析 (左右对照)"), this);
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

    diffBadge_ = new QLabel(this);
    diffBadge_->setObjectName(QStringLiteral("hexInspectorDiffBadge"));
    diffBadge_->setProperty("role", QStringLiteral("mutedHint"));

    topRow->addWidget(title);
    topRow->addWidget(endianButton_);
    topRow->addWidget(diffBadge_);
    topRow->addStretch(1);
    root->addLayout(topRow);

    leftRowLabel_ = new QLabel(
        i18n::tr("点击任意字节同屏并排查看左右 Int8/16/32/64、Float/Double、UTF-8/16、时间与位标志"), this);
    leftRowLabel_->setObjectName(QStringLiteral("hexInspectorLeftRow"));
    leftRowLabel_->setFont(apptheme::monoFont(8));
    leftRowLabel_->setTextFormat(Qt::RichText);
    leftRowLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    leftRowLabel_->setWordWrap(true);
    leftRowLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    root->addWidget(leftRowLabel_);

    rightRowLabel_ = new QLabel(this);
    rightRowLabel_->setObjectName(QStringLiteral("hexInspectorRightRow"));
    rightRowLabel_->setFont(apptheme::monoFont(8));
    rightRowLabel_->setTextFormat(Qt::RichText);
    rightRowLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightRowLabel_->setWordWrap(true);
    rightRowLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    rightRowLabel_->setVisible(false);
    root->addWidget(rightRowLabel_);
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

void HexInspectorBar::reset()
{
    lastSource_.clear();
    differingFieldCount_ = 0;
    setProperty("inspectorDiffFieldCount", 0);
    diffBadge_->clear();
    const QString hint = i18n::tr("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8/UTF-16 解析值");
    leftRowLabel_->setText(hint.toHtmlEscaped());
    leftRowLabel_->setToolTip(hint);
    rightRowLabel_->clear();
    rightRowLabel_->setToolTip(QString());
    rightRowLabel_->setVisible(false);
}

void HexInspectorBar::applyPreferences()
{
    const QFont mono = apptheme::monoFont(8);
    leftRowLabel_->setFont(mono);
    rightRowLabel_->setFont(mono);
    if (lastSource_) {
        updateFromView(lastSource_, lastRightSide_);
    }
}

void HexInspectorBar::changeEvent(QEvent* event)
{
    QFrame::changeEvent(event);
    if (event && event->type() == QEvent::PaletteChange && lastSource_) {
        updateFromView(lastSource_, lastRightSide_);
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

    const DecodedInspectorFields leftFields = decodeBytesAt(leftV, false, leftPos, !isRightSide ? selLen : 1, bigEndian_);
    const DecodedInspectorFields rightFields = decodeBytesAt(rightV, true, rightPos, isRightSide ? selLen : 1, bigEndian_);
    const DecodedInspectorFields& activeFields = isRightSide ? rightFields : leftFields;

    if (!activeFields.valid) {
        const QString msg = i18n::tr("当前位置无可读字节");
        leftRowLabel_->setText(msg.toHtmlEscaped());
        leftRowLabel_->setToolTip(msg);
        rightRowLabel_->setVisible(false);
        differingFieldCount_ = 0;
        setProperty("inspectorDiffFieldCount", 0);
        diffBadge_->clear();
        return;
    }

    const bool dark = apptheme::isAppDarkPalette();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    const QString diffColorHex = tk.dangerText.name();
    const QString mutedColorHex = tk.textSecondary.name();

    int diffCount = 0;
    const QString leftHtml = formatRichRow(leftFields, rightFields, diffColorHex, mutedColorHex, &diffCount);
    const QString rightHtml = formatRichRow(rightFields, leftFields, diffColorHex, mutedColorHex, nullptr);

    differingFieldCount_ = (leftFields.valid && rightFields.valid) ? diffCount : 0;
    setProperty("inspectorDiffFieldCount", differingFieldCount_);

    if (leftFields.valid && rightFields.valid) {
        leftRowLabel_->setText(leftHtml);
        leftRowLabel_->setToolTip(leftFields.plainSummary);
        rightRowLabel_->setText(rightHtml);
        rightRowLabel_->setToolTip(rightFields.plainSummary);
        rightRowLabel_->setVisible(true);
        if (differingFieldCount_ > 0) {
            diffBadge_->setText(i18n::tr("差异字段：%1 项（红字标出）").arg(differingFieldCount_));
        } else {
            diffBadge_->setText(i18n::tr("左右解码完全一致"));
        }
    } else {
        leftRowLabel_->setText(isRightSide ? rightHtml : leftHtml);
        leftRowLabel_->setToolTip(activeFields.plainSummary);
        rightRowLabel_->setVisible(false);
        diffBadge_->setText(i18n::tr("单侧视图"));
    }
}
