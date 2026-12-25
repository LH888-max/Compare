#ifndef TEXTCODEC_H
#define TEXTCODEC_H

#include <QByteArray>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace textcodec {

enum class Encoding {
    Utf8,
    Utf8Bom,
    Utf16Le,
    Utf16Be,
    Utf32Le,
    Utf32Be,
    Gb18030,
    ShiftJis,
    Big5,
    EucKr,
    Iso8859_1,
    Windows1252
};

struct EncodingMenuChoice {
    const char* label;
    const char* key;
    const char* menuTag;
};

const QVector<EncodingMenuChoice>& encodingMenuChoices();
int codeUnitBytes(Encoding enc);
quint32 readWideCodeUnit(const char* bytes, Encoding enc);
bool canEncodeLosslessly(const QString& value,
                         Encoding enc,
                         QChar* firstUnrepresentable = nullptr);

QString encodingName(Encoding enc);
QString encodingKey(Encoding enc);
bool parseEncodingName(const QString& key, Encoding* enc);
int bomLength(const QByteArray& sample, Encoding enc);
bool isValidUtf8(const QByteArray& bytes, bool allowTruncatedTail = false);
bool looksPureAscii(const QByteArray& bytes);
bool detectEncoding(const QByteArray& sample,
                    Encoding* enc,
                    bool* hasBom = nullptr,
                    bool isPrefixSample = false);
bool detectFileEncoding(const QString& path,
                        Encoding* enc,
                        bool* hasBom = nullptr,
                        bool* isWindows1252Fallback = nullptr);
bool decodeBytes(const QByteArray& raw,
                 QString* out,
                 Encoding* enc = nullptr,
                 bool* hasBom = nullptr,
                 QString* error = nullptr);
bool decodeBytesWithEncoding(const QByteArray& raw,
                             Encoding forcedEnc,
                             QString* out,
                             bool* hasBom = nullptr,
                             QString* error = nullptr);
QString decodePreview(const QByteArray& raw, bool isPrefixSample = false);
QString decodeLine(const QByteArray& bytes, Encoding enc);
QByteArray encodeText(const QString& value,
                      Encoding enc,
                      bool hasBom,
                      const QByteArray& lineEnding);
QByteArray detectLineEnding(const QString& decoded);
QString decodeZipName(const QByteArray& bytes, quint16 flags);
bool decodeGb18030Strict(const QByteArray& bytes, QString* out);

} // namespace textcodec

#endif // TEXTCODEC_H
