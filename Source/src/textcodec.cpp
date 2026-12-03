#include "textcodec.h"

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

} // namespace

QString encodingName(Encoding enc)
{
    switch (enc) {
    case Encoding::Utf8Bom: return QStringLiteral("UTF-8 BOM");
    case Encoding::Utf16Le: return QStringLiteral("UTF-16 LE");
    case Encoding::Utf16Be: return QStringLiteral("UTF-16 BE");
    case Encoding::Gb18030: return QStringLiteral("GB18030");
    case Encoding::Utf8:
    default:
        return QStringLiteral("UTF-8");
    }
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

} // namespace textcodec
