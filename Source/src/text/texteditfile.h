#ifndef TEXTEDITFILE_H
#define TEXTEDITFILE_H

#include "atomicdocumentwriter.h"
#include "textcodec.h"

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QtGlobal>

namespace textedit {

struct TextDocumentSnapshot : public atomicwriter::FileSnapshot {
    TextDocumentSnapshot();

    QString text;
    bool utf8Bom;
};

bool loadTextDocument(const QString& path,
                      quint64 maxBytes,
                      TextDocumentSnapshot* snapshot,
                      QString* error = 0,
                      const QString& encodingOverride = QString());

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
