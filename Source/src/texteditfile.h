#ifndef TEXTEDITFILE_H
#define TEXTEDITFILE_H

#include "textcodec.h"

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QtGlobal>

namespace textedit {

struct TextDocumentSnapshot {
    TextDocumentSnapshot();

    QString path;
    QString text;
    QByteArray lineEnding;
    QByteArray sha256;
    qint64 size;
    QDateTime modified;
    bool utf8Bom;
    textcodec::Encoding encoding;
    bool hasBom;
};

bool loadTextDocument(const QString& path,
                      quint64 maxBytes,
                      TextDocumentSnapshot* snapshot,
                      QString* error = 0);

bool documentMatchesSnapshot(const TextDocumentSnapshot& snapshot,
                             QString* error = 0);

bool saveTextDocument(TextDocumentSnapshot* snapshot,
                      const QString& text,
                      QString* error = 0);

bool saveTextDocumentAs(const QString& path,
                        TextDocumentSnapshot* snapshot,
                        const QString& text,
                        QString* error = 0);

} // namespace textedit

#endif // TEXTEDITFILE_H
