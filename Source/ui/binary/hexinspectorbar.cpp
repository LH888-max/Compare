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
    layout->setContentsMargins(8, 3, 8, 3);
    layout->setSpacing(8);

    auto* title = new QLabel(text("数据解析"), this);
    title->setStyleSheet(QStringLiteral("font-weight: 600;"));

    endianButton_ = new QToolButton(this);
    endianButton_->setObjectName(QStringLiteral("hexInspectorEndianButton"));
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
        text("点击任意字节查看 Int8/16/32/64、Float/Double 与 ASCII 解析值"), this);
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
        text("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8 解析值"));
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
            text("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8 解析值"));
        return;
    }
    const quint64 pos = source->selectionStart();
    const quint64 selLen = source->selectionLength();
    const QByteArray raw = source->readBytesAt(pos, 8);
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
    const QString fullText = parts.join(QStringLiteral(" | "));
    valuesLabel_->setText(fullText);
    valuesLabel_->setToolTip(fullText);
}
