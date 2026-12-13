#ifndef BFC_TEXTMERGEDIALOG_INTERNAL_H
#define BFC_TEXTMERGEDIALOG_INTERNAL_H

#include <QByteArray>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>

namespace textmergedialog_detail {

inline QString text(const char* value)
{
    return QString::fromUtf8(value);
}

inline bool hasConflictMarker(const QByteArray& data)
{
    const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (line.startsWith(QStringLiteral("<<<<<<< "))
            || line.startsWith(QStringLiteral("||||||| "))
            || line == QStringLiteral("=======")
            || line.startsWith(QStringLiteral(">>>>>>> "))) {
            return true;
        }
    }
    return false;
}

inline QString normalizeNewlinesToLf(const QByteArray& utf8)
{
    QString s = QString::fromUtf8(utf8);
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return s;
}

inline bool rangeContainsConflictMarkers(QTextDocument* doc, int startPos, int endPos)
{
    if (!doc || startPos < 0 || endPos <= startPos || endPos > doc->characterCount()) {
        return false;
    }
    QTextCursor cur(doc);
    cur.setPosition(startPos);
    cur.setPosition(endPos, QTextCursor::KeepAnchor);
    const QString snippet = cur.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    const QStringList lines = snippet.split(QLatin1Char('\n'));
    bool hasStart = false;
    bool hasMid = false;
    bool hasEnd = false;
    for (const QString& ln : lines) {
        if (ln.startsWith(QStringLiteral("<<<<<<< "))) hasStart = true;
        else if (ln == QStringLiteral("=======")) hasMid = true;
        else if (ln.startsWith(QStringLiteral(">>>>>>> "))) hasEnd = true;
    }
    return hasStart && hasMid && hasEnd;
}

inline QVector<QPair<int, int> > scanConflictMarkerRanges(QTextDocument* doc)
{
    QVector<QPair<int, int> > ranges;
    if (!doc) return ranges;
    int startPos = -1;
    bool sawEq = false;
    for (QTextBlock b = doc->firstBlock(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (startPos < 0) {
            if (t.startsWith(QStringLiteral("<<<<<<< "))) {
                startPos = b.position();
                sawEq = false;
            }
        } else {
            if (t == QStringLiteral("=======")) {
                sawEq = true;
            } else if (sawEq && t.startsWith(QStringLiteral(">>>>>>> "))) {
                int endPos = b.position() + b.length();
                if (endPos > doc->characterCount() - 1) {
                    endPos = doc->characterCount() - 1;
                }
                if (endPos > startPos) {
                    ranges.append(qMakePair(startPos, endPos));
                }
                startPos = -1;
                sawEq = false;
            }
        }
    }
    return ranges;
}

} // namespace textmergedialog_detail

#endif // BFC_TEXTMERGEDIALOG_INTERNAL_H
