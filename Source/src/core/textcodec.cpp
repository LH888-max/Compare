#include "textcodec.h"
#include "i18n.h"

#include <QFile>
#include <QTextCodec>

namespace textcodec {

namespace {


QString decodeUtf16(const QByteArray& bytes, bool bigEndian)
{
    const int units = bytes.size() / 2;
    QString out;
    out.resize(units);
    const unsigned char* src = reinterpret_cast<const unsigned char*>(bytes.constData());
    QChar* dst = out.data();
    for (int i = 0; i < units; ++i) {
        const quint16 hi = bigEndian ? src[i * 2] : src[i * 2 + 1];
        const quint16 lo = bigEndian ? src[i * 2 + 1] : src[i * 2];
        dst[i] = QChar(static_cast<ushort>((hi << 8) | lo));
    }
    return out;
}

QByteArray encodeUtf16(const QString& value, bool bigEndian, bool hasBom)
{
    QByteArray out;
    out.reserve((hasBom ? 2 : 0) + value.size() * 2);
    if (hasBom) {
        out.append(bigEndian ? QByteArray("\xFE\xFF", 2) : QByteArray("\xFF\xFE", 2));
    }
    const QChar* src = value.constData();
    const int count = value.size();
    for (int i = 0; i < count; ++i) {
        const ushort code = src[i].unicode();
        if (bigEndian) {
            out.append(static_cast<char>((code >> 8) & 0xFFu));
            out.append(static_cast<char>(code & 0xFFu));
        } else {
            out.append(static_cast<char>(code & 0xFFu));
            out.append(static_cast<char>((code >> 8) & 0xFFu));
        }
    }
    return out;
}

QString decodeUtf32(const QByteArray& bytes, bool bigEndian)
{
    const int count = bytes.size() / 4;
    QString out;
    out.reserve(count);
    const unsigned char* src = reinterpret_cast<const unsigned char*>(bytes.constData());
    for (int i = 0; i < count; ++i) {
        const int o = i * 4;
        const quint32 cp = bigEndian
            ? ((quint32(src[o]) << 24) | (quint32(src[o + 1]) << 16) | (quint32(src[o + 2]) << 8) | quint32(src[o + 3]))
            : (quint32(src[o]) | (quint32(src[o + 1]) << 8) | (quint32(src[o + 2]) << 16) | (quint32(src[o + 3]) << 24));
        if (cp >= 0xD800u && cp <= 0xDFFFu) {
            out.append(QChar(0xFFFD));
        } else if (cp <= 0xFFFFu) {
            out.append(QChar(static_cast<ushort>(cp)));
        } else if (cp <= 0x10FFFFu) {
            const quint32 v = cp - 0x10000u;
            out.append(QChar(static_cast<ushort>(0xD800u + (v >> 10))));
            out.append(QChar(static_cast<ushort>(0xDC00u + (v & 0x3FFu))));
        } else {
            out.append(QChar(0xFFFD));
        }
    }
    if ((bytes.size() % 4) != 0) {
        out.append(QChar(0xFFFD));
    }
    return out;
}

QByteArray encodeUtf32(const QString& value, bool bigEndian, bool hasBom)
{
    QByteArray out;
    out.reserve((hasBom ? 4 : 0) + value.size() * 4);
    if (hasBom) {
        out.append(bigEndian ? QByteArray("\x00\x00\xFE\xFF", 4) : QByteArray("\xFF\xFE\x00\x00", 4));
    }
    const QChar* src = value.constData();
    const int count = value.size();
    for (int i = 0; i < count; ++i) {
        quint32 cp = src[i].unicode();
        if (QChar::isHighSurrogate(cp) && i + 1 < count && QChar::isLowSurrogate(src[i + 1].unicode())) {
            cp = QChar::surrogateToUcs4(src[i], src[i + 1]);
            ++i;
        } else if (QChar::isSurrogate(cp)) {
            cp = 0xFFFDu;
        }
        if (bigEndian) {
            out.append(static_cast<char>((cp >> 24) & 0xFFu));
            out.append(static_cast<char>((cp >> 16) & 0xFFu));
            out.append(static_cast<char>((cp >> 8) & 0xFFu));
            out.append(static_cast<char>(cp & 0xFFu));
        } else {
            out.append(static_cast<char>(cp & 0xFFu));
            out.append(static_cast<char>((cp >> 8) & 0xFFu));
            out.append(static_cast<char>((cp >> 16) & 0xFFu));
            out.append(static_cast<char>((cp >> 24) & 0xFFu));
        }
    }
    return out;
}

QString decodeIso8859_1(const QByteArray& bytes)
{
    return QString::fromLatin1(bytes.constData(), bytes.size());
}

QByteArray encodeIso8859_1(const QString& value)
{
    QByteArray out;
    out.reserve(value.size());
    for (const QChar ch : value) {
        const ushort u = ch.unicode();
        out.append(u <= 0xFFu ? static_cast<char>(u) : '?');
    }
    return out;
}

const char* qtCodecName(Encoding enc)
{
    switch (enc) {
    case Encoding::Gb18030: return "GB18030";
    case Encoding::ShiftJis: return "Shift-JIS";
    case Encoding::Big5: return "Big5";
    case Encoding::EucKr: return "EUC-KR";
    default: return nullptr;
    }
}

bool isValidByCodec(const char* name, const QByteArray& bytes, bool allowTruncatedTail, QString* decoded = nullptr)
{
    QTextCodec* codec = QTextCodec::codecForName(name);
    if (!codec) return false;
    QTextCodec::ConverterState state;
    const QString result = codec->toUnicode(bytes.constData(), bytes.size(), &state);
    if (state.invalidChars != 0) return false;
    if (!allowTruncatedTail && state.remainingChars != 0) return false;
    if (decoded) *decoded = result;
    return true;
}

bool isValidGb18030(const QByteArray& bytes, bool allowTruncatedTail, QString* decoded = nullptr)
{
    return isValidByCodec("GB18030", bytes, allowTruncatedTail, decoded);
}

QString decodeWindows1252(const QByteArray& bytes)
{
    static constexpr ushort kCp1252High[32] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
    };
    QString out;
    out.resize(bytes.size());
    const unsigned char* src = reinterpret_cast<const unsigned char*>(bytes.constData());
    QChar* dst = out.data();
    for (int i = 0; i < bytes.size(); ++i) {
        const unsigned char b = src[i];
        dst[i] = (b >= 0x80u && b <= 0x9Fu) ? QChar(kCp1252High[b - 0x80u]) : QChar(b);
    }
    return out;
}

QByteArray encodeWindows1252(const QString& value)
{
    static constexpr ushort kCp1252High[32] = {
        0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
        0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
    };
    QByteArray out;
    out.reserve(value.size());
    for (const QChar ch : value) {
        const ushort u = ch.unicode();
        if (u < 0x80u || (u >= 0xA0u && u <= 0xFFu)) {
            out.append(static_cast<char>(u));
        } else {
            char mapped = '?';
            for (int k = 0; k < 32; ++k) {
                if (kCp1252High[k] == u) { mapped = static_cast<char>(0x80 + k); break; }
            }
            out.append(mapped);
        }
    }
    return out;
}

} // namespace

const QVector<EncodingMenuChoice>& encodingMenuChoices()
{
    static const QVector<EncodingMenuChoice> kChoices = {
        {i18n::trNoop("自动检测"), "", "Auto"},
        {"UTF-8", "utf-8", "Utf8"},
        {"UTF-8 (BOM)", "utf-8-bom", "Utf8Bom"},
        {"GB18030 / GBK", "gb18030", "Gb18030"},
        {i18n::trNoop("Shift-JIS (日文)"), "shift-jis", "ShiftJis"},
        {i18n::trNoop("Big5 (繁体中文)"), "big5", "Big5"},
        {i18n::trNoop("EUC-KR (韩文)"), "euc-kr", "EucKr"},
        {"Windows-1252", "windows-1252", "Win1252"},
        {"ISO-8859-1 (Latin-1)", "iso-8859-1", "Iso88591"},
        {"UTF-16 LE", "utf-16le", "Utf16Le"},
        {"UTF-16 BE", "utf-16be", "Utf16Be"},
        {"UTF-32 LE", "utf-32le", "Utf32Le"},
        {"UTF-32 BE", "utf-32be", "Utf32Be"},
    };
    return kChoices;
}

int codeUnitBytes(Encoding enc)
{
    if (enc == Encoding::Utf16Le || enc == Encoding::Utf16Be) return 2;
    if (enc == Encoding::Utf32Le || enc == Encoding::Utf32Be) return 4;
    return 1;
}

quint32 readWideCodeUnit(const char* bytes, Encoding enc)
{
    const auto* u = reinterpret_cast<const unsigned char*>(bytes);
    if (enc == Encoding::Utf16Le) return quint32(u[0]) | (quint32(u[1]) << 8);
    if (enc == Encoding::Utf16Be) return (quint32(u[0]) << 8) | quint32(u[1]);
    if (enc == Encoding::Utf32Le) return quint32(u[0]) | (quint32(u[1]) << 8) | (quint32(u[2]) << 16) | (quint32(u[3]) << 24);
    if (enc == Encoding::Utf32Be) return (quint32(u[0]) << 24) | (quint32(u[1]) << 16) | (quint32(u[2]) << 8) | quint32(u[3]);
    return quint32(u[0]);
}

bool canEncodeLosslessly(const QString& value, Encoding enc, QChar* firstUnrepresentable)
{
    switch (enc) {
    case Encoding::Utf8:
    case Encoding::Utf8Bom:
    case Encoding::Utf16Le:
    case Encoding::Utf16Be:
    case Encoding::Utf32Le:
    case Encoding::Utf32Be:
        return true;
    case Encoding::Iso8859_1:
        for (const QChar ch : value) {
            if (ch.unicode() > 0xFFu) {
                if (firstUnrepresentable) *firstUnrepresentable = ch;
                return false;
            }
        }
        return true;
    case Encoding::Windows1252: {
        static constexpr ushort kCp1252High[32] = {
            0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
            0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
            0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
            0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
        };
        for (const QChar ch : value) {
            const ushort u = ch.unicode();
            if (u < 0x80u || (u >= 0xA0u && u <= 0xFFu)) continue;
            bool ok = false;
            for (int k = 0; k < 32; ++k) {
                if (kCp1252High[k] == u) { ok = true; break; }
            }
            if (!ok) {
                if (firstUnrepresentable) *firstUnrepresentable = ch;
                return false;
            }
        }
        return true;
    }
    case Encoding::Gb18030:
    case Encoding::ShiftJis:
    case Encoding::Big5:
    case Encoding::EucKr: {
        const char* cname = qtCodecName(enc);
        QTextCodec* codec = cname ? QTextCodec::codecForName(cname) : nullptr;
        if (!codec) return false;
        QTextCodec::ConverterState state;
        codec->fromUnicode(value.constData(), value.size(), &state);
        if (state.invalidChars == 0) return true;
        if (firstUnrepresentable) {
            for (int i = 0; i < value.size(); ++i) {
                const QChar ch = value.at(i);
                if (ch.isHighSurrogate() && i + 1 < value.size() && value.at(i + 1).isLowSurrogate()) {
                    QTextCodec::ConverterState pairSt;
                    codec->fromUnicode(value.constData() + i, 2, &pairSt);
                    if (pairSt.invalidChars > 0) {
                        *firstUnrepresentable = QChar(0xFFFD);
                        break;
                    }
                    ++i;
                    continue;
                }
                if (!codec->canEncode(ch)) {
                    *firstUnrepresentable = ch;
                    break;
                }
            }
        }
        return false;
    }
    }
    return true;
}

QString encodingName(Encoding enc)
{
    switch (enc) {
    case Encoding::Utf8Bom: return QStringLiteral("UTF-8 BOM");
    case Encoding::Utf16Le: return QStringLiteral("UTF-16 LE");
    case Encoding::Utf16Be: return QStringLiteral("UTF-16 BE");
    case Encoding::Utf32Le: return QStringLiteral("UTF-32 LE");
    case Encoding::Utf32Be: return QStringLiteral("UTF-32 BE");
    case Encoding::Gb18030: return QStringLiteral("GB18030");
    case Encoding::ShiftJis: return QStringLiteral("Shift-JIS");
    case Encoding::Big5: return QStringLiteral("Big5");
    case Encoding::EucKr: return QStringLiteral("EUC-KR");
    case Encoding::Iso8859_1: return QStringLiteral("ISO-8859-1");
    case Encoding::Windows1252: return QStringLiteral("Windows-1252");
    case Encoding::Utf8:
    default:
        return QStringLiteral("UTF-8");
    }
}

QString encodingKey(Encoding enc)
{
    switch (enc) {
    case Encoding::Utf8Bom: return QStringLiteral("utf-8-bom");
    case Encoding::Utf16Le: return QStringLiteral("utf-16le");
    case Encoding::Utf16Be: return QStringLiteral("utf-16be");
    case Encoding::Utf32Le: return QStringLiteral("utf-32le");
    case Encoding::Utf32Be: return QStringLiteral("utf-32be");
    case Encoding::Gb18030: return QStringLiteral("gb18030");
    case Encoding::ShiftJis: return QStringLiteral("shift-jis");
    case Encoding::Big5: return QStringLiteral("big5");
    case Encoding::EucKr: return QStringLiteral("euc-kr");
    case Encoding::Iso8859_1: return QStringLiteral("iso-8859-1");
    case Encoding::Windows1252: return QStringLiteral("windows-1252");
    case Encoding::Utf8:
    default:
        return QStringLiteral("utf-8");
    }
}

bool parseEncodingName(const QString& key, Encoding* enc)
{
    const QString k = key.trimmed().toLower();
    if (k.isEmpty() || k == QLatin1String("auto")) return false;
    if (k == QLatin1String("utf-8") || k == QLatin1String("utf8")) {
        if (enc) *enc = Encoding::Utf8;
        return true;
    }
    if (k == QLatin1String("utf-8-bom") || k == QLatin1String("utf8-bom") || k == QLatin1String("utf-8 bom")) {
        if (enc) *enc = Encoding::Utf8Bom;
        return true;
    }
    if (k == QLatin1String("utf-16le") || k == QLatin1String("utf-16 le") || k == QLatin1String("utf16le")) {
        if (enc) *enc = Encoding::Utf16Le;
        return true;
    }
    if (k == QLatin1String("utf-16be") || k == QLatin1String("utf-16 be") || k == QLatin1String("utf16be")) {
        if (enc) *enc = Encoding::Utf16Be;
        return true;
    }
    if (k == QLatin1String("utf-32le") || k == QLatin1String("utf-32 le") || k == QLatin1String("utf32le")) {
        if (enc) *enc = Encoding::Utf32Le;
        return true;
    }
    if (k == QLatin1String("utf-32be") || k == QLatin1String("utf-32 be") || k == QLatin1String("utf32be")) {
        if (enc) *enc = Encoding::Utf32Be;
        return true;
    }
    if (k == QLatin1String("gb18030") || k == QLatin1String("gbk") || k == QLatin1String("gb2312")) {
        if (enc) *enc = Encoding::Gb18030;
        return true;
    }
    if (k == QLatin1String("shift-jis") || k == QLatin1String("shift_jis") || k == QLatin1String("sjis") || k == QLatin1String("cp932")) {
        if (enc) *enc = Encoding::ShiftJis;
        return true;
    }
    if (k == QLatin1String("big5") || k == QLatin1String("cp950")) {
        if (enc) *enc = Encoding::Big5;
        return true;
    }
    if (k == QLatin1String("euc-kr") || k == QLatin1String("euckr") || k == QLatin1String("cp949")) {
        if (enc) *enc = Encoding::EucKr;
        return true;
    }
    if (k == QLatin1String("iso-8859-1") || k == QLatin1String("iso8859-1") || k == QLatin1String("latin1")) {
        if (enc) *enc = Encoding::Iso8859_1;
        return true;
    }
    if (k == QLatin1String("windows-1252") || k == QLatin1String("cp1252") || k == QLatin1String("ansi")) {
        if (enc) *enc = Encoding::Windows1252;
        return true;
    }
    return false;
}

bool looksPureAscii(const QByteArray& bytes)
{
    for (char ch : bytes) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u == 0u || u >= 0x80u) return false;
    }
    return true;
}

int bomLength(const QByteArray& sample, Encoding enc)
{
    if (enc == Encoding::Utf8Bom && sample.startsWith(QByteArray("\xEF\xBB\xBF", 3))) {
        return 3;
    }
    if (enc == Encoding::Utf32Le && sample.startsWith(QByteArray("\xFF\xFE\x00\x00", 4))) {
        return 4;
    }
    if (enc == Encoding::Utf32Be && sample.startsWith(QByteArray("\x00\x00\xFE\xFF", 4))) {
        return 4;
    }
    if (enc == Encoding::Utf16Le && sample.startsWith(QByteArray("\xFF\xFE", 2))
        && !(sample.size() >= 4 && sample.at(2) == '\0' && sample.at(3) == '\0')) {
        return 2;
    }
    if (enc == Encoding::Utf16Be && sample.startsWith(QByteArray("\xFE\xFF", 2))) {
        return 2;
    }
    return 0;
}

bool isValidUtf8(const QByteArray& bytes, bool allowTruncatedTail)
{
    QTextCodec* utf8 = QTextCodec::codecForName("UTF-8");
    if (!utf8) {
        return false;
    }
    QTextCodec::ConverterState state;
    utf8->toUnicode(bytes.constData(), bytes.size(), &state);
    if (state.invalidChars != 0) {
        return false;
    }
    return allowTruncatedTail || state.remainingChars == 0;
}

bool detectEncoding(const QByteArray& sample,
                    Encoding* enc,
                    bool* hasBom,
                    bool isPrefixSample)
{
    if (hasBom) *hasBom = false;
    if (sample.isEmpty()) {
        if (enc) *enc = Encoding::Utf8;
        return true;
    }
    if (sample.startsWith(QByteArray("\xEF\xBB\xBF", 3))) {
        const QByteArray payload = sample.mid(3);
        if (!isPrefixSample && payload.contains('\0')) {
            return false;
        }
        if (!isValidUtf8(payload, isPrefixSample)) {
            return false;
        }
        if (enc) *enc = Encoding::Utf8Bom;
        if (hasBom) *hasBom = true;
        return true;
    }
    if (sample.startsWith(QByteArray("\xFF\xFE\x00\x00", 4))) {
        if (!isPrefixSample && ((sample.size() - 4) % 4) != 0) {
            return false;
        }
        if (enc) *enc = Encoding::Utf32Le;
        if (hasBom) *hasBom = true;
        return true;
    }
    if (sample.startsWith(QByteArray("\x00\x00\xFE\xFF", 4))) {
        if (!isPrefixSample && ((sample.size() - 4) % 4) != 0) {
            return false;
        }
        if (enc) *enc = Encoding::Utf32Be;
        if (hasBom) *hasBom = true;
        return true;
    }
    if (sample.startsWith(QByteArray("\xFF\xFE", 2))) {
        if (!isPrefixSample && ((sample.size() - 2) % 2) != 0) {
            return false;
        }
        if (enc) *enc = Encoding::Utf16Le;
        if (hasBom) *hasBom = true;
        return true;
    }
    if (sample.startsWith(QByteArray("\xFE\xFF", 2))) {
        if (!isPrefixSample && ((sample.size() - 2) % 2) != 0) {
            return false;
        }
        if (enc) *enc = Encoding::Utf16Be;
        if (hasBom) *hasBom = true;
        return true;
    }

    // BOM-less UTF-16 heuristic when NUL bytes appear
    if (sample.contains('\0')) {
        if (sample.size() >= 4 && (isPrefixSample || (sample.size() % 2) == 0)) {
            const int pairs = qMin(sample.size() / 2, 2048);
            int evenNuls = 0;
            int oddNuls = 0;
            for (int i = 0; i < pairs; ++i) {
                if (sample.at(i * 2) == '\0') ++evenNuls;
                if (sample.at(i * 2 + 1) == '\0') ++oddNuls;
            }
            if (oddNuls >= qMax(2, pairs / 3) && evenNuls == 0) {
                if (enc) *enc = Encoding::Utf16Le;
                return true;
            }
            if (evenNuls >= qMax(2, pairs / 3) && oddNuls == 0) {
                if (enc) *enc = Encoding::Utf16Be;
                return true;
            }
        }
        return false;
    }

    if (isValidUtf8(sample, isPrefixSample)) {
        if (enc) *enc = Encoding::Utf8;
        return true;
    }
    if (isValidGb18030(sample, isPrefixSample)) {
        if (enc) *enc = Encoding::Gb18030;
        return true;
    }
    return false;
}

bool detectFileEncoding(const QString& path,
                        Encoding* enc,
                        bool* hasBom,
                        bool* isWindows1252Fallback)
{
    if (hasBom) *hasBom = false;
    if (isWindows1252Fallback) *isWindows1252Fallback = false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    QByteArray probe = file.read(65536);
    const bool reachedEof = file.atEnd();
    Encoding detected = Encoding::Utf8;
    bool bom = false;
    if (detectEncoding(probe, &detected, &bom, !reachedEof)) {
        // If first 64 KiB is pure ASCII and more file remains, scan forward up to 4 MiB
        // so tail GB18030 or Windows-1252 bytes are not misclassified as UTF-8.
        if (detected == Encoding::Utf8 && !bom && !reachedEof && looksPureAscii(probe)) {
            constexpr qint64 kMaxDeepScan = 4ll * 1024ll * 1024ll;
            qint64 scanned = probe.size();
            while (!file.atEnd() && scanned < kMaxDeepScan) {
                const QByteArray chunk = file.read(256 * 1024);
                if (chunk.isEmpty()) break;
                scanned += chunk.size();
                if (!looksPureAscii(chunk)) {
                    const bool chunkEof = file.atEnd();
                    bool chunkBom = false;
                    if (detectEncoding(chunk, &detected, &chunkBom, !chunkEof)) {
                        if (detected == Encoding::Utf8Bom) detected = Encoding::Utf8;
                        break;
                    }
                    if (!chunk.contains('\0')) {
                        if (enc) *enc = Encoding::Windows1252;
                        if (isWindows1252Fallback) *isWindows1252Fallback = true;
                        return false;
                    }
                    return false;
                }
            }
        }
        if (enc) *enc = detected;
        if (hasBom) *hasBom = bom;
        return true;
    }
    if (!probe.contains('\0')) {
        if (enc) *enc = Encoding::Windows1252;
        if (isWindows1252Fallback) *isWindows1252Fallback = true;
    }
    return false;
}

bool decodeBytesWithEncoding(const QByteArray& raw,
                             Encoding forcedEnc,
                             QString* out,
                             bool* hasBom,
                             QString* error)
{
    Q_UNUSED(error);
    const int skip = bomLength(raw, forcedEnc);
    if (hasBom) *hasBom = (skip > 0);
    const QByteArray payload = skip > 0 ? raw.mid(skip) : raw;
    if (out) *out = decodeLine(payload, forcedEnc);
    return true;
}

bool decodeBytes(const QByteArray& raw,
                 QString* out,
                 Encoding* enc,
                 bool* hasBom,
                 QString* error)
{
    Encoding detected = Encoding::Utf8;
    bool bom = false;
    if (!detectEncoding(raw, &detected, &bom, false)) {
        if (error) {
            *error = i18n::tr("无法识别文本编码（支持 UTF-8 / UTF-16 / GB18030），或文件包含无效字节。");
        }
        return false;
    }
    const int skip = bom ? bomLength(raw, detected) : 0;
    const QByteArray payload = skip > 0 ? raw.mid(skip) : raw;
    QString decoded;
    switch (detected) {
    case Encoding::Utf8:
    case Encoding::Utf8Bom:
        decoded = QString::fromUtf8(payload.constData(), payload.size());
        break;
    case Encoding::Utf16Le:
        decoded = decodeUtf16(payload, false);
        break;
    case Encoding::Utf16Be:
        decoded = decodeUtf16(payload, true);
        break;
    case Encoding::Utf32Le:
        decoded = decodeUtf32(payload, false);
        break;
    case Encoding::Utf32Be:
        decoded = decodeUtf32(payload, true);
        break;
    case Encoding::Gb18030:
        if (!isValidGb18030(payload, false, &decoded)) {
            if (error) {
                *error = i18n::tr("无法按 GB18030 解码文本文件，请确认文件编码或检查字节完整性。");
            }
            return false;
        }
        break;
    case Encoding::ShiftJis:
    case Encoding::Big5:
    case Encoding::EucKr:
        if (!isValidByCodec(qtCodecName(detected), payload, false, &decoded)) {
            if (error) {
                *error = i18n::tr("无法按 %1 解码文本文件，请确认文件编码或检查字节完整性。").arg(encodingName(detected));
            }
            return false;
        }
        break;
    case Encoding::Iso8859_1:
        decoded = decodeIso8859_1(payload);
        break;
    case Encoding::Windows1252:
        decoded = decodeWindows1252(payload);
        break;
    }
    if (out) *out = decoded;
    if (enc) *enc = detected;
    if (hasBom) *hasBom = bom;
    return true;
}

QString decodePreview(const QByteArray& raw, bool isPrefixSample)
{
    if (raw.isEmpty()) {
        return QString();
    }
    Encoding enc = Encoding::Utf8;
    bool bom = false;
    if (detectEncoding(raw, &enc, &bom, isPrefixSample)) {
        const int skip = bom ? bomLength(raw, enc) : 0;
        const QByteArray payload = skip > 0 ? raw.mid(skip) : raw;
        return decodeLine(payload, enc);
    }
    if (!raw.contains('\0')) {
        return decodeWindows1252(raw);
    }
    return QString::fromUtf8(raw);
}

QString decodeLine(const QByteArray& bytes, Encoding enc)
{
    if (bytes.isEmpty()) {
        return QString();
    }
    switch (enc) {
    case Encoding::Utf16Le:
        return decodeUtf16(bytes, false);
    case Encoding::Utf16Be:
        return decodeUtf16(bytes, true);
    case Encoding::Utf32Le:
        return decodeUtf32(bytes, false);
    case Encoding::Utf32Be:
        return decodeUtf32(bytes, true);
    case Encoding::Gb18030:
    case Encoding::ShiftJis:
    case Encoding::Big5:
    case Encoding::EucKr:
        if (QTextCodec* codec = QTextCodec::codecForName(qtCodecName(enc))) {
            return codec->toUnicode(bytes);
        }
        return QString::fromLocal8Bit(bytes);
    case Encoding::Iso8859_1:
        return decodeIso8859_1(bytes);
    case Encoding::Windows1252:
        return decodeWindows1252(bytes);
    case Encoding::Utf8:
    case Encoding::Utf8Bom:
    default:
        return QString::fromUtf8(bytes);
    }
}

QByteArray encodeText(const QString& value,
                      Encoding enc,
                      bool hasBom,
                      const QByteArray& lineEnding)
{
    QString normalized = value;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (lineEnding == QByteArray("\r\n")) {
        normalized.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    } else if (lineEnding == QByteArray("\r")) {
        normalized.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    }

    switch (enc) {
    case Encoding::Utf8Bom: {
        QByteArray out = normalized.toUtf8();
        out.prepend(QByteArray("\xEF\xBB\xBF", 3));
        return out;
    }
    case Encoding::Utf16Le:
        return encodeUtf16(normalized, false, hasBom);
    case Encoding::Utf16Be:
        return encodeUtf16(normalized, true, hasBom);
    case Encoding::Utf32Le:
        return encodeUtf32(normalized, false, hasBom);
    case Encoding::Utf32Be:
        return encodeUtf32(normalized, true, hasBom);
    case Encoding::Gb18030:
    case Encoding::ShiftJis:
    case Encoding::Big5:
    case Encoding::EucKr:
        if (QTextCodec* codec = QTextCodec::codecForName(qtCodecName(enc))) {
            return codec->fromUnicode(normalized);
        }
        return normalized.toLocal8Bit();
    case Encoding::Iso8859_1:
        return encodeIso8859_1(normalized);
    case Encoding::Windows1252:
        return encodeWindows1252(normalized);
    case Encoding::Utf8:
    default: {
        QByteArray out = normalized.toUtf8();
        if (hasBom) {
            out.prepend(QByteArray("\xEF\xBB\xBF", 3));
        }
        return out;
    }
    }
}

QByteArray detectLineEnding(const QString& decoded)
{
    const int lf = decoded.indexOf(QLatin1Char('\n'));
    const int cr = decoded.indexOf(QLatin1Char('\r'));
    if (lf >= 0 && (cr < 0 || lf < cr)) return QByteArray("\n");
    if (cr >= 0 && cr + 1 < decoded.size() && decoded.at(cr + 1) == QLatin1Char('\n')) {
        return QByteArray("\r\n");
    }
    if (cr >= 0) return QByteArray("\r");
    return QByteArray("\n");
}

QString decodeZipName(const QByteArray& bytes, quint16 flags)
{
    if (flags & 0x0800u) {
        return QString::fromUtf8(bytes);
    }
    if (isValidUtf8(bytes, false)) {
        return QString::fromUtf8(bytes);
    }
    QString gbText;
    if (isValidGb18030(bytes, false, &gbText)) {
        return gbText;
    }
    if (QTextCodec* ibm437 = QTextCodec::codecForName("IBM 437")) {
        return ibm437->toUnicode(bytes);
    }
    return QString::fromLocal8Bit(bytes);
}

bool decodeGb18030Strict(const QByteArray& bytes, QString* out)
{
    return isValidGb18030(bytes, false, out);
}

} // namespace textcodec
