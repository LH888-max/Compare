#include "textcodec.h"

#include <QFile>
#include <QTextCodec>

namespace textcodec {

namespace {

QString trText(const char* value)
{
    return QString::fromUtf8(value);
}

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

bool isValidGb18030(const QByteArray& bytes, bool allowTruncatedTail, QString* decoded = nullptr)
{
    QTextCodec* codec = QTextCodec::codecForName("GB18030");
    if (!codec) {
        return false;
    }
    QTextCodec::ConverterState state;
    const QString result = codec->toUnicode(bytes.constData(), bytes.size(), &state);
    if (state.invalidChars != 0) {
        return false;
    }
    if (!allowTruncatedTail && state.remainingChars != 0) {
        return false;
    }
    if (decoded) {
        *decoded = result;
    }
    return true;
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

QString encodingName(Encoding enc)
{
    switch (enc) {
    case Encoding::Utf8Bom: return QStringLiteral("UTF-8 BOM");
    case Encoding::Utf16Le: return QStringLiteral("UTF-16 LE");
    case Encoding::Utf16Be: return QStringLiteral("UTF-16 BE");
    case Encoding::Gb18030: return QStringLiteral("GB18030");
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
    case Encoding::Gb18030: return QStringLiteral("gb18030");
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
    if (k == QLatin1String("gb18030") || k == QLatin1String("gbk") || k == QLatin1String("gb2312")) {
        if (enc) *enc = Encoding::Gb18030;
        return true;
    }
    if (k == QLatin1String("windows-1252") || k == QLatin1String("cp1252") || k == QLatin1String("latin1")
        || k == QLatin1String("iso-8859-1") || k == QLatin1String("ansi")) {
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
    if (enc == Encoding::Utf16Le && sample.startsWith(QByteArray("\xFF\xFE", 2))) {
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
    if (sample.startsWith(QByteArray("\xFF\xFE", 2))) {
        // Avoid misidentifying UTF-32 LE BOM (\xFF\xFE\x00\x00)
        if (sample.size() >= 4 && sample.at(2) == '\0' && sample.at(3) == '\0') {
            return false;
        }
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
            *error = trText("无法识别文本编码（支持 UTF-8 / UTF-16 / GB18030），或文件包含无效字节。");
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
    case Encoding::Gb18030:
        if (!isValidGb18030(payload, false, &decoded)) {
            if (error) {
                *error = trText("无法按 GB18030 解码文本文件，请确认文件编码或检查字节完整性。");
            }
            return false;
        }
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
    case Encoding::Gb18030:
        if (QTextCodec* codec = QTextCodec::codecForName("GB18030")) {
            return codec->toUnicode(bytes);
        }
        return QString::fromLocal8Bit(bytes);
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
    case Encoding::Gb18030:
        if (QTextCodec* codec = QTextCodec::codecForName("GB18030")) {
            return codec->fromUnicode(normalized);
        }
        return normalized.toLocal8Bit();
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
