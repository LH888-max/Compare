#ifndef TEXTWINDOWREADER_H
#define TEXTWINDOWREADER_H

#include "textcodec.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

namespace textwindow {

enum LineEndingKind : quint8 {
    LineEndingNone = 0,
    LineEndingLf   = 1,
    LineEndingCrLf = 2,
    LineEndingCr   = 3
};

struct TextWindowSlice {
    bool ok = false;
    QString error;
    QStringList lines;
    QVector<quint64> lineNumbers;
    QVector<quint8> lineEndings;
    int targetLineIndex = -1;
    quint64 windowStartOffset = 0;
    quint64 windowEndOffset = 0;
    quint64 fileSize = 0;
    textcodec::Encoding encoding = textcodec::Encoding::Utf8;
};

LineEndingKind lineEndingKindFromBytes(const QByteArray& lineEnding);

QVector<quint8> extractPerLineEndings(const QString& decodedText);

TextWindowSlice readWindowAroundOffset(const QString& path,
                                       quint64 targetByteOffset,
                                       quint64 targetLineHint = 0,
                                       int contextLinesBefore = 40,
                                       int contextLinesAfter = 40,
                                       quint64 maxWindowBytes = 256ull * 1024ull,
                                       const QString& encodingOverride = QString());

} // namespace textwindow

#endif // TEXTWINDOWREADER_H
