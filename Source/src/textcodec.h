#ifndef TEXTCODEC_H
#define TEXTCODEC_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>

namespace textcodec {

enum class Encoding {
    Utf8,
    Utf8Bom,
    Utf16Le,
    Utf16Be,
    Gb18030
};

QString encodingName(Encoding enc);
int bomLength(const QByteArray& sample, Encoding enc);
bool isValidUtf8(const QByteArray& bytes, bool allowTruncatedTail = false);
bool detectEncoding(const QByteArray& sample,
                    Encoding* enc,
                    bool* hasBom = nullptr,
                    bool isPrefixSample = false);
bool decodeBytes(const QByteArray& raw,
                 QString* out,
                 Encoding* enc = nullptr,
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

} // namespace textcodec

#endif // TEXTCODEC_H
