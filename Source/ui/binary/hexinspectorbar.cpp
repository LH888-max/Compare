#include "hexinspectorbar.h"
#include "apptheme.h"
#include "hexviewwidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QStringList>
#include <QToolButton>
#include <cstring>

namespace {
inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}
} // namespace

HexInspectorBar::HexInspectorBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("hexDataInspector"));
    setMinimumHeight(28);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 4, 10, 4);
    layout->setSpacing(8);

    auto* title = new QLabel(text("数据解析"), this);
    title->setProperty("paneHeader", true);

    endianButton_ = new QToolButton(this);
    endianButton_->setObjectName(QStringLiteral("hexInspectorEndianButton"));
    endianButton_->setProperty("compactAction", true);
    endianButton_->setText(QStringLiteral("LE"));
    endianButton_->setToolTip(text("切换小端 (LE) / 大端 (BE) 字节序"));
    endianButton_->setAutoRaise(true);
    connect(endianButton_, &QToolButton::clicked, this, [this]() {
        bigEndian_ = !bigEndian_;
        endianButton_->setText(bigEndian_ ? QStringLiteral("BE") : QStringLiteral("LE"));
        if (lastSource_) {
            updateFromView(lastSource_, lastRightSide_);
        }
    });

    valuesLabel_ = new QLabel(
        text("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8/UTF-16 解析值"), this);
    valuesLabel_->setObjectName(QStringLiteral("hexInspectorValues"));
    valuesLabel_->setFont(apptheme::monoFont(8));
    valuesLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    valuesLabel_->setWordWrap(true);
    valuesLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);

    layout->addWidget(title);
    layout->addWidget(endianButton_);
    layout->addWidget(valuesLabel_, 1);
}

void HexInspectorBar::reset()
{
    lastSource_.clear();
    valuesLabel_->setText(
        text("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8/UTF-16 解析值"));
}

void HexInspectorBar::applyPreferences()
{
    valuesLabel_->setFont(apptheme::monoFont(8));
}

void HexInspectorBar::updateFromView(HexViewWidget* source, bool isRightSide)
{
    lastSource_ = source;
    lastRightSide_ = isRightSide;
    if (!source || !source->hasSelection()) {
        valuesLabel_->setText(
            text("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8/UTF-16 解析值"));
        return;
    }
    const quint64 pos = source->selectionStart();
    const quint64 selLen = source->selectionLength();
    const QByteArray raw = source->readBytesAt(pos, 16);
    if (raw.isEmpty()) {
        valuesLabel_->setText(text("当前位置无可读字节"));
        return;
    }

    const auto readU16 = [&](const uchar* p) -> quint16 {
        return bigEndian_
            ? static_cast<quint16>((quint16(p[0]) << 8) | p[1])
            : static_cast<quint16>((quint16(p[1]) << 8) | p[0]);
    };
    const auto readU32 = [&](const uchar* p) -> quint32 {
        return bigEndian_
            ? ((quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3])
            : ((quint32(p[3]) << 24) | (quint32(p[2]) << 16) | (quint32(p[1]) << 8) | p[0]);
    };
    const auto readU64 = [&](const uchar* p) -> quint64 {
        quint64 v = 0;
        if (bigEndian_) {
            for (int i = 0; i < 8; ++i) v = (v << 8) | p[i];
        } else {
            for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
        }
        return v;
    };

    const uchar* p = reinterpret_cast<const uchar*>(raw.constData());
    const qint8 i8 = static_cast<qint8>(p[0]);
    const quint8 u8 = p[0];
    QStringList parts;
    parts << QStringLiteral("%1 0x%2%3")
                 .arg(isRightSide ? QStringLiteral("B") : QStringLiteral("A"),
                      source->offsetText(pos),
                      selLen > 1 ? text(" [%1B]").arg(selLen) : QString());
    parts << QStringLiteral("i8:%1 u8:%2").arg(i8).arg(u8);
    if (raw.size() >= 2) {
        const quint16 u16 = readU16(p);
        parts << QStringLiteral("i16:%1 u16:%2").arg(static_cast<qint16>(u16)).arg(u16);
    }
    if (raw.size() >= 4) {
        const quint32 u32 = readU32(p);
        float f32 = 0.0f;
        std::memcpy(&f32, &u32, sizeof(float));
        parts << QStringLiteral("i32:%1 u32:%2 f32:%3")
                     .arg(static_cast<qint32>(u32)).arg(u32).arg(f32, 0, 'g', 5);
    }
    if (raw.size() >= 8) {
        const quint64 u64 = readU64(p);
        double f64 = 0.0;
        std::memcpy(&f64, &u64, sizeof(double));
        parts << QStringLiteral("i64:%1 f64:%2")
                     .arg(static_cast<qint64>(u64)).arg(f64, 0, 'g', 6);
    }
    QString ascii;
    for (int i = 0; i < qMin(raw.size(), 4); ++i) {
        const uchar c = p[i];
        ascii.append((c >= 32 && c <= 126) ? QChar(c) : QLatin1Char('.'));
    }
    parts << QStringLiteral("ASCII:\"%1\"").arg(ascii);

    const auto formatCodePoint = [](char32_t cp) -> QString {
        const QString hex = QStringLiteral("U+%1")
            .arg(static_cast<quint32>(cp), cp > 0xFFFF ? 5 : 4, 16, QLatin1Char('0')).toUpper();
        if (cp < 0x20 || cp == 0x7F) {
            return QStringLiteral("<控制>(%1)").arg(hex);
        }
        return QStringLiteral("'%1'(%2)").arg(QString::fromUcs4(&cp, 1), hex);
    };

    // Strict RFC 3629 UTF-8 decode at current byte
    QString utf8Text = text("无效");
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
        if (valid) utf8Text = formatCodePoint(cp);
    }
    parts << QStringLiteral("UTF-8:%1").arg(utf8Text);

    // UTF-16LE / UTF-16BE decode respecting endian toggle
    if (raw.size() >= 2) {
        QString utf16Text = text("无效");
        const quint16 u0 = readU16(p);
        if (u0 < 0xD800 || u0 > 0xDFFF) {
            utf16Text = formatCodePoint(static_cast<char32_t>(u0));
        } else if (u0 >= 0xD800 && u0 <= 0xDBFF && raw.size() >= 4) {
            const quint16 u1 = readU16(p + 2);
            if (u1 >= 0xDC00 && u1 <= 0xDFFF) {
                const char32_t cp = 0x10000u + ((char32_t(u0 - 0xD800u) << 10) | char32_t(u1 - 0xDC00u));
                utf16Text = formatCodePoint(cp);
            }
        }
        parts << QStringLiteral("%1:%2")
                     .arg(bigEndian_ ? QStringLiteral("UTF-16BE") : QStringLiteral("UTF-16LE"),
                          utf16Text);
    }

    const QString fullText = parts.join(QStringLiteral(" | "));
    valuesLabel_->setText(fullText);
    valuesLabel_->setToolTip(fullText);
}
